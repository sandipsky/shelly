# Third-party notices

Material in Shelly that comes from other projects (`REF-21`). Update this file in the same change that adds or ports anything.

## Bundled in this repository

### Tabler Icons — `assets/tabler.ttf`

- **What:** the icon font for every UI glyph (`DS-30`). Supplied by the project owner; installed as `share/shelly/fonts/tabler-icons.ttf`.
- **Origin:** byte-identical to `lib/assets/fonts/noctalia-tabler.ttf` in the Noctalia v5.5.0 checkout (SHA-256 `352fffc1e9024e5a1ddb5fbf9db532dae793839ae338b6e8234f32e792a8723c`). It is a build of [Tabler Icons](https://tabler.io/icons) made with svg2ttf. Its name table reads family `noctalia-tabler-icons`, "Version 1.0".
- **Tabler version:** not recorded in the font, nor anywhere in the reference checkout. It holds 4950 outline and 979 filled glyphs.
- **Licence:** MIT.

```
MIT License

Copyright (c) 2020-2025 Paweł Kuna

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### Settings application icon — `assets/settings.svg`

- **What:** the application icon of `shelly-settings` (desktop entry and window icon). Supplied by the project owner; installed as `share/icons/hicolor/scalable/apps/io.shelly.Settings.svg`.
- **Origin:** the GNOME Settings application icon, a work of the GNOME project, as confirmed by the owner (`docs/DECISIONS.md`, D33).
- **Source:** `data/icons/hicolor/scalable/apps/org.gnome.Settings.svg` in gnome-control-center, <https://gitlab.gnome.org/GNOME/gnome-control-center>.
- **Licence:** GPL-2.0-or-later, the licence of gnome-control-center (its `meson.build` declares `GPL2+`; `COPYING` is the GPL version 2 text). Upstream states no separate licence for the icon, and the SVG carries no licence or copyright text of its own (checked 2026-11-16). This one file stays under the GPL; the rest of Shelly is MIT.
- **Copyright:** the GNOME Project and the gnome-control-center contributors. Upstream names no individual holder for this file. Accepted by the owner (`docs/DECISIONS.md`, D58).

## Ported or copied from Noctalia

Noctalia v5 is the reference implementation (§2 of the requirements). It is MIT-licensed:

```
MIT License

Copyright (c) 2026 noctalia-dev

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

What Shelly takes from it so far (milestone M0). No source code has been ported yet.

| In Shelly | From the reference | Kind |
|---|---|---|
| Accent colour values in `data/css/tokens.css` | `src/theme/builtin_palettes.cpp`, the "Noctalia" dark palette | Ten colour values (`DS-11`) |
| `.clang-format` | `.clang-format` | Formatter configuration, copied whole |
| Colour role names (`primary`, `surface_container`, …) | `lib/ui/palette.h` | Names only |

Every file ported from Noctalia from M1 onwards keeps the MIT notice above in its header and gets a row here.

## Linked at build time, not bundled

Shelly links these as system libraries. They are not distributed with Shelly's source; their licences apply to whoever distributes binaries.

| Library | Used for | Licence |
|---|---|---|
| GTK 4, gtkmm 4, glibmm, libsigc++ | UI toolkit, main loop, signals | LGPL-2.1-or-later |
| gtk4-layer-shell | Layer surfaces and session lock | MIT |
| toml++ | Reading and writing `config.toml` | MIT |
| Fontconfig | Registering the icon font privately | MIT-style (Fontconfig licence) |
| Catch2 (tests only) | Unit tests | BSL-1.0 |
