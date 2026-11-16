#!/usr/bin/env python3
"""ARCH-20: gtk4-layer-shell must be linked before libwayland-client.

gtk4-layer-shell works by standing in for parts of libwayland-client. If the dynamic
linker finds libwayland-client first, layer-shell setup fails quietly and Shelly's
surfaces come up as ordinary windows. This reads the DT_NEEDED entries of the built
binary, which is the order that decides it.

Usage: check_link_order.py PATH_TO_SHELLY
"""

from __future__ import annotations

import shutil
import subprocess
import sys

SKIP = 77  # Meson's "test skipped" exit status.


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    binary = sys.argv[1]

    readelf = shutil.which("readelf")
    if readelf is None:
        print("readelf not found; cannot check the link order")
        return SKIP

    output = subprocess.run([readelf, "-d", binary], check=True, capture_output=True, text=True).stdout
    needed = [line.split("[", 1)[1].split("]", 1)[0] for line in output.splitlines() if "(NEEDED)" in line]

    layer_shell = [i for i, name in enumerate(needed) if name.startswith("libgtk4-layer-shell")]
    wayland = [i for i, name in enumerate(needed) if name.startswith("libwayland-client")]

    if not layer_shell:
        print(f"{binary} does not link libgtk4-layer-shell at all.\nNEEDED: {needed}")
        return 1
    if wayland and wayland[0] < layer_shell[0]:
        print(
            f"{binary} lists libwayland-client before libgtk4-layer-shell (ARCH-20).\n"
            f"Put layer_shell_dep first in the executable's dependencies.\nNEEDED: {needed}"
        )
        return 1

    where = "is not a direct dependency" if not wayland else f"comes after it (position {wayland[0]})"
    print(f"ok: libgtk4-layer-shell is at position {layer_shell[0]}; libwayland-client {where}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
