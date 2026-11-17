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

What Shelly takes from it. Every ported file carries a notice in its header pointing here.

| In Shelly | From the reference | Kind |
|---|---|---|
| Accent colour values in `data/css/tokens.css` | `src/theme/builtin_palettes.cpp`, the "Noctalia" dark palette | Ten colour values (`DS-11`) |
| `.clang-format` | `.clang-format` | Formatter configuration, copied whole |
| Colour role names (`primary`, `surface_container`, …) | `lib/ui/palette.h` | Names only |
| `src/core/time_format.cpp` | `src/time/time_format.cpp` | Ported: the clock's format language (M1) |
| `src/services/app_identity.cpp` | `src/system/app_identity.cpp`, the icon lookup of `src/shell/bar/widgets/active_window_widget.cpp` | Ported: matching a window to its application (M1) |
| `src/compositor/hyprland/hyprland_model.cpp` | `src/compositors/hyprland/hyprland_workspace_backend.cpp` | Ported: Hyprland's reply schemas, identities, rules, urgency and order (M1) |
| `src/compositor/niri/niri_model.cpp` | `src/compositors/niri/niri_workspace_backend.cpp` | Ported: parsing of niri's events (M1) |
| `src/compositor/mango/mango_model.cpp` | `src/compositors/mango/mango_workspace_backend.cpp` | Ported: Mango's monitor and tag model (M1) |
| `src/core/scroll.hpp` | `lib/ui/input_area.cpp` | Thresholds only: touchpad steps (M1) |
| `src/core/sysmon.cpp` | `src/system/cpu_stat.cpp`, `src/system/system_monitor_service.cpp` | Ported: the CPU delta, `/proc/meminfo`, the ZFS cache, the tint ramp (M3) |
| `src/core/audio.cpp`, `src/services/audio_service.cpp` | `src/pipewire/audio_glyphs.cpp`, `pipewire_service.cpp`, `wireplumber_mixer.cpp` | Ported: glyphs, scroll step, WirePlumber mixer use (M3) |
| `src/core/battery.cpp`, `src/services/upower_service.cpp`, `power_profiles_service.cpp`, `brightness_service.cpp` | `src/dbus/upower/upower_service.cpp`, `src/dbus/power/power_profiles_service.cpp`, `src/system/brightness_service.cpp` | Ported: battery glyphs, thresholds and selection, profiles, backlight discovery and writes (M3) |
| `src/core/network.cpp`, `src/services/network_service.cpp`, `src/services/rfkill.cpp` | `src/dbus/network/network_display.cpp`, `network_manager_security.h`, `network_manager_service.cpp`, `network_secret_agent.cpp`, `src/system/rfkill_helper.cpp` | Ported: glyphs, security, merging, connection and secret-agent logic, failure texts, rfkill (M3) |
| `src/core/bluetooth.cpp`, `src/core/bluetooth_uuid.cpp`, `src/services/bluetooth_service.cpp` | `src/dbus/bluetooth/bluetooth_service.cpp`, `bluetooth_agent.cpp`, `bluetooth_uuid_names.cpp`, `src/shell/control_center/tabs/bluetooth_tab.cpp` | Ported: classification, the service-name table, the agent, order (M3) |
| `src/core/weather.cpp`, `src/services/weather_service.cpp` | `src/system/weather_service.cpp`, `src/shell/bar/widgets/weather_widget.cpp` | Ported: weather codes, glyphs, conversions, parsing, refresh and retry (M3) |
| `protocols/wlr-foreign-toplevel-management-unstable-v1.xml` | `protocols/` | Copied unchanged; see below |
| `protocols/wlr-output-management-unstable-v1.xml` | `protocols/` | Copied unchanged; see below (M3) |

## Wayland protocol XML

`protocols/wlr-foreign-toplevel-management-unstable-v1.xml` is the wlroots protocol, copied from the reference's `protocols/` directory unchanged. Its own notice, which the file keeps:

```
Copyright © 2018 Ilia Bozhinov

Permission to use, copy, modify, distribute, and sell this
software and its documentation for any purpose is hereby granted
without fee, provided that the above copyright notice appear in
all copies and that both that copyright notice and this permission
notice appear in supporting documentation, and that the name of
the copyright holders not be used in advertising or publicity
pertaining to distribution of the software without specific,
written prior permission.  The copyright holders make no
representations about the suitability of this software for any
purpose.  It is provided "as is" without express or implied
warranty.
```

`protocols/wlr-output-management-unstable-v1.xml` is the wlroots protocol, copied from the reference's `protocols/` directory unchanged. Its own notice, which the file keeps:

```
Copyright © 2019 Purism SPC

Permission to use, copy, modify, distribute, and sell this
software and its documentation for any purpose is hereby granted
without fee, provided that the above copyright notice appear in
all copies and that both that copyright notice and this permission
notice appear in supporting documentation, and that the name of
the copyright holders not be used in advertising or publicity
pertaining to distribution of the software without specific,
written prior permission.  The copyright holders make no
representations about the suitability of this software for any
purpose.  It is provided "as is" without express or implied
warranty.
```

The ext-* protocols are not copied: they come from the system's wayland-protocols at build time.

## Data services

| Service | Used for | Terms |
|---|---|---|
| [Open-Meteo](https://open-meteo.com/) forecast API | The Weather widget (`WX-03`) | Data under CC BY 4.0; credited on the Weather sub-page (D139) |
| Open-Meteo geocoding API, with data from [GeoNames](https://www.geonames.org/) | The location search in Settings (`WX-01`) | GeoNames data under CC BY 4.0; credited on the same line |

## Linked at build time, not bundled

Shelly links these as system libraries. They are not distributed with Shelly's source; their licences apply to whoever distributes binaries.

| Library | Used for | Licence |
|---|---|---|
| GTK 4, gtkmm 4, glibmm, libsigc++ | UI toolkit, main loop, signals | LGPL-2.1-or-later |
| gtk4-layer-shell | Layer surfaces and session lock | MIT |
| toml++ | Reading and writing `config.toml` | MIT |
| Fontconfig | Registering the icon font privately | MIT-style (Fontconfig licence) |
| Catch2 (tests only) | Unit tests | BSL-1.0 |
| wayland-client, wayland-protocols, wayland-scanner | Extra Wayland protocols | MIT |
| nlohmann/json (header-only) | Compositor IPC, Open-Meteo responses | MIT |
| WirePlumber (libwireplumber-0.5), PipeWire | Audio | MIT |
| libsoup 3 | HTTP for weather and the place search | LGPL-2.0-or-later |
