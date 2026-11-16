#!/usr/bin/env python3
"""Generate Shelly's glyph table from the bundled Tabler Icons font (DS-30, DS-31, DS-32).

The font carries its glyph names in the `post` table, so the name-to-codepoint
table is read from the font itself and no separate metadata file can drift from
it. Only outline glyphs are emitted: names ending in `-filled` are left out, so
using one fails the build (DS-32).

Pure standard library on purpose: Meson already needs Python, and this keeps
fontTools out of the build dependencies.

Usage:
    gen_glyphs.py --font assets/tabler.ttf --header glyph_table.hpp
    gen_glyphs.py --font assets/tabler.ttf --info
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

FILLED_SUFFIX = "-filled"
# Tabler names are lower-case words and numbers joined by single hyphens.
NAME_RE = re.compile(r"^[a-z0-9]+(?:-[a-z0-9]+)*$")


class FontError(Exception):
    pass


def read_tables(data: bytes) -> dict[str, bytes]:
    if len(data) < 12:
        raise FontError("file is too short to be a font")
    num_tables = struct.unpack_from(">H", data, 4)[0]
    tables: dict[str, bytes] = {}
    for i in range(num_tables):
        tag, _checksum, offset, length = struct.unpack_from(">4sIII", data, 12 + i * 16)
        if offset + length > len(data):
            raise FontError(f"table {tag!r} runs past the end of the file")
        tables[tag.decode("latin-1")] = data[offset : offset + length]
    return tables


def read_glyph_names(tables: dict[str, bytes]) -> list[str | None]:
    """Glyph index -> name, from a version 2.0 `post` table."""
    post = tables.get("post")
    if post is None:
        raise FontError("font has no 'post' table")
    version = struct.unpack_from(">I", post, 0)[0]
    if version != 0x00020000:
        raise FontError(f"'post' table version {version:#010x} carries no glyph names (need 2.0)")
    num_glyphs = struct.unpack_from(">H", post, 32)[0]
    indices = struct.unpack_from(f">{num_glyphs}H", post, 34)

    strings: list[str] = []
    pos = 34 + 2 * num_glyphs
    while pos < len(post):
        length = post[pos]
        strings.append(post[pos + 1 : pos + 1 + length].decode("latin-1"))
        pos += 1 + length

    names: list[str | None] = []
    for index in indices:
        if index < 258:
            names.append(None)  # A standard Macintosh glyph name (.notdef, space, ...): not an icon.
        elif index - 258 < len(strings):
            names.append(strings[index - 258])
        else:
            raise FontError(f"'post' table names glyph string {index - 258}, which does not exist")
    return names


def read_cmap(tables: dict[str, bytes]) -> dict[int, int]:
    """Codepoint -> glyph index, from the widest Unicode subtable present."""
    cmap = tables.get("cmap")
    if cmap is None:
        raise FontError("font has no 'cmap' table")
    num_subtables = struct.unpack_from(">H", cmap, 2)[0]

    best: tuple[int, int] | None = None  # (preference, offset)
    for i in range(num_subtables):
        platform, encoding, offset = struct.unpack_from(">HHI", cmap, 4 + i * 8)
        fmt = struct.unpack_from(">H", cmap, offset)[0]
        is_unicode = platform == 0 or (platform == 3 and encoding in (1, 10))
        if not is_unicode or fmt not in (4, 12):
            continue
        preference = 2 if fmt == 12 else 1
        if best is None or preference > best[0]:
            best = (preference, offset)
    if best is None:
        raise FontError("font has no Unicode 'cmap' subtable in format 4 or 12")

    offset = best[1]
    mapping: dict[int, int] = {}
    if struct.unpack_from(">H", cmap, offset)[0] == 12:
        num_groups = struct.unpack_from(">I", cmap, offset + 12)[0]
        for g in range(num_groups):
            start, end, start_glyph = struct.unpack_from(">III", cmap, offset + 16 + g * 12)
            for code in range(start, end + 1):
                mapping[code] = start_glyph + (code - start)
        return mapping

    seg_count = struct.unpack_from(">H", cmap, offset + 6)[0] // 2
    end_codes = offset + 14
    start_codes = end_codes + 2 * seg_count + 2
    id_deltas = start_codes + 2 * seg_count
    id_range_offsets = id_deltas + 2 * seg_count
    for s in range(seg_count):
        end = struct.unpack_from(">H", cmap, end_codes + 2 * s)[0]
        start = struct.unpack_from(">H", cmap, start_codes + 2 * s)[0]
        delta = struct.unpack_from(">h", cmap, id_deltas + 2 * s)[0]
        range_offset_pos = id_range_offsets + 2 * s
        range_offset = struct.unpack_from(">H", cmap, range_offset_pos)[0]
        for code in range(start, end + 1):
            if code == 0xFFFF:
                continue
            if range_offset == 0:
                glyph = (code + delta) & 0xFFFF
            else:
                glyph = struct.unpack_from(">H", cmap, range_offset_pos + range_offset + 2 * (code - start))[0]
                if glyph != 0:
                    glyph = (glyph + delta) & 0xFFFF
            if glyph != 0:
                mapping[code] = glyph
    return mapping


def read_name_strings(tables: dict[str, bytes]) -> dict[int, str]:
    """Name ID -> string, preferring the Windows Unicode records."""
    name = tables.get("name")
    if name is None:
        return {}
    count, string_offset = struct.unpack_from(">HH", name, 2)
    found: dict[int, tuple[int, str]] = {}
    for i in range(count):
        platform, _enc, _lang, name_id, length, offset = struct.unpack_from(">6H", name, 6 + i * 12)
        raw = name[string_offset + offset : string_offset + offset + length]
        if platform in (0, 3):
            text, preference = raw.decode("utf-16-be", errors="replace"), 2
        else:
            text, preference = raw.decode("mac-roman", errors="replace"), 1
        if name_id not in found or preference > found[name_id][0]:
            found[name_id] = (preference, text)
    return {name_id: text for name_id, (_p, text) in found.items()}


def load(font_path: Path) -> tuple[dict[str, int], dict[int, str], int]:
    """Returns (outline name -> codepoint, name-table strings, number of filled glyphs skipped).

    Codepoints are not restricted to the Private Use Area: Tabler's font starts at
    U+EA01 and simply keeps counting, through U+F900..U+FFFF and on past U+10000.
    """
    tables = read_tables(font_path.read_bytes())
    glyph_names = read_glyph_names(tables)
    cmap = read_cmap(tables)

    glyphs: dict[str, int] = {}
    glyph_index_of: dict[str, int] = {}
    filled_names: set[str] = set()
    for codepoint, glyph_index in sorted(cmap.items()):
        if glyph_index >= len(glyph_names):
            raise FontError(f"U+{codepoint:04X} maps to glyph {glyph_index}, which does not exist")
        name = glyph_names[glyph_index]
        if name is None:
            continue  # .notdef, space and other standard names: not icons.
        if not NAME_RE.match(name):
            raise FontError(f"glyph name {name!r} (U+{codepoint:04X}) is not a Tabler icon name")
        if name.endswith(FILLED_SUFFIX):
            filled_names.add(name)
            continue
        if name in glyphs:
            # One glyph reachable from two codepoints is an alias: keep the lowest codepoint.
            # Two different glyphs sharing a name would make the table ambiguous.
            if glyph_index_of[name] != glyph_index:
                raise FontError(
                    f"two different glyphs are named {name!r} (U+{glyphs[name]:04X}, U+{codepoint:04X})"
                )
            continue
        glyphs[name] = codepoint
        glyph_index_of[name] = glyph_index
    filled = len(filled_names)

    if not glyphs:
        raise FontError("font contains no named icon glyphs")
    return glyphs, read_name_strings(tables), filled


def cxx_string(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_header(path: Path, font_path: Path, glyphs: dict[str, int], names: dict[int, str]) -> None:
    family = names.get(16) or names.get(1)
    if not family:
        raise FontError("font has no family name (name ID 1)")
    version = names.get(5, "")

    lines = [
        "// Generated by tools/gen_glyphs.py from " + font_path.name + ". Do not edit.",
        "#pragma once",
        "",
        "#include <array>",
        "#include <string_view>",
        "",
        "namespace shelly::glyphs::detail {",
        "",
        "  struct Entry {",
        "    std::string_view name;",
        "    char32_t codepoint;",
        "  };",
        "",
        "  // Family name inside the font file; Pango selects the icon font by it.",
        f"  inline constexpr std::string_view kFontFamily = {cxx_string(family)};",
        f"  inline constexpr std::string_view kFontVersion = {cxx_string(version)};",
        "",
        "  // Outline glyphs only (DS-32), sorted by name for binary search.",
        f"  inline constexpr std::array<Entry, {len(glyphs)}> kTable = {{{{",
    ]
    # Sorted the way std::string_view compares: by code unit. Names are ASCII, so that is byte order.
    for name in sorted(glyphs, key=lambda n: n.encode("ascii")):
        lines.append(f'      {{"{name}", U\'\\U{glyphs[name]:08X}\'}},')
    lines += ["  }};", "", "} // namespace shelly::glyphs::detail", ""]
    path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--font", required=True, type=Path, help="Tabler Icons TTF")
    parser.add_argument("--header", type=Path, help="C++ header to write")
    parser.add_argument("--info", action="store_true", help="print what the font contains")
    args = parser.parse_args()

    try:
        glyphs, names, filled = load(args.font)
        if args.header:
            write_header(args.header, args.font, glyphs, names)
    except (FontError, OSError, struct.error) as error:
        print(f"gen_glyphs.py: {args.font}: {error}", file=sys.stderr)
        return 1

    if args.info:
        low, high = min(glyphs.values()), max(glyphs.values())
        print(f"family:          {names.get(16) or names.get(1)}")
        print(f"full name:       {names.get(4)}")
        print(f"postscript name: {names.get(6)}")
        print(f"version:         {names.get(5)}")
        print(f"outline glyphs:  {len(glyphs)}")
        print(f"filled glyphs:   {filled} (skipped)")
        print(f"codepoints:      U+{low:04X} to U+{high:04X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
