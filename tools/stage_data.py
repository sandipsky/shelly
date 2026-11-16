#!/usr/bin/env python3
"""Lay out Shelly's data directory inside the build tree (BLD-02).

Copies each source file to a path below --out, so the build tree has the same layout
as an installed data directory and SHELLY_DATA_DIR can point at it.

Usage:
    stage_data.py --out DIR --stamp FILE --copy SOURCE RELATIVE_DEST [--copy ...]
"""

from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--stamp", required=True, type=Path)
    parser.add_argument("--copy", nargs=2, action="append", default=[], metavar=("SOURCE", "DEST"))
    args = parser.parse_args()

    for source, relative in args.copy:
        if Path(relative).is_absolute() or ".." in Path(relative).parts:
            print(f"stage_data.py: {relative} must be a path inside {args.out}", file=sys.stderr)
            return 1
        destination = args.out / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)

    args.stamp.write_text("staged\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
