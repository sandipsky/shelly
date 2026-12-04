#!/usr/bin/env python3
"""Add glyphs from a newer Tabler Icons font to Shelly's icon font (DS-30).

The bundled font is older than some icons Shelly wants. This copies the named glyphs
out of an upstream `tabler-icons.ttf` and appends them to the bundled font. Nothing
that is already in the font changes: every existing glyph keeps its index, outline,
name and codepoint, and every table that does not have to grow is carried over byte
for byte. A new glyph keeps upstream's outline, name and codepoint and takes the
advance width the font's other glyphs have.

Pure standard library, like gen_glyphs.py.

Usage:
    add_glyphs.py --base assets/tabler.ttf --from tabler-icons.ttf --out new.ttf memory gpu
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import gen_glyphs  # The same reader the build uses.


class PatchError(Exception):
    pass


def table_order(data: bytes) -> list[str]:
    """Table tags in the order their data lies in the file."""
    num_tables = struct.unpack_from(">H", data, 4)[0]
    records = [struct.unpack_from(">4sIII", data, 12 + i * 16) for i in range(num_tables)]
    return [tag.decode("latin-1") for tag, _sum, _offset, _length in sorted(records, key=lambda r: r[2])]


def glyph_offsets(tables: dict[str, bytes]) -> list[int]:
    num_glyphs = struct.unpack_from(">H", tables["maxp"], 4)[0]
    if struct.unpack_from(">h", tables["head"], 50)[0] == 1:
        return list(struct.unpack_from(f">{num_glyphs + 1}I", tables["loca"], 0))
    return [2 * value for value in struct.unpack_from(f">{num_glyphs + 1}H", tables["loca"], 0)]


def name_to_index(tables: dict[str, bytes]) -> dict[str, int]:
    return {name: index for index, name in enumerate(gen_glyphs.read_glyph_names(tables)) if name}


def simple_glyph_counts(glyph: bytes) -> tuple[int, int]:
    """(contours, points) of a simple glyph; composites are refused."""
    contours = struct.unpack_from(">h", glyph, 0)[0]
    if contours < 0:
        raise PatchError("composite glyphs are not supported")
    if contours == 0:
        return 0, 0
    last_point = struct.unpack_from(">H", glyph, 10 + 2 * (contours - 1))[0]
    return contours, last_point + 1


def cmap_subtable_length(cmap: bytes, offset: int) -> int:
    fmt = struct.unpack_from(">H", cmap, offset)[0]
    if fmt in (0, 2, 4, 6):
        return struct.unpack_from(">H", cmap, offset + 2)[0]
    if fmt in (8, 10, 12, 13):
        return struct.unpack_from(">I", cmap, offset + 4)[0]
    if fmt == 14:
        return struct.unpack_from(">I", cmap, offset + 2)[0]
    raise PatchError(f"cmap subtable format {fmt} is not supported")


def patch_cmap(cmap: bytes, added: list[tuple[int, int]]) -> bytes:
    """Appends (codepoint, glyph index) to every format 12 subtable."""
    version, count = struct.unpack_from(">HH", cmap, 0)
    records = [struct.unpack_from(">HHI", cmap, 4 + i * 8) for i in range(count)]
    new_offset: dict[int, int] = {}
    body = b""
    extended = 0
    for offset in sorted({offset for _p, _e, offset in records}):
        sub = cmap[offset : offset + cmap_subtable_length(cmap, offset)]
        if struct.unpack_from(">H", sub, 0)[0] == 12:
            groups = struct.unpack_from(">I", sub, 12)[0]
            last_end = struct.unpack_from(">I", sub, 16 + 12 * (groups - 1) + 4)[0] if groups else -1
            extra = b""
            for codepoint, glyph in sorted(added):
                if codepoint <= last_end:
                    raise PatchError(f"U+{codepoint:X} does not come after the font's last codepoint U+{last_end:X}")
                extra += struct.pack(">III", codepoint, codepoint, glyph)
                last_end = codepoint
            sub = sub[:4] + struct.pack(">I", len(sub) + len(extra)) + sub[8:12] + struct.pack(
                ">I", groups + len(added)
            ) + sub[16:] + extra
            extended += 1
        new_offset[offset] = 4 + 8 * count + len(body)
        body += sub + b"\0" * (-len(sub) % 4)
    if extended == 0:
        raise PatchError("the font has no format 12 cmap subtable to hold codepoints above U+FFFF")
    header = struct.pack(">HH", version, count)
    for platform, encoding, offset in records:
        header += struct.pack(">HHI", platform, encoding, new_offset[offset])
    return header + body


def patch_post(post: bytes, names: list[str]) -> bytes:
    if struct.unpack_from(">I", post, 0)[0] != 0x00020000:
        raise PatchError("'post' table is not version 2.0")
    num_glyphs = struct.unpack_from(">H", post, 32)[0]
    indices = list(struct.unpack_from(f">{num_glyphs}H", post, 34))
    wanted = max((index - 257 for index in indices if index >= 258), default=0)
    pos = 34 + 2 * num_glyphs
    for _ in range(wanted):  # What follows the last name in use is padding.
        pos += 1 + post[pos]
    strings = post[34 + 2 * num_glyphs : pos]
    for k, name in enumerate(names):
        indices.append(258 + wanted + k)
        strings += bytes([len(name)]) + name.encode("ascii")
    return post[:32] + struct.pack(">H", len(indices)) + struct.pack(f">{len(indices)}H", *indices) + strings


def checksum(data: bytes) -> int:
    data += b"\0" * (-len(data) % 4)
    return sum(struct.unpack(f">{len(data) // 4}I", data)) & 0xFFFFFFFF


def assemble(version: bytes, order: list[str], tables: dict[str, bytes]) -> bytes:
    head = bytearray(tables["head"])
    struct.pack_into(">I", head, 8, 0)  # checkSumAdjustment, filled in below.
    tables = dict(tables, head=bytes(head))

    count = len(tables)
    entry_selector = count.bit_length() - 1
    search_range = 16 << entry_selector
    header = version + struct.pack(">HHHH", count, search_range, entry_selector, 16 * count - search_range)

    offset = 12 + 16 * count
    placed: dict[str, int] = {}
    body = b""
    for tag in order:
        placed[tag] = offset + len(body)
        body += tables[tag] + b"\0" * (-len(tables[tag]) % 4)
    directory = b"".join(
        struct.pack(">4sIII", tag.encode("latin-1"), checksum(tables[tag]), placed[tag], len(tables[tag]))
        for tag in sorted(tables)
    )
    font = bytearray(header + directory + body)
    adjustment = (0xB1B0AFBA - checksum(bytes(font))) & 0xFFFFFFFF
    struct.pack_into(">I", font, placed["head"] + 8, adjustment)
    return bytes(font)


def add_glyphs(base: bytes, upstream: bytes, names: list[str]) -> tuple[bytes, list[tuple[str, int]]]:
    tables = gen_glyphs.read_tables(base)
    source = gen_glyphs.read_tables(upstream)
    if struct.unpack_from(">H", tables["head"], 18)[0] != struct.unpack_from(">H", source["head"], 18)[0]:
        raise PatchError("the two fonts have different units per em")
    if struct.unpack_from(">h", tables["head"], 50)[0] != 1:
        raise PatchError("the base font's 'loca' table is not in the long format")

    have = name_to_index(tables)
    source_index = name_to_index(source)
    source_codepoint = {glyph: codepoint for codepoint, glyph in gen_glyphs.read_cmap(source).items()}
    source_offsets = glyph_offsets(source)

    num_glyphs = struct.unpack_from(">H", tables["maxp"], 4)[0]
    num_metrics = struct.unpack_from(">H", tables["hhea"], 34)[0]
    if num_metrics != num_glyphs:
        raise PatchError("the base font does not give every glyph its own advance width")
    advance = struct.unpack_from(">H", tables["hmtx"], 4 * (num_glyphs - 1))[0]
    offsets = glyph_offsets(tables)
    x_min, y_min, x_max, y_max = struct.unpack_from(">4h", tables["head"], 36)
    max_points, max_contours = struct.unpack_from(">HH", tables["maxp"], 6)

    glyf = tables["glyf"][: offsets[-1]]
    glyf += b"\0" * (-len(glyf) % 4)
    loca = list(offsets[:-1])
    hmtx = tables["hmtx"]
    added: list[tuple[int, int]] = []
    report: list[tuple[str, int]] = []

    for name in names:
        if name in have:
            raise PatchError(f"'{name}' is already in the base font")
        if name not in source_index:
            raise PatchError(f"'{name}' is not in the upstream font")
        index = source_index[name]
        if index not in source_codepoint:
            raise PatchError(f"'{name}' has no codepoint in the upstream font")
        glyph = source["glyf"][source_offsets[index] : source_offsets[index + 1]]
        contours, points = simple_glyph_counts(glyph)
        left, bottom, right, top = struct.unpack_from(">4h", glyph, 2)
        if left < x_min or bottom < y_min or right > x_max or top > y_max:
            raise PatchError(f"'{name}' reaches outside the base font's bounding box")
        max_points, max_contours = max(max_points, points), max(max_contours, contours)

        loca.append(len(glyf))
        glyf += glyph + b"\0" * (-len(glyph) % 4)
        hmtx += struct.pack(">Hh", advance, left)
        added.append((source_codepoint[index], num_glyphs + len(added)))
        report.append((name, source_codepoint[index]))
    loca.append(len(glyf))

    total = num_glyphs + len(names)
    maxp = bytearray(tables["maxp"])
    struct.pack_into(">H", maxp, 4, total)
    struct.pack_into(">HH", maxp, 6, max_points, max_contours)
    hhea = bytearray(tables["hhea"])
    struct.pack_into(">H", hhea, 34, total)

    patched = dict(tables)
    patched["glyf"] = glyf
    patched["loca"] = struct.pack(f">{len(loca)}I", *loca)
    patched["hmtx"] = hmtx
    patched["hhea"] = bytes(hhea)
    patched["maxp"] = bytes(maxp)
    patched["cmap"] = patch_cmap(tables["cmap"], added)
    patched["post"] = patch_post(tables["post"], names)
    return assemble(base[:4], table_order(base), patched), report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", type=Path, required=True, help="the font to add to")
    parser.add_argument("--from", dest="source", type=Path, required=True, help="the upstream font to copy from")
    parser.add_argument("--out", type=Path, required=True, help="where to write the result")
    parser.add_argument("names", nargs="+", help="glyph names to copy")
    args = parser.parse_args()
    try:
        font, report = add_glyphs(args.base.read_bytes(), args.source.read_bytes(), args.names)
    except (PatchError, gen_glyphs.FontError, struct.error) as error:
        print(f"add_glyphs.py: {error}", file=sys.stderr)
        return 1
    args.out.write_bytes(font)
    for name, codepoint in report:
        print(f"added {name} at U+{codepoint:04X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
