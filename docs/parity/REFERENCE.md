# The reference checkout

Record of the Noctalia checkout Shelly is built against (`REF-01`), and a map from each Shelly feature to the reference files that implement it (`REF-03`, §2.5).

## Which checkout

| | |
|---|---|
| Path | `../noctalia-main`, a sibling of this repository |
| Identified by | `ARCHITECTURE.md`, `example.toml` and `meson.build` at its root (`REF-01`) |
| Version | **5.5.0**, from its `VERSION` file |
| Commit | **The v5.5.0 release**, as confirmed by the owner (D31). The folder is a source archive without `.git`; upstream's `v5.5.0` tag is commit `c2573248a89470383e41b8e1ac432424691cbc1f`. |
| Licence | MIT, "Copyright (c) 2026 noctalia-dev" (`LICENSE`) |
| Read on | 2026-11-16 |

The checkout is read-only (`REF-02`). Nothing in Shelly's build refers to it.

## What was read, and how far to trust this file

Read in full: `ARCHITECTURE.md`, `LICENSE`, `CREDITS.md`, `.clang-format`, `meson_options.txt`, `lib/ui/style.h`, `lib/ui/palette.h`, the "Noctalia" dark entry of `src/theme/builtin_palettes.cpp`, and the `[weather]` and `[location]` sections of `example.toml`.

The feature map below comes from a survey of the tree: each file was either opened and seen to be involved, or matched by name next to one that was. It is a list of **where to start reading**, not a parity record. Every `[REF]` feature still gets its own `docs/parity/<feature>.md` before any code (`REF-10`), and that file is where paths, keys, defaults and ranges are confirmed.

Not yet read: `CONTRIBUTING.md`, `BUILDING.md`, most of `example.toml`, and `docs/user/`. They are read per feature, with the parity file.

## Facts that shape the port

- **No GTK, no GLib main loop.** The reference has its own renderer, scene graph and poll-based main loop (`MainLoop`, `PollSource`). Services expose file descriptors to that loop. Porting a service means replacing that with GLib sources (§2.2).
- **No standalone shader files.** All GLSL lives in C++ string literals (`src/shell/render/programs/*.cpp`).
- **Tests** use the project's own header (`tests/test_check.h`), not Catch2, doctest or GoogleTest.
- **HTTP** is libcurl's multi interface (`src/net/http_client.cpp`).
- **Config**: TOML through toml++; inotify hot reload with a 150 ms debounce (`src/config/config_service.cpp`). The settings GUI does not write the user's file: it writes overrides to `~/.local/state/noctalia/settings.toml`. Shelly writes the one `config.toml` instead (`CFG-04`).
- **IPC** is an AF_UNIX socket in `$XDG_RUNTIME_DIR`. Shelly uses GApplication instead (`ARCH-01`), so none of it is ported.
- **Bars are named** (`[bar.main]`), because the reference supports several. Shelly has one `[bar]`.

## Where the reference differs from the requirements

These were found while surveying. Those that needed a decision have one in `docs/DECISIONS.md`.

| Requirement | What the reference does | Consequence |
|---|---|---|
| `WS-16` "A workspace with an urgent window flashes exactly as in the reference" | No flash, blink or pulse was found. Urgent workspaces are drawn in `urgent_color`, nothing more. | Nothing to copy. Decided: no flash (D34). |
| `BTW-01`, `BTW-02` "the reference's Bluetooth panel" | There is no Bluetooth panel. The widget opens the control center's Bluetooth tab (`src/shell/control_center/tabs/bluetooth_tab.cpp`). | The panel is ported from that tab, as `NTW-02` already says for notifications. |
| `CLK-04` "the reference's month view" | The month view (`src/shell/calendar/calendar_view.cpp`) is used by the control center's calendar tab and a desktop widget, not by a clock popup. | Same: port the view into a popup. |
| `LOCK-06` "PAM on a worker thread" | PAM runs in a separate helper executable, `noctalia-pam-helper`, that the shell forks (`src/auth/pam_authenticator.cpp`). | Decided: Shelly uses a helper process too (D35). |
| `ARCH-12` generic backend uses `wlr-output-power-management` | The reference has no such protocol. Output power goes through each compositor's IPC; the generic path runs `wlr-randr --on/--off`. | The protocol path is new code, not a port. |
| `WX-01`, `REF-20` | Geolocation and geocoding call `https://api.noctalia.dev/geolocate` and `/geocode` (`src/system/location_service.cpp`). Weather itself goes straight to Open-Meteo. | Geocoding is rewritten against Open-Meteo, as `REF-20` requires. |
| `CLW-04`, `NOT-05` | Clipboard and notification history are stored encrypted (libsecret, libsodium). | Assumption 17, confirmed by the owner (D44): Shelly stores them unencrypted in user-only files. |
| `DS-30` font | The owner-supplied `assets/tabler.ttf` is byte-identical to the reference's `lib/assets/fonts/noctalia-tabler.ttf`, and its internal family name is `noctalia-tabler-icons`. | Works as is. The name touches `REF-22`; kept as an accepted exception (D32). |

## Feature map

Paths are relative to the checkout. `*_widget_definition.cpp` beside a widget holds that widget's settings schema; default click and scroll actions are in `src/shell/bar/widget_gesture_defaults.cpp`.

| Shelly feature | Logic and services | UI in the reference (rebuilt in GTK, not ported) | Config schema and docs |
|---|---|---|---|
| Bar | `src/shell/bar/bar.cpp` (auto-hide, smart auto-hide, hover highlight, tooltips), `widget.cpp`, `widget_factory.cpp` | `src/shell/tooltip/tooltip_manager.cpp` | `src/config/schema/config_schema_bar.cpp`; `docs/user/bar/index.mdx`; `example.toml` `[bar.main]` |
| Launcher widget | — | `src/shell/bar/widgets/launcher_widget.cpp` | `docs/user/bar/widgets/launcher.mdx` |
| Wallpaper widget and picker | `src/shell/wallpaper/wallpaper_paths.cpp`, `panel/wallpaper_scanner.cpp` | `src/shell/bar/widgets/wallpaper_widget.cpp`, `src/shell/wallpaper/panel/wallpaper_panel.cpp` | `docs/user/bar/widgets/wallpaper.mdx`, `docs/user/desktop/wallpaper.mdx` |
| Active window | `src/compositors/compositor_platform.cpp` (`activeToplevel()`), `src/shell/wayland/wayland_toplevels.cpp`, `src/system/icon_resolver.cpp`, `desktop_entry.cpp` | `src/shell/bar/widgets/active_window_widget.cpp` | `docs/user/bar/widgets/active-window.mdx` |
| Weather | `src/system/weather_service.cpp` (Open-Meteo), `src/system/location_service.cpp`, `src/system/day_night_schedule.cpp` (`computeSolarTimes()`) | `src/shell/bar/widgets/weather_widget.cpp` | `docs/user/services/weather.mdx`, `location.mdx`; `example.toml` `[weather]`, `[location]` |
| Workspaces | `src/compositors/workspace_backend.h` and the per-compositor backends; `workspace_alert_service.cpp` | `src/shell/bar/widgets/workspaces_widget.cpp` (hover colours around `updateHoverOverlay()`) | `workspaces_widget_definition.cpp`; `docs/user/bar/widgets/workspaces.mdx` |
| CPU, RAM | `src/system/system_monitor_service.cpp`, `cpu_stat.cpp` | `src/shell/bar/widgets/sysmon_widget.cpp` | `docs/user/services/system-monitor.mdx`; `example.toml` `[system.monitor]` |
| Network | `src/dbus/network/network_manager_service.cpp`, `inetwork_service.cpp`, `network_display.cpp` | `src/shell/bar/widgets/network_widget.cpp` | `docs/user/bar/widgets/network.mdx` |
| Battery | `src/dbus/upower/upower_service.cpp`; `src/system/brightness_service.cpp` (sysfs backlight, logind, `ddcutil`); `src/dbus/power/power_profiles_service.cpp` | `src/shell/bar/widgets/battery_widget.cpp`, `brightness_widget.cpp`, `power_profile_widget.cpp`; `src/shell/control_center/tabs/power_tab.cpp` | `docs/user/services/battery.mdx`, `brightness.mdx`; `example.toml` `[brightness]` |
| Audio | `src/pipewire/pipewire_service.cpp`, `wireplumber_mixer.cpp` | `src/shell/bar/widgets/volume_widget.cpp`, `src/shell/control_center/tabs/audio_tab.cpp` | `docs/user/services/audio.mdx`; `example.toml` `[audio]` |
| Clock, calendar | `src/time/time_format.cpp`, `time_service.cpp` | `src/shell/bar/widgets/clock_widget.cpp`, `src/shell/calendar/calendar_view.cpp` | `docs/user/bar/widgets/clock.mdx`, `docs/user/configuration/date-format-tokens.mdx` |
| Notifications | `src/dbus/notification/notification_service.cpp` (daemon), `src/notification/notification_manager.cpp`, `notification_history_store.cpp`, `notification_filter.cpp` | `src/shell/notification/notification_toast.cpp`, `src/shell/bar/widgets/notification_widget.cpp`, `src/shell/control_center/tabs/notifications_tab.cpp` | `src/config/schema/config_schema_notifications.cpp`; `docs/user/services/notifications.mdx`; `example.toml` `[notification]` |
| Clipboard | `src/shell/wayland/clipboard_service.cpp`, `clipboard_globals.cpp` (ext-data-control, wlr-data-control) | `src/shell/clipboard/clipboard_panel.cpp`, `src/shell/bar/widgets/clipboard_widget.cpp` | `src/config/schema/config_schema_shell.cpp` (`clipboard_*`); `docs/user/configuration/shell.mdx` |
| Bluetooth | `src/dbus/bluetooth/bluetooth_service.cpp`, `bluetooth_agent.cpp` | `src/shell/bar/widgets/bluetooth_widget.cpp`, `src/shell/control_center/tabs/bluetooth_tab.cpp` | `docs/user/services/bluetooth.mdx`; `example.toml` `[bluetooth]` |
| Session | `src/shell/session/session_action_runner.cpp` (command fallbacks; logout through the compositor platform), `src/dbus/logind/logind_service.cpp` (sleep and lock signals, inhibitors) | `src/shell/session/session_panel.cpp`, `src/shell/bar/widgets/session_widget.cpp` | `config_schema_shell.cpp` (`shellSessionSchema`); `docs/user/configuration/shell.mdx` "Session panel". Not in `example.toml`. |
| Wallpaper | `src/shell/wallpaper/wallpaper.cpp` (automation, layer surface), `wallpaper_geometry.cpp`, `wallpaper_shuffle_state.cpp`; `src/shell/backdrop/backdrop.cpp`, `wallpaper_renderer.cpp` | Shaders: `src/shell/render/programs/wallpaper_program.cpp` (fade, wipe, disc, stripes, zoom, honeycomb, vortex, pixel, diamond, golden, melt, crt), `wallpaper_sampling_glsl.h`; blur in `lib/render/programs/blur_program.cpp` | `src/config/schema/config_schema_desktop.cpp`; `docs/user/desktop/wallpaper.mdx`; `example.toml` `[wallpaper]`, `[wallpaper.automation]`, `[backdrop]` |
| Launcher | `src/launcher/app_provider.cpp` (scoring), `fuzzy_match.cpp` (vendored fzy), `usage_tracker.cpp`, `src/system/desktop_entry.cpp`, `desktop_entry_launch.cpp`; calculator: `src/launcher/math_provider.cpp` (libqalculate) | `src/shell/launcher/launcher_panel.cpp` (usage boost, `app_grid`) | `config_schema_shell.cpp`; `docs/user/launcher/index.mdx`; `example.toml` `[shell.launcher]` |
| Lock screen | `src/shell/lockscreen/lock_screen.cpp`, `lock_surface.cpp` (ext-session-lock-v1); `src/auth/pam_authenticator.cpp`, `pam_helper_main.cpp`, `fingerprint_authenticator.cpp` | `lockscreen_login_box.cpp`; shader `src/shell/render/programs/lockscreen_transition_program.cpp` | `config_schema_desktop.cpp`; `docs/user/configuration/shell.mdx` "Lock screen"; `example.toml` `[lockscreen]` |
| OSD | — | `src/shell/osd/osd_overlay.cpp`, `audio_osd.cpp`, `brightness_osd.cpp`, `lock_keys_osd.cpp` | `config_schema_notifications.cpp` (`osdSchema`, `osdKindsSchema`); `example.toml` `[osd]`, `[osd.kinds]` |
| Power (idle mechanics) | `src/idle/idle_manager.cpp` (ext-idle-notify-v1), `idle_inhibitor.cpp`, `src/dbus/idle/screensaver_service.cpp` | — | `src/config/schema/config_schema_system.cpp`; `docs/user/services/idle.mdx` |
| Night light | `src/system/gamma_service.cpp` (wlr-gamma-control), `day_night_schedule.cpp` | — | `config_schema_system.cpp`; `docs/user/services/night-light.mdx`; `example.toml` `[nightlight]` |
| Compositor backends | `src/compositors/compositor_detect.cpp`, `compositor_platform.cpp`; `hyprland/`, `niri/`, `mango/`, `ext_workspace/`; `src/shell/wayland/foreign_toplevels.cpp`, `output_management_globals.cpp` | — | `docs/user/compositor-settings/hyprland.mdx`, `niri.mdx`, `mango.mdx` |
| Colours and style | `src/theme/builtin_palettes.cpp` ("Noctalia", the default), `fixed_palette.cpp` (derived roles), `lib/ui/palette.h`, `lib/ui/style.h` | — | `docs/user/theming/palette.mdx` |
| Glyphs | `lib/assets/fonts/noctalia-tabler.ttf`, `lib/assets/fonts/tabler.json`, `lib/render/text/glyph_registry.cpp` (curated aliases) | — | `tools/generate_tabler_metadata.py` |
| Click outside a panel | `src/shell/panel/panel_click_shield.cpp`, `panel_manager.cpp`; `src/shell/wayland/hyprland/focus_grab_service.cpp` | — | See `docs/DECISIONS.md`, D8 |

Protocol XML the reference carries in `protocols/` (available for reuse, §3.1): `dwl-ipc-unstable-v2`, `hyprland-focus-grab-v1`, `hyprland-toplevel-mapping-v1`, `wlr-data-control-unstable-v1`, `wlr-foreign-toplevel-management-unstable-v1`, `wlr-gamma-control-unstable-v1`, `wlr-layer-shell-unstable-v1`, `wlr-output-management-unstable-v1`, and others Shelly does not need. The `ext-*` protocols come from the system `wayland-protocols` package.

## Values copied so far

| What | From | Into |
|---|---|---|
| Accent colour roles, dark variant of the default palette "Noctalia": `primary #f7e9a8`, `on_primary #302c1e`, `secondary #b3b8ed`, `on_secondary #252740`, `tertiary #a0ddc0`, `on_tertiary #1d3029`, `error #ed8296`, `on_error #3b2029`, `hover #a0ddc0`, `on_hover #1d3029` | `src/theme/builtin_palettes.cpp`, lines 675 to 690 | `data/css/tokens.css` (`DS-11`); pinned by `tests/test_tokens.cpp` |
| Formatting style | `.clang-format` | `.clang-format` (`NFR-08`) |
| Focus ring colour is the `secondary` role | `lib/ui/palette.h`, `focusRingColorSpec()` | `--shelly-focus-ring` |
| Bar thickness default 34 | `lib/ui/style.h`, `barThicknessDefault` | Matches `BAR-01` |

The reference's surface colours (`surface #15162e` and its containers) are deliberately **not** copied: `DS-11` gives Shelly its own near-black surfaces.
