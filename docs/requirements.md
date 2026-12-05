# Shelly — Requirements

Shelly is a lean desktop shell for Wayland window managers (Hyprland, niri, MangoWM and similar), inspired by Noctalia. It is written in C++ with GTK4 and ships with a GTK4 Settings app. It implements a deliberately small subset of Noctalia: what is listed in this document and nothing else.

| | |
|---|---|
| Version | 1.0 — 2026-11-15 |
| Derived from | The owner's brief (`shelly.txt`) and the Noctalia v5 documentation (checked against v5.5.0) |
| Reference code | Noctalia v5 source tree in a sibling folder of this repo (see §2) |

## Contents

0. How to use this document
1. Product overview
2. Reference implementation: Noctalia v5
3. Technology and architecture
4. Design system
5. Settings app
6. Functional requirements
7. Non-functional requirements
8. Build and packaging
9. Testing and definition of done
10. Milestones
11. Assumptions and open questions
- Appendix A: Configuration file
- Appendix B: Default bar layout
- Appendix C: GNOME accent colours
- Appendix D: Links

---

## 0. How to use this document

This section is addressed to Claude Code.

- **This file defines scope.** If something is not written here, it is not part of Shelly.
- **IDs are stable.** Every requirement has an ID such as `BAR-03`. Cite IDs in commits, TODOs, tests and questions.
- **Keywords.** MUST = required for the feature to count as done. SHOULD = expected unless there is a stated reason not to. MAY = optional.
- **Tags.**
  - `[REF]` means "copy Noctalia". Behaviour, settings, defaults and ranges come from the reference source. Follow the parity procedure in §2.3 instead of designing from scratch.
  - `[NEW]` means specific to Shelly and specified here in full.
  - `[ASSUMED]` marks a gap in the brief that was filled with a reasonable default. Build it as written, keep it cheap to change, and see §11.
- **`SCOPE-01` Scope guard.** Do not add settings, widgets, sidebar entries, panels, IPC commands or dependencies that are not listed here, even when Noctalia has them. The owner is building Shelly precisely because they do not want all of Noctalia.
- **`SCOPE-02` Reference first.** Before writing logic for anything, check whether the reference already solves it and adapt that (§2).
- **`SCOPE-03` Ask instead of guessing.** Record unresolved points in `docs/OPEN_QUESTIONS.md` and raise them. Record the decisions you do make in `docs/DECISIONS.md` with a one-line rationale.
- **`SCOPE-04` Work in the order of §10** and meet each milestone's exit criteria before starting the next.
- Keep a short `CLAUDE.md` at the repo root that points to this file and lists the build, run and test commands.

---

## 1. Product overview

### 1.1 What Shelly is

One long-running process that provides the shell layer around a compositor: a bar with widgets, popups for those widgets, an application launcher, wallpaper, lock screen, notification daemon, OSD, idle and power handling, and night light. A separate Settings app configures all of it.

### 1.2 Goals

- **G1.** Cover the feature list in §6 completely, and nothing beyond it.
- **G2.** Look and feel like the work of an experienced product designer: modern, calm, consistent across every surface, and usable without reading documentation (§4).
- **G3.** Reuse the reference's logic wherever possible instead of re-deriving it.
- **G4.** Every setting is editable in the Settings app, applies live, and can be found through search.
- **G5.** Work on Hyprland, niri and MangoWM, and degrade gracefully on other layer-shell compositors.

### 1.3 Non-goals

These exist in Noctalia and are explicitly out of scope:

control center · dock · desktop widgets · system tray · media/MPRIS widget · taskbar · audio visualizer · caffeine · keyboard-layout and lock-keys widgets · privacy indicator · screenshot tool · window switcher · theme engine (palettes, light/dark mode, wallpaper-derived colours, app theming, templates) · plugins · hooks · setup wizard · greeter sync · polkit agent · hot corners · screen corners · telemetry · translations · multiple bars · per-monitor bar overrides · widget capsules and capsule groups · custom widget actions.

A reference option that only makes sense together with one of these is dropped with it.

### 1.4 Target environment

- Linux, Wayland only. The compositor must support `wlr-layer-shell`. The lock screen needs `ext-session-lock-v1`.
- First-class compositors: Hyprland, niri, MangoWM. Others are best effort through generic protocols (§3.3).
- Laptops and desktops, one or more monitors, fractional scaling, optional game controller.
- UI language: English only.

---

## 2. Reference implementation: Noctalia v5

### 2.1 Where it is and what it is

- **`REF-01`** The reference is a Noctalia v5 checkout in a sibling folder of this repo (for example `../noctalia`). Identify it by the presence of `ARCHITECTURE.md`, `example.toml` and `meson.build`. Record the resolved path and its exact version (tag or commit) in `docs/parity/REFERENCE.md`.
- **`REF-02`** The reference is read-only. Never modify it, never make it a build dependency, never vendor it wholesale.
- **`REF-03`** The local checkout is authoritative. Where this document, the online docs and the local source disagree about a `[REF]` detail, the local source wins; note the difference in the feature's parity file.

Facts that shape the porting strategy:

- Noctalia v5 is a native C++ shell built directly on Wayland and OpenGL ES with its own renderer. It has **no GTK or Qt dependency**.
- It builds with Meson, is configured in TOML with hot reload, and is controlled at runtime through `noctalia msg …` IPC.
- It ships compositor integrations for niri, Hyprland and Mango (among others) plus an `ext-workspace-v1` path.
- It is MIT-licensed.

Read these first, in this order: `ARCHITECTURE.md`, `CONTRIBUTING.md`, `example.toml`, `docs/user/` (the source of the online documentation), `BUILDING.md`.

### 2.2 What to port and what to rebuild

| Reference layer | Approach in Shelly |
|---|---|
| Compositor backends (Hyprland, niri, Mango, `ext-workspace-v1`, foreign-toplevel) | Port and adapt. |
| System services: audio, battery, brightness, bluetooth, network, system monitor, weather, location and sun times, notification daemon, clipboard history, idle, night-light gamma, session and power actions, PAM authentication, application index | Port and adapt. Swap its event loop, timers and HTTP for GLib equivalents where needed. |
| GLSL transition shaders (wallpaper and lock screen) | Port near-verbatim into `GtkGLArea` (§3.5). |
| Config keys, defaults and ranges of `[REF]` features | Keep names and defaults identical wherever the feature is kept. |
| Tabler glyph table and glyph choices per feature | Reuse. |
| Scene graph, custom widgets, layout, text rendering, animation engine, panels, Settings GUI | Do not port. Rebuild with GTK4 widgets and CSS. |

### 2.3 Parity procedure for `[REF]` features

- **`REF-10`** For each `[REF]` feature, before writing code:
  1. Locate its implementation and its user documentation (`docs/user/**`, `example.toml`).
  2. Write `docs/parity/<feature>.md` containing: the reference files read; every setting with key, type, default and range; behaviours and edge cases; anything dropped and why.
  3. Implement against that file and tick items off as they land.
- **`REF-11`** A reference option may be dropped only when it depends on a §1.3 non-goal, or when this document says so. Otherwise it is kept, with the same default.
- **`REF-12`** Kept options appear in the Settings app on the page of the feature they belong to, grouped the way the reference's own Settings GUI groups them.

### 2.4 Hard rules

- **`REF-20`** Shelly MUST NOT call `noctalia.dev` or `api.noctalia.dev` endpoints (IP geolocation, external IP lookup, telemetry and similar). Those are the Noctalia project's own services. Weather and geocoding go straight to Open-Meteo. If the reference geocodes an address through its own endpoint, use Open-Meteo's geocoding API instead.
- **`REF-21`** Keep the MIT copyright notice on ported code and list Noctalia, Tabler Icons and other third-party material in `THIRD_PARTY_NOTICES.md`. Check the `LICENSE` file in the reference checkout.
- **`REF-22`** No Noctalia names, logos or bundled wallpapers in Shelly's UI or assets.

### 2.5 Feature map

| Shelly feature | Reference area (v5 names) |
|---|---|
| Bar | `[bar.*]`: thickness, position, background opacity, font weight, auto-hide, smart auto-hide, hover highlight, tooltips |
| Launcher widget | `launcher` widget |
| Wallpaper widget and picker | `wallpaper` widget, wallpaper panel |
| Active window | `active_window` widget |
| Weather | `weather` widget, `[weather]`, `[location]` |
| Workspaces | `workspaces` widget |
| CPU, RAM, GPU, Disk | `sysmon` widget, system monitor service. The GPU and Disk widgets, the temperatures and the click are `[NEW]` (`SYS-03` to `SYS-07`, `GPU-01` to `GPU-13`, `DISK-01` to `DISK-10`) |
| Network | `network` widget, network service |
| Battery | `battery`, `brightness`, `power_profile` widgets and their services |
| Audio | `volume` widget, audio service |
| Clock / calendar | `clock` widget, calendar view |
| Notifications | `notifications` widget, `[notification]` |
| Clipboard | `clipboard` widget, clipboard panel, `[shell] clipboard_*` |
| Bluetooth | `bluetooth` widget, bluetooth service and panel |
| Session | `session` widget, `[shell.session]` |
| Wallpaper | `[wallpaper]`, `[wallpaper.automation]`, `[backdrop]` |
| Launcher | `[shell.launcher]`: Simple layout, `app_grid`, calculator provider |
| Lock screen | `[lockscreen]` |
| OSD | `[osd]`, `[osd.kinds]` |
| Power | `[idle]` (mechanics only; the settings model is Shelly's own) |
| Night light | `[nightlight]`, schedule keys of `[location]` |
| Sounds | Nothing: Shelly's own feature (§6.11). The reference's sound player and its `[audio]` sound keys are not ported |

---

## 3. Technology and architecture

### 3.1 Stack

These choices are fixed unless the owner changes them.

| Concern | Choice | Notes |
|---|---|---|
| Language | C++20 or newer | |
| UI toolkit | GTK ≥ 4.16 through gtkmm-4.0, no libadwaita | 4.16 gives CSS custom properties for runtime theming. `[ASSUMED]` |
| Layer shell and session lock | gtk4-layer-shell ≥ 1.1 | Provides both `gtk4-layer-shell.h` and `gtk4-session-lock.h`. |
| Build | Meson + Ninja | Same as the reference. |
| Config format | TOML (toml++) | Same format as the reference, so `[REF]` keys can keep their names. |
| Extra Wayland protocols | `wayland-client` + `wayland-scanner` | Reuse the reference's protocol XML and scanner setup. |
| D-Bus | GDBus (Gio) | UPower, logind, BlueZ, NetworkManager, power-profiles-daemon, AccountsService, Notifications, ScreenSaver. |
| Audio | PipeWire, as in the reference | |
| Authentication | PAM | |
| HTTP | libsoup 3 or libcurl | Weather and geocoding only. |
| Calculator | libqalculate, as in the reference (verify) | Offline; no exchange-rate downloads. |
| Shader effects | `GtkGLArea` with OpenGL ES | |
| Input devices | libudev + libevdev | Game controller activity (§6.9). |
| CPU and GPU figures | procfs and sysfs; NVIDIA's management library at run time | No root, no helper programs (`SYS-05`, `GPU-11`). |
| Tests | Catch2, doctest or GoogleTest | Pick one. |

### 3.2 Executables

- **`ARCH-01`** `shelly` is the shell: a single-instance `Gtk::Application`. The same binary is the CLI; `shelly msg …` is forwarded to the running instance through GApplication's command-line handling (no custom socket).
- **`ARCH-02`** `shelly-settings` is the Settings app, a separate process so that a crash in Settings can never take down the bar or the lock screen.
- **`ARCH-03`** Both link a static `libshelly-core` (config schema and store, design tokens, glyph table, shared UI components).
- **`ARCH-04`** `shelly-pam-helper` is a small helper the shell starts for each lock-screen authentication (`LOCK-06`), as the reference does. It is installed in the libexec directory, is not meant to be run by the user, and links neither GTK nor `libshelly-core`.

### 3.3 Layers

Dependencies point downwards only.

```
ui/          bar, widgets, panels, toasts, OSD, launcher, lock screen, wallpaper
services/    state + signals, no widgets (audio, battery, network, notifications, idle, ...)
compositor/  CompositorBackend interface + hyprland / niri / mango / generic
core/        config, tokens, glyphs, utilities (no GTK widgets, unit-testable)
```

- **`ARCH-10`** Widgets never talk to D-Bus, sockets or Wayland protocols directly. They read state from a service and call methods on it.
- **`ARCH-11`** `CompositorBackend` exposes: workspaces (id, name, output, focused, occupied, urgent); switch to workspace, including an empty one; active window (app id, title, output); toggle maximize and close for the active window; output list with modes and a way to set the refresh rate; output power on/off; log out; overview state where the compositor reports it.
- **`ARCH-12`** The backend is chosen at startup from the environment. The generic backend uses `ext-workspace-v1`, `wlr-foreign-toplevel-management`, `wlr-output-management` and `wlr-output-power-management` where available. Missing capabilities disable the dependent UI instead of failing (§7).
- **`ARCH-13`** Services handle their peer disappearing and reappearing (D-Bus name owner changes, compositor socket reconnects) without a restart.

### 3.4 Suggested repository layout

```
shelly/
├── meson.build
├── requirements.md
├── CLAUDE.md
├── docs/
│   ├── DECISIONS.md  OPEN_QUESTIONS.md  CONFIG.md (generated from the schema)
│   ├── design/DESIGN.md
│   └── parity/                 one file per [REF] feature, plus REFERENCE.md
├── data/
│   ├── css/                    tokens.css, components.css, one file per surface
│   ├── fonts/tabler-icons.ttf
│   ├── icons/launcher/*.svg
│   ├── shaders/                transition shaders ported from the reference
│   ├── pam/shelly
│   └── io.shelly.Settings.desktop
├── protocols/                  Wayland protocol XML
├── src/
│   ├── core/
│   ├── compositor/             backend.hpp, hyprland/, niri/, mango/, generic/
│   ├── services/
│   ├── ui/
│   │   ├── components/         shared widgets (§4.3)
│   │   ├── bar/                bar window, lanes, widget host
│   │   ├── widgets/            one folder per bar widget
│   │   ├── panels/             launcher, clipboard, session, calendar, notifications, ...
│   │   └── toast/  osd/  lock/  wallpaper/
│   ├── settings/               shelly-settings: window, sidebar, search, pages
│   ├── shell_main.cpp
│   └── settings_main.cpp
└── tests/
```

Application IDs `io.shelly.Shell` and `io.shelly.Settings` are placeholders; rename them to a domain the owner controls.

### 3.5 GTK4 and Wayland notes

Known traps. Each one has cost other GTK4 shells time.

- **`ARCH-20` Link order.** gtk4-layer-shell must be linked before `libwayland-client`; otherwise layer-shell setup fails and Shelly's surfaces come up as ordinary windows. See its `linking.md` and verify the order in the final binary.
- **`ARCH-21` Extra protocols share GDK's connection.** Bind additional globals on the `wl_display` obtained from GDK (`gdk_wayland_display_get_wl_display`) with your own registry listener, on the main thread. Do not open a second Wayland connection unless a protocol requires it.
- **`ARCH-22` No rotated labels in GTK4.** `GtkLabel` has no `angle` property. Build one small `RotatedBin` container (swap axes in measure/allocate, apply a `GskTransform`) and use it wherever text is turned sideways.
- **`ARCH-23` Shaders.** `GskGLShader` is deprecated and unsupported by GTK's current renderers. All shader effects (wallpaper and lock transitions, blur) render in a `GtkGLArea`, with normal GTK widgets layered above it in a `GtkOverlay`.
- **`ARCH-24` Lock surfaces.** `ext-session-lock-v1` allows exactly one surface per output and no popups. Nothing on the lock screen may use `GtkPopover`, tooltips or dropdown menus.
- **`ARCH-25` Layer namespaces.** Give each kind of surface a stable namespace so users can write compositor layer rules: `shelly-bar`, `shelly-panel`, `shelly-launcher`, `shelly-toast`, `shelly-osd`, `shelly-wallpaper`, `shelly-backdrop`.
- **`ARCH-26` Theme independence.** Shelly's appearance must not depend on the user's GTK theme or user CSS. Base everything on GTK's built-in default theme and Shelly's own stylesheet, using `shelly-` prefixed style classes.
- **`ARCH-27` Clipboard history** needs a data-control protocol (`ext-data-control-v1` or `wlr-data-control`); the GDK clipboard API only sees the selection while a Shelly surface has focus.

### 3.6 Configuration

- **`CFG-01`** One file: `$XDG_CONFIG_HOME/shelly/config.toml`. Runtime state (history, usage counts, window size) lives in `$XDG_STATE_HOME/shelly/`; thumbnails and weather cache in `$XDG_CACHE_HOME/shelly/`.
- **`CFG-02`** A single schema table in `core/` is the only place a setting is declared: key, type, default, range or allowed values, label, description, search keywords, Settings page and group. Validation, the Settings search index, the "reset to default" action and `docs/CONFIG.md` are all generated from it.
- **`CFG-03`** A missing file means defaults. Invalid or out-of-range values are clamped or replaced by the default, logged, and reported once as a toast. A file that fails to parse keeps the last good configuration in effect. Config problems never crash or exit the shell.
- **`CFG-04`** Writes change one key at a time: take an advisory lock, re-read the file, apply the change, write to a temporary file, rename over the original. Both processes may write (Settings; the shell for values changed from popups such as the wallpaper slideshow toggle).
- **`CFG-05`** Both processes watch the file and reload on change (debounced ~100 ms). Hand edits are picked up the same way. Writes from the GUI normalise the file; comments are not preserved.
- **`CFG-06`** Every setting applies live, visibly within about 200 ms, without restarting the shell and without tearing down surfaces that do not need it.
- **`CFG-07`** `shelly --check-config` validates the file and prints problems with line numbers.

### 3.7 IPC

- **`IPC-01`** The commands below are the complete set. They exist so the owner can bind keys in the compositor.

| Command | Effect |
|---|---|
| `shelly` | Start the shell. If it is already running, print a message and exit. |
| `shelly msg launcher toggle` | Open or close the launcher. |
| `shelly msg clipboard toggle` | Open or close the clipboard panel. |
| `shelly msg session toggle` | Open or close the session panel. |
| `shelly msg wallpaper toggle` | Open or close the wallpaper picker. |
| `shelly msg lock` | Lock the session. |
| `shelly msg settings` | Open the Settings app, or focus it if it is open. |
| `shelly --version`, `shelly --check-config` | Informational. |

- **`IPC-02`** Panels opened through IPC appear on the focused output, centred, unless the feature says otherwise.

### 3.8 Multiple monitors

- **`MON-01`** One bar per connected output. Hotplug adds and removes bars without a restart.
- **`MON-02`** Each bar's workspace widget shows that output's workspaces.
- **`MON-03`** A panel opened from a bar widget appears on that bar's output.
- **`MON-04`** Toasts, OSD, wallpaper and lock screen follow the reference's multi-monitor behaviour for the options that are kept.

---

## 4. Design system

The brief asks for a UI that is modern, aesthetic, consistent and easy to use, at the level of an experienced professional designer. This section turns that into rules that can be checked.

### 4.1 Principles

- **`DS-01` One visual language.** The bar, popups, panels, toasts, OSD, launcher, lock screen and the Settings app share the same tokens and the same components. No surface gets bespoke styling.
- **`DS-02` Quiet chrome.** Flat surfaces, hairline borders, generous spacing. Accent colour signals state (focused, active, urgent, error); it is never decoration.
- **`DS-03` Predictable interaction.** The same gesture means the same thing on every widget (§4.5).
- **`DS-04` No jitter.** Values that change (clock, percentages, temperature) use tabular figures and reserve the width of their widest value, so the bar never shifts by a pixel. Exception (owner, 2026-11-20, D252): bar widgets use tabular figures but reserve no width, so they shift when a value gains or loses a digit.
- **`DS-05` Short, purposeful motion.** Animations show where something came from. They never make the user wait.

### 4.2 Tokens

- **`DS-10`** All colours, sizes, radii and durations used anywhere in the UI come from the tokens below, defined once in `data/css/tokens.css` as CSS custom properties and mirrored in `core/` for code that needs them (GL, drawing). No hard-coded values elsewhere.
- **`DS-11`** Colour roles use Noctalia's role names so reference colour settings map directly.

| Role | Default | Use |
|---|---|---|
| `surface` | `#0B0B0E` | "Premium black". Bar background (default), panel and toast background. |
| `surface_container_low` | `#111115` | Subtle raised areas. |
| `surface_container` | `#17171C` | Cards, inputs, list-row hover. |
| `surface_container_high` | `#1E1E24` | Pressed and selected rows. |
| `outline_variant` | `#2A2A33` | Hairline borders and separators. |
| `on_surface` | `#ECECF1` | Primary text and icons. |
| `on_surface_variant` | `#9C9CA8` | Secondary text, inactive icons. |
| `primary`, `on_primary`, `secondary`, `on_secondary`, `tertiary`, `on_tertiary`, `error`, `on_error`, `hover`, `on_hover` | Dark variant of the reference's built-in default palette | Accents and state. Copy the values from the reference; do not invent them. |
| `scrim` | black at 50 % | Behind centred panels. |
| GNOME accents | Appendix C | Offered in workspace colour dropdowns. |

The surface values are a starting point for the design pass (§4.6) and may be tuned there, as long as text contrast stays at or above 4.5:1.

| Token group | Values |
|---|---|
| Spacing | 4 px grid: 4, 8, 12, 16, 24, 32. |
| Radius | 6 (chips, small controls), 8 (buttons, inputs, list rows), 12 (cards), 16 (panels, toasts, OSD), full (pills, avatars). |
| Border | 1 px `outline_variant` on panels, cards and inputs. |
| Elevation | One shadow style for all floating surfaces. Nothing else casts a shadow. |
| Type sizes | Bar text: Bar ▸ Font size. Elsewhere: caption 11, body 13, title 15, heading 20; in the Settings app larger: caption 14, body 16, title 19, heading 26 (D250, D253), in popups, panels, toasts and the OSD caption 14, body 16, title 18, heading 22 (D257, D258), on the lock screen caption 14, body 16, title 18, heading 26 (D256); lock-screen clock is display-sized. |
| Type weights | Regular 400, Medium 500, Semibold 600, Bold 700. |
| Numerals | Tabular figures for anything that updates. |
| Icon sizes | Bar icons scale with bar font size. 18 in panels, 24 on large buttons. |
| Motion | 120 ms hover and press; 180 ms popup open and close (fade plus an 8 px slide from the anchor side); 200 ms bar auto-hide slide; 240 ms page transitions. One standard ease-out curve. |
| Reduced motion | When GTK animations are disabled, everything is instant. |

- **`DS-12`** The font family for all surfaces comes from Appearance ▸ Font family (§6.1).

### 4.3 Components

- **`DS-20`** Build each component once in `ui/components/` and reuse it everywhere, including the Settings app: Panel (anchored or centred floating surface with optional header), Card, Row (label, description, control), Switch, Slider with value label, Segmented control, Dropdown (optionally with colour swatches), Stepper, Text field (optional leading icon), Icon button, Button (default, primary, destructive), Progress bar, Chip, Reorderable list, Tooltip, Toast, Empty state, Scroll area.
- **`DS-21`** No stock-themed GTK widget is visible anywhere. Every control is styled through the shared stylesheet in all its states: rest, hover, pressed, focused, disabled, selected.
- **`DS-22`** Every component has a visible keyboard focus ring.

### 4.4 Icons

- **`DS-30`** All UI glyphs come from the Tabler Icons TTF, bundled at `data/fonts/tabler-icons.ttf` and registered privately at startup (not installed system-wide). An `Icon` component renders a glyph by name.
- **`DS-31`** A name-to-codepoint table is generated at build time (reuse the reference's table if it has one). Unknown names fail the build, not at runtime.
- **`DS-32`** Use the outline style throughout. Use the same glyph for the same concept everywhere, and the reference's glyph choices for matching features.
- **`DS-33`** Images that are not glyphs: application icons from the icon theme (launcher, active window, notifications), the user's avatar, wallpapers, and the launcher widget's custom SVG.

### 4.5 Interaction rules

- **`DS-40` Hover on bar widgets** is the reference's `hover_highlight`: a soft tint of the hovered widget in its own foreground colour. It never changes layout or spacing. A widget whose popup is open keeps that tint until the popup closes.
- **`DS-41` Tooltips.** Every bar widget and every icon-only control has a tooltip. Bar tooltips open on the side of the bar that faces into the screen. Delay about 500 ms. Tooltips are styled, single-line where possible, and never contain controls.
- **`DS-42` Panels and popups.**
  - Only one is open at a time. Opening another closes the first.
  - Clicking the widget again, clicking outside, or pressing Escape closes it.
  - "Near widget" means aligned to the widget along the bar, 8 px from the bar edge, clamped to stay on screen. "Centre" means centred on the output.
  - The bar stays revealed while a panel opened from it is open (auto-hide modes).
  - Panels take keyboard focus only when they contain text input or need keyboard navigation.
- **`DS-43` Scroll.** One wheel notch is one step. Smooth-scroll deltas from touchpads are accumulated to a threshold so a swipe does not skip ten workspaces.
- **`DS-44` Gestures per widget.** This table is complete. Cells with "—" do nothing; do not invent gestures.

| Widget | Left click | Right click | Scroll |
|---|---|---|---|
| Launcher | Toggle launcher | — | — |
| Wallpaper | Toggle wallpaper popup | — | — |
| Active window | Toggle maximize of the active window | Close the active window | — |
| Weather | — | — | — |
| Workspaces | Switch to the clicked workspace | — | Previous / next workspace |
| CPU | Show the other value: usage or temperature (`SYS-03`) | — | — |
| RAM | Show the other value: percentage or amount (`SYS-03`) | — | — |
| GPU | Show the other value: usage or temperature (`SYS-03`) | — | — |
| Disk | Show the other value: percentage or amount (`SYS-03`) | — | — |
| Network | Toggle Wi-Fi panel | As reference | — |
| Battery | Toggle battery popup | — | Brightness up / down |
| Audio | Toggle audio popup | Toggle output mute | Volume up / down |
| Clock | Toggle calendar popup | — | — |
| Notifications | Toggle history panel | As reference | — |
| Clipboard | Toggle clipboard panel | As reference | — |
| Bluetooth | Toggle Bluetooth panel | As reference | — |
| Session | Toggle session panel | — | — |

Scroll directions and step sizes follow the reference.

### 4.6 Design process

- **`DS-50`** Before building any UI, study the reference's visuals (its documentation and screenshots, and a running instance if one is available) and a handful of well-regarded Wayland rices and dotfiles (for example popular Hyprland and niri setups on r/unixporn, and shells such as Caelestia, DankMaterialShell and end-4's dotfiles). Note what makes them feel finished: spacing rhythm, alignment, icon weight, restraint with colour.
- **`DS-51`** Write `docs/design/DESIGN.md`: final token values, a spec for each component (sizes, paddings, states), and a layout sketch for every surface. Get it agreed before milestone M1 UI work.
- **`DS-52`** Build a dev-only `shelly-gallery` executable (not installed) that shows every component in every state. Use it for visual review.
- **`DS-53`** Review each finished surface against this checklist:
  - Everything aligns to the 4 px grid; paddings match their tokens.
  - Icons and text are optically centred on the same line.
  - Hover, pressed, focused and disabled states exist and look deliberate.
  - Long text truncates with an ellipsis; nothing clips or wraps unexpectedly.
  - Text contrast is at least 4.5:1.
  - It looks right at 1×, 1.25×, 1.5× and 2× scale, and on a vertical bar.
  - Nothing shifts when values update.

---

## 5. Settings app

### 5.1 Structure

- **`SET-01`** `shelly-settings` is a normal application window (not a layer surface), single instance. It opens through `shelly msg settings`, its desktop entry, or the launcher.
- **`SET-02`** Layout: a sidebar on the left with a search field at the top and the navigation list below it; the selected page on the right.
- **`SET-03`** The sidebar contains exactly these ten entries, in this order, each with a Tabler glyph. Nothing else: no About, no General, no extra pages. (Sounds was added on the owner's request on 2026-11-30.)

| # | Entry | Section |
|---|---|---|
| 1 | Appearance | §6.1 |
| 2 | Bar | §6.2, §6.3 |
| 3 | Wallpaper | §6.4 |
| 4 | Launcher | §6.5 |
| 5 | Lock Screen | §6.6 |
| 6 | Notifications | §6.7 |
| 7 | OSD | §6.8 |
| 8 | Sounds | §6.11 |
| 9 | Power | §6.9 |
| 10 | Night Light | §6.10 |

- **`SET-04`** A page is a title and one or more titled groups (cards) of rows. A row is a label, an optional description, and one control aligned to the right. The description wraps to at most two lines; longer text ends in an ellipsis and is shown in full as a tooltip.
- **`SET-05`** The Settings app uses the same tokens and components as the shell (§4) and is visually indistinguishable in style.
- **`SET-06`** Window: default about 960 × 660, minimum 720 × 480, size remembered. A compact custom title bar with the title and a close button, so it behaves well both tiled and floating.

### 5.2 Behaviour

- **`SET-10`** Changes apply immediately. There is no Apply, Save or Cancel. Sliders are debounced; text fields commit on Enter or focus loss.
- **`SET-11`** A setting that depends on another is disabled with a tooltip giving the reason, or hidden where §6 says "shown only when".
- **`SET-12`** A row whose value differs from its default SHOULD show a small reset button ("Reset to default").
- **`SET-13`** Everything is operable by keyboard: Tab between sidebar and page, arrow keys within the sidebar, Space/Enter to activate controls.
- **`SET-14`** If the shell is not running, Settings still edits the config file and shows a quiet banner saying changes will apply when Shelly starts.
- **`SET-15`** Options that cannot work on this system (missing daemon, unsupported protocol) are shown disabled with a short reason, not hidden.

### 5.3 Search

- **`SET-20`** The search field is always visible at the top of the sidebar. `Ctrl+F` focuses it.
- **`SET-21`** It matches setting labels, descriptions, keywords, group names and page names, case-insensitively, tolerating partial words. The index is built from the config schema (`CFG-02`), so every setting is searchable by construction.
- **`SET-22`** While the query is non-empty, results replace the navigation list. Each result shows the setting's label and its location, for example "Bar › Widgets › Workspaces".
- **`SET-23`** Choosing a result (click or Enter) opens the page or sub-page, scrolls the row into view and highlights it briefly.
- **`SET-24`** Escape clears the query and restores the navigation list. No matches shows an empty state.
- **`SET-25`** Search covers Shelly settings only.

### 5.4 Widget editor (Bar ▸ Widgets)

- **`SET-30`** Three lists titled Start, Center and End show all seventeen widgets in their current lanes and order.
- **`SET-31`** Each row has, left to right: drag handle, widget glyph, widget name, a settings (gear) button if the widget has settings, and an eye toggle.
- **`SET-32` Drag to reorder.** Rows can be dragged within a list and between lists. While dragging, the row lifts, a line shows the drop position, lists auto-scroll at their edges, and an empty list shows a drop target. Keyboard alternative (SHOULD): `Alt+↑/↓` moves the focused row, `Alt+←/→` moves it to the neighbouring lane.
- **`SET-33` Eye.** Toggles whether the widget is shown on the bar. A hidden widget's row stays in place, dimmed, with the eye-off glyph.
- **`SET-34` Gear.** Opens that widget's settings as a sub-page with a back button and breadcrumb ("Bar › Widgets › Workspaces"). Search results can link straight to it.
- **`SET-35`** Tooltips on the handle ("Drag to reorder"), the gear ("Configure …") and the eye ("Hide from bar" / "Show on bar").
- **`SET-36`** Every change is reflected on the bar immediately.

---

## 6. Functional requirements

### 6.1 Appearance

| ID | Setting | Control | Default | Applies to |
|---|---|---|---|---|
| `APP-01` | Font family | Searchable dropdown of installed families, each shown in its own face | Current system font | All Shelly surfaces **and** the system UI font |
| `APP-02` | Font size | Stepper, 8–20 pt | Current system size | The system UI font only |

- **`APP-03`** "System font" means the GSettings key `org.gnome.desktop.interface` `font-name` (`"<family> <size>"`), which GTK applications read. Shelly does not touch Qt configuration, the monospace font or the document font. `[ASSUMED]`
- **`APP-04`** On first run Shelly reads the current `font-name` and displays it. Nothing is written until the user changes a value.
- **`APP-05`** Text sizes inside Shelly are not affected by `APP-02`; they come from the design tokens and Bar ▸ Font size.
- **`APP-06`** If the GSettings schema is not installed, the family still applies to Shelly and the size row is disabled with a reason.

### 6.2 Bar

#### Settings

| ID | Setting | Control | Values | Default |
|---|---|---|---|---|
| `BAR-01` | Height | Stepper | 24–64 px | 34 |
| `BAR-02` | Position | Segmented | Top, Bottom, Left, Right | Top |
| `BAR-03` | Opacity | Slider | 0–100 % | 100 % |
| `BAR-04` | Colour | Colour button with hex field | Any colour | `#0B0B0E` (premium black) |
| `BAR-05` | Font size | Stepper | 9–20 px | 13 `[ASSUMED]` |
| `BAR-06` | Font boldness | Dropdown | Regular 400, Medium 500, Semibold 600, Bold 700 | Medium 500 (reference default) |
| `BAR-07` | Auto-hide | Segmented | Off, On, Smart | Off |
| `BAR-08` | Widgets | Widget editor (§5.4) | | Appendix B |

Notes:

- `BAR-01` is the bar's thickness: its height at Top and Bottom, its width at Left and Right. The label reads "Width" for vertical positions.
- `BAR-03` affects the bar background only. Widgets stay fully opaque.
- `BAR-04` is the background colour. Text and icon colour switch automatically between light and dark for contrast against it.
- `BAR-05` sets widget text size; glyphs scale with it.
- `BAR-06` is the weight of widget text. Individual widgets can override it where §6.3 says so.

#### Behaviour

- **`BAR-10`** One bar per output, on the layer-shell `top` layer, spanning the full length of its edge, flush to the edge, with square corners. `[ASSUMED]` (the brief lists no margin or radius settings).
- **`BAR-11`** Three lanes: Start, Center, End. Center is centred on the bar, not between the other lanes. When space runs out, the active-window title shrinks first (ellipsis); no widget overlaps another.
- **`BAR-12` Vertical bars.** At Left and Right the lanes run top to bottom and widgets stack their glyph above their text. Text that cannot fit is handled per widget (§6.3): the active-window title rotates, the network label hides, the clock uses its vertical format.
- **`BAR-13` Auto-hide Off.** Always visible and reserves space (exclusive zone) so windows do not go under it.
- **`BAR-14` Auto-hide On.** `[REF]` Hidden unless hovered. The bar slides out when the pointer leaves it and slides back when the pointer reaches the screen edge it lives on. A hidden bar reserves no space `[ASSUMED]`. Other details (hide delay, brief reveal on workspace switch) use the reference's defaults as fixed behaviour.
- **`BAR-15` Auto-hide Smart.** `[REF]` Visible while the active workspace on that output has no windows; hidden when it has any. While hidden it reveals from the screen edge exactly as in On. It re-evaluates on workspace change and on window open and close, and stays visible while the compositor's overview is open (niri).
- **`BAR-16`** Widget hover and tooltips follow `DS-40` and `DS-41`.
- **`BAR-17`** Colour, opacity, font and widget changes update the existing surfaces in place. Only a position change may recreate them.

### 6.3 Bar widgets

#### Common rules

- **`WGT-01`** There are exactly seventeen widgets: Launcher, Wallpaper, Active window, Weather, Workspaces, CPU, RAM, GPU, Disk, Network, Battery, Audio, Clock, Notifications, Clipboard, Bluetooth, Session. Each exists once, sits in exactly one lane, and has a shown/hidden flag. Widgets cannot be added, duplicated or removed.
- **`WGT-02`** Widget text uses the bar's font size and boldness unless the widget overrides it. A "Bold" switch means weight 700 when on and the bar's weight when off.
- **`WGT-03`** A widget whose backing service is unavailable (no Bluetooth adapter, no location set) renders nothing and takes no space. Its row in the widget editor shows a short "not available" hint.
- **`WGT-04`** Every widget has a tooltip (`DS-41`); the content is given per widget below.
- **`WGT-05`** Widget settings live on the widget's sub-page in the widget editor (`SET-34`).

#### Launcher widget `[NEW]`

A trigger for the launcher (§6.5) and nothing more. Launcher behaviour is configured on the Launcher page.

| ID | Setting | Values | Default |
|---|---|---|---|
| `LW-01` | Display | Icon, Text, Both | Icon |
| `LW-02` | Icon | A curated set of Tabler glyphs (as the reference offers), the SVGs bundled in `data/icons/launcher/`, or "Choose SVG file…" | The reference's default launcher glyph |
| `LW-03` | Text | Text field | "Apps" `[ASSUMED]` |
| `LW-04` | Bold text | Switch | Off |

- `LW-03` and `LW-04` are shown only when Display includes text; `LW-02` only when it includes the icon.
- Custom SVGs render at glyph size. Symbolic SVGs take the bar's foreground colour; others keep their own colours.
- Tooltip: "Launcher".

#### Wallpaper widget `[NEW]`

A glyph that opens the wallpaper popup.

| ID | Setting | Values | Default |
|---|---|---|---|
| `WPW-01` | Open near widget | Switch. Off opens the popup centred. | Off `[ASSUMED]` |

- **`WPW-02`** The popup contains, in this order:
  1. **Wallpaper list**: a scrollable thumbnail grid of the wallpaper folder (§6.4), current wallpaper highlighted. Clicking a thumbnail applies it with the configured transition. Thumbnails load lazily and are cached.
  2. **Transition**: the effect selector.
  3. **Auto slideshow**: switch.
  4. **Slideshow interval**: shown only when the slideshow is on.
- **`WPW-03`** Items 2–4 edit the same config keys as the Wallpaper page (`wallpaper.transition`, `wallpaper.automation.enabled`, `wallpaper.automation.interval_seconds`). A change in either place shows in the other.
- **`WPW-04`** A picked wallpaper applies to all outputs; with per-monitor folders enabled (§6.4) it applies to the output the popup is on.
- Tooltip: "Wallpaper".

#### Active window `[NEW]`

Shows the focused window's application icon and its title or application name.

| ID | Setting | Values | Default |
|---|---|---|---|
| `AW-01` | Display | Icon, Text, Both | Both |
| `AW-02` | Text when no window is active | Text field; empty shows nothing | Empty |
| `AW-03` | Bold text | Switch | Off |
| `AW-08` | Text | Window title, Application name | Window title |

- **`AW-04`** The title is limited to a maximum width and truncated with an ellipsis. The icon comes from the window's desktop entry, with a generic glyph as fallback.
- **`AW-05`** On vertical bars the text is rotated 90° so it reads along the bar: bottom-to-top on a left bar, top-to-bottom on a right bar (`ARCH-22`).
- **`AW-06`** Left click toggles maximize for the active window; where the compositor has no maximize, it toggles fullscreen. Right click closes the active window. With no active window, clicks do nothing.
- **`AW-07`** With no active window, the widget shows the `AW-02` text (no icon), or nothing if it is empty.
- **`AW-08`** Application name shows the `Name` of the window's desktop entry instead of its title, and the app id where no entry matches. Shown only while Display includes text. The tooltip is the same either way.
- Tooltip: the full window title and application name.

#### Weather `[REF]` logic, `[NEW]` settings

Shows a condition glyph and the current temperature.

| ID | Setting | Values | Default |
|---|---|---|---|
| `WX-01` | Location | Search field; pick one of the geocoded matches. The chosen place name is shown. | Not set |
| `WX-02` | Temperature unit | Celsius, Fahrenheit | Celsius |

- **`WX-03`** Port the reference's weather display and calculation logic: data from Open-Meteo, refresh interval (30 minutes), weather-code to glyph and description mapping, day and night variants, unit conversion.
- **`WX-04`** The location is stored in the shared `[location]` section and is also what Night Light uses for sunrise and sunset (§6.10).
- **`WX-05`** No location: `WGT-03` applies. Fetch failure: keep the last value; the tooltip shows when it was last updated.
- Tooltip: place name, condition, and whatever else the reference shows (for example high and low).

#### Workspaces `[NEW]` settings, `[REF]` behaviour

| ID | Setting | Values | Default |
|---|---|---|---|
| `WS-01` | Type | Fixed, Dynamic | Fixed |
| `WS-02` | Number of workspaces | Stepper, 1–20; shown only when Type is Fixed | 6 |
| `WS-03` | Show labels | Switch (1, 2, 3 …) | On |
| `WS-04` | Scroll wraparound | Switch | Off |
| `WS-05` | Style | Pills, Minimal, Circle, Rectangular | Minimal |
| `WS-06` | Focused colour | Colour dropdown | `primary` |
| `WS-07` | Occupied colour | Colour dropdown | `secondary` |
| `WS-08` | Empty colour | Colour dropdown | Reference default (`secondary` in the v5.5 docs) |
| `WS-09` | Urgent colour | Colour dropdown | `error` |

- **`WS-10` Fixed** always shows workspaces 1…N, whether or not they have windows. **Dynamic** shows the workspaces the compositor currently reports for that output.
- **`WS-11` Click** on an indicator switches to that workspace, including an empty one in Fixed mode.
- **`WS-12` Scroll** over the widget moves to the previous or next workspace. In Fixed mode it steps through all N, empty ones included. Without wraparound it stops at the first and last; with it, it wraps.
- **`WS-13` Styles.**
  - *Pills* (GNOME style): small dots, with the focused workspace drawn as a wider pill; the width change is animated.
  - *Minimal*: labels only, no background; the label's colour carries the state. Show labels is forced on and its switch is disabled while this style is selected.
  - *Circle*: equal circles.
  - *Rectangular*: equal rounded rectangles.
  - In Pills, Circle and Rectangular the state colour is the fill, labels (when on) sit inside in a contrasting colour, and indicators grow to fit their label.
- **`WS-14` State** is resolved in this order: focused, urgent, occupied, empty.
- **`WS-15` Colour dropdowns** offer only colours that make sense for an indicator, each with a swatch, in two groups:
  - *Palette* (the reference's colour roles; the heading does not name the reference, `REF-22`): Primary, Secondary, Tertiary, Error, On surface, On surface variant, Surface container, Outline variant.
  - *GNOME*: Blue, Teal, Green, Yellow, Orange, Red, Pink, Purple, Slate (Appendix C).
  - Text-on-accent roles (`on_primary` …), `surface`, `shadow`, `scrim` and `hover` are not offered.
- **`WS-16` Urgent.** `[REF]` A workspace with an urgent window is drawn in the urgent colour (`WS-09`) until the urgency clears, as in the reference. There is no flash, blink or pulse: the reference has none.
- **`WS-17` Hover** on an indicator uses the reference's hover colours (its `change_color_on_hover` behaviour), always on.
- **`WS-18`** Labels are workspace numbers. A named workspace with no number shows the first character of its name (reference default).
- Tooltip: per indicator, the workspace's number or full name.

#### CPU, RAM, GPU and Disk `[NEW]` settings, `[REF]` data for CPU usage and memory

Four separate widgets, each a glyph with an optional value. Each has two values it can show, and a click switches between them. The GPU and Disk widgets, the second value of each widget, the click and the glyphs were asked for by the owner on 2026-12-04.

| ID | Setting | Values | Default |
|---|---|---|---|
| `CPU-01` | Show value | Switch | On `[ASSUMED]` |
| `CPU-02` | Value | Usage · Temperature | Usage |
| `RAM-01` | Show value | Switch | On `[ASSUMED]` |
| `RAM-02` | Value | Percentage · Amount | Percentage |
| `GPU-01` | Show value | Switch | On |
| `GPU-02` | Value | Usage · Temperature | Usage |
| `GPU-03` | Graphics card | Discrete · Integrated | Discrete |
| `DISK-01` | Show value | Switch | On |
| `DISK-02` | Value | Percentage · Amount | Percentage |

"Show value" was "Show percentage" while a percentage was all the widgets showed; its key is still `show_percentage`.

- **`SYS-01`** CPU usage, the memory figures and the polling interval come from the reference's system monitor service.
- **`SYS-02`** With the value off, the widget is the glyph alone and the tooltip carries the values.
- **`SYS-03` Click.** A left click on the widget shows its other value (`DS-44`): CPU and GPU switch between usage in percent ("23 %") and temperature in degrees Celsius ("48 °C"), RAM between the percentage of memory in use ("40 %") and the amount in use ("6.2 GiB"), Disk between the percentage of the root partition in use ("33 %") and the amount in use ("74.1 GiB"). The click changes the Value setting, so the choice lasts, is the same on every bar, and can be made in Settings too. A click does nothing while the value is off, and where this machine has no other value to show (`SYS-06`, `GPU-05`).
- **`SYS-04` Tooltips** carry both values: "CPU 23 %, 48 °C"; "RAM 6.2 of 15.5 GiB (40 %)"; "GPU 12 %, 49 °C"; "Disk 74.1 of 233 GiB (33 %)". A value this machine does not have is left out.
- **`SYS-05` CPU temperature** comes from the kernel's sensors (hwmon, then the thermal zones), without root: the reading that stands for the processor as a whole (Intel's package, AMD's Tctl or Tdie, the CPU zone of an ARM board), not one core, a disk or the mainboard. It is shown in whole degrees Celsius; there is no Fahrenheit.
- **`SYS-06`** On a machine without such a sensor the CPU widget shows its usage whatever Value says, a click does nothing, and the Value row in Settings is disabled with a reason and shows Usage (`SET-15`).
- **`SYS-07` Glyphs.** CPU is a chip (`cpu`), RAM a memory module (`memory`), GPU a graphics card (`gpu`), Disk the storage drum (`database`), on the bar and in the widget editor. This replaces the reference's pair, a speedometer for the CPU and the chip for memory (`DS-32`).

The GPU widget:

- **`GPU-03` Which card.** On a machine with both an integrated and a discrete graphics card, "Graphics card" chooses whose figures the widget shows; the discrete card is the default. A machine with one kind shows that one, whatever the setting says.
- **`GPU-04`** On a machine that does not have both kinds, the Graphics card row is disabled with a reason and shows the kind in use (`SET-15`).
- **`GPU-05`** A card that reports only one of the two figures shows that one, whatever Value says; a click does nothing, and the Value row is disabled with a reason.
- **`GPU-06` Tooltip.** "GPU 12 %, 49 °C". On a machine with both kinds it names the card: "Discrete GPU 12 %, 49 °C". For a card that is powered down (`GPU-12`): "Discrete GPU asleep".
- **`GPU-10` Cards.** A graphics card is a PCI display controller that the kernel lists under `/sys/class/drm`. NVIDIA's cards are discrete. Intel's graphics at PCI address `00:02.0` are integrated; any other Intel card is discrete. A card of another make is discrete beside a known integrated card and integrated beside a known discrete one; among cards of which nothing more is known, the one the firmware started the screen on is the integrated one; a single such card counts as discrete. Where several cards are of the wanted kind, the first by PCI address is shown. `[ASSUMED]`
- **`GPU-11` Figures.** They are read without root and without starting another program:
  - Intel (`i915`, `xe`): usage is the time the card's engines were kept busy, added up from what the kernel counts for each program that has the card open (`/proc/<pid>/fdinfo`), as a share of the time that passed; the card is as busy as its busiest kind of engine. Only the user's own programs can be read. Where the kernel keeps no such count (before Linux 5.19, or for old hardware) the card has no usage figure. The temperature is the card's own sensor, or for integrated graphics without one the CPU's (`SYS-05`), whose chip they are part of.
  - AMD (`amdgpu`): the driver's busy percentage and the card's own sensor.
  - NVIDIA's own driver: both figures from its management library (`libnvidia-ml.so.1`), which Shelly loads at run time when it is installed. It is not needed to build or to run Shelly.
  - Any other driver: the card's own sensor where it has one, and no usage.
- **`GPU-12` A sleeping card stays asleep.** The widget never wakes a card that is powered down to read it: such a card shows 0 % and, for the temperature, "–". A discrete card that may power down when unused is read at every poll only while it shows load; while it shows none it is read once in 30 seconds, so that reading it does not keep it awake. `[ASSUMED]`
- **`GPU-13`** On a machine without a graphics card that reports anything (a virtual machine, a driver that keeps no figures, NVIDIA's driver without its library) the widget renders nothing, and the widget editor says why (`WGT-03`).

The Disk widget:

- **`DISK-10` The root partition.** The widget shows how full the filesystem mounted at `/` is, and no other: there is no setting for another mount point. The figures are the kernel's (`statvfs`), counted as `df` counts them: the amount in use is the size less what is free, and the percentage is that amount as a share of itself and what the user can still fill, so that 100 % is a disk the user cannot write to any more. Sizes are in GiB with one decimal below 100 and none from there, in TiB from 1024 GiB on and in MiB below 1 GiB. The root partition is asked every 10 seconds, as the reference asks its disks. Where it gives no answer the widget renders nothing (`WGT-03`).

#### Network `[NEW]` settings, `[REF]` data and panel

A glyph for the connection state (Wi-Fi with signal level, Ethernet, disconnected). Clicking it opens the Wi-Fi panel.

| ID | Setting | Values | Default |
|---|---|---|---|
| `NET-01` | Show label | Switch. The label is the Wi-Fi network name, or "Ethernet". | Off `[ASSUMED]` |

- **`NET-02`** The label is never shown on a vertical bar; the switch is disabled there with a reason.
- **`NET-03` `[REF]`** Clicking opens the reference's Wi-Fi panel near the widget: Wi-Fi on/off, the available networks with signal level and a mark for secured ones, the connected network, connect and disconnect, password entry for a secured network, forget, and rescan. What exactly the panel shows and does is fixed by `docs/parity/network.md`, written from the reference before any code (`REF-10`); anything in the reference's panel that is not Wi-Fi (for example VPN) is dropped unless that file says otherwise.
- **`NET-04`** The panel goes through the network service (`ARCH-10`), which talks to NetworkManager. Without NetworkManager, or without a Wi-Fi device, the widget is still the indicator; the click does nothing and the tooltip says why (`NFR-04`).
- **`NET-05`** A Wi-Fi password typed in the panel is handed to NetworkManager and nowhere else: never logged, never written to Shelly's config or state.
- Tooltip: connection name, signal strength, local address.

#### Battery `[NEW]`

A battery glyph reflecting level and charging state, with an optional percentage.

| ID | Setting | Values | Default |
|---|---|---|---|
| `BAT-01` | Show percentage | Switch | On `[ASSUMED]` |

- **`BAT-02`** Scrolling over the widget changes screen brightness, showing the brightness OSD (§6.8).
- **`BAT-03`** Clicking opens a popup near the widget with these rows, in this order:
  1. **Battery**: percentage, progress bar, and state ("Charging, 42 min until full", "3 h 10 min remaining", "Fully charged").
  2. **Brightness**: slider.
  3. **Power profile**: segmented control with the profiles reported by power-profiles-daemon. Hidden when the daemon is not running.
  4. **Refresh rate**: segmented control with the distinct refresh rates available at the current resolution of the output the popup is on (for example 60 Hz and 144 Hz). Hidden when fewer than two are available. The change applies immediately through the compositor backend and is not written to the compositor's config.
  5. **Battery health**: full-charge capacity as a percentage of design capacity (UPower `Capacity`), with the two energy figures as secondary text when available.
- **`BAT-04`** Glyph set, low and critical thresholds, and the brightness service (including its minimum brightness) come from the reference.
- **`BAT-05`** On a machine with no battery the widget stays. Its glyph is a mains-power plug, the percentage is not shown, and the tooltip reads "Mains power". The popup leaves out rows 1 and 5 (Battery, Battery health) and keeps Brightness, Power profile and Refresh rate under their own rules; scrolling still changes brightness. `WGT-03` applies only when none of those three rows would be shown either.
- Tooltip: percentage, state and time remaining.

#### Audio `[NEW]`

A speaker glyph reflecting volume and mute, with an optional percentage; a headset glyph while the output is headphones (`AUD-05`).

| ID | Setting | Values | Default |
|---|---|---|---|
| `AUD-01` | Show percentage | Switch | Off `[ASSUMED]` |

- **`AUD-02`** Scrolling over the widget changes the output volume (capped at 100 %), showing the volume OSD.
- **`AUD-03`** Clicking opens a popup near the widget with two rows, **Output** and **Input**. Each shows the default device's name, its level as a bar with the percentage, and a mute button. The bar is draggable to set the level. `[ASSUMED]`
- **`AUD-04`** The audio service is ported from the reference.
- **`AUD-05`** While the default output is headphones or a headset, wired (the sound card's active port is headphones or a headset), USB or Bluetooth (the device calls itself headphones, a headset or hands-free), the glyph is a headset in place of the speaker: `headset`, or `headset-off` when muted or at 0 %. The volume OSD and the popup's Output mute button show the same glyph. Plugging headphones in or out changes only the glyph; it shows no OSD of its own. Asked for by the owner on 2026-12-04.
- Tooltip: output device and level, or "Muted".

#### Clock / calendar `[REF]`

| ID | Setting | Values | Default |
|---|---|---|---|
| `CLK-01` | Reference clock settings: `format`, `vertical_format`, `tooltip_format`, `timezone` | As in the reference | As in the reference (`format` = `{:%H:%M}`) |
| `CLK-02` | Font boldness `[NEW]` | Inherit from bar, Regular, Medium, Semibold, Bold | Inherit from bar |
| `CLK-05` | Calendar `[NEW]`: the calendar the popup opens in | AD (Gregorian), BS (Bikram Sambat) | AD |

- **`CLK-03`** `CLK-02` overrides Bar ▸ Font boldness for this widget only.
- **`CLK-04`** Clicking opens the calendar popup near the widget: the reference's month view (today highlighted, month navigation, and whatever else that view shows), without the date line above the month header. Calendar accounts, synchronisation, events and reminders are not included. `[ASSUMED]`
- **`CLK-06`** The popup has a switch between AD and BS below the month. It opens on `CLK-05`'s calendar; the switch lasts until the popup closes and does not change the setting. Switching keeps the selected day in view when it is on show, else the month on show's first day. Where today has no BS date (`CLK-07`) the switch is not shown and the popup opens in AD. Asked for by the owner on 2026-12-05. `[NEW]`
- **`CLK-07`** In BS the popup shows Bikram Sambat months (Baisakh to Chaitra, in Latin letters, with Latin digits), each day with its AD day in small figures under it, and the AD months it covers under its title ("November – December 2026"); in AD the BS months it covers stand there ("Mangsir – Poush 2083"). Month navigation, today, selection, week numbers and the keyboard work as in AD. BS dates come from a table of month lengths, from 2000 to 2090 BS (14 April 1943 to 13 April 2034), checked against more than one source; a BS month whose days are not all known cannot be shown, and month navigation stops there. Asked for by the owner on 2026-12-05. `[NEW]`
- Tooltip: per `tooltip_format`; a full date by default.

#### Notifications `[REF]`

- **`NTW-01`** The reference's `notifications` widget: glyph with unread indicator and Do Not Disturb state, with the widget settings the reference has.
- **`NTW-02`** Clicking opens the notification history as a panel near the widget. Shelly has no control center, so port the reference's history view into this panel: Do Not Disturb switch, clear all, entries grouped by application when that option is on, per-entry actions and dismiss, empty state.
- Tooltip: unread count, or "Do Not Disturb".

#### Clipboard `[REF]`

- **`CLW-01`** The reference's `clipboard` widget and clipboard panel: history list, search, preview, pin, delete, clear with confirmation, image entries, keyboard navigation.
- **`CLW-02`** The panel opens where the reference opens it by default (centred).
- **`CLW-03`** The reference's clipboard options (`[shell] clipboard_*`) are kept per `REF-11` and appear on this widget's sub-page, since Shelly has no separate clipboard page.
- **`CLW-04`** Entries a password manager marks as sensitive are never stored, as in the reference. History files are private to the user (mode 0600). Encryption at rest is not ported. `[ASSUMED]`
- Tooltip: "Clipboard history".

#### Bluetooth `[REF]`

- **`BTW-01`** The reference's `bluetooth` widget and Bluetooth panel: adapter on/off, known and connected devices with battery level where reported, connect and disconnect, scan and pair, forget.
- **`BTW-02`** The panel opens near the widget.
- Tooltip: state and connected device count.

#### Session `[NEW]`

A power glyph that opens the session panel.

| ID | Setting | Values | Default |
|---|---|---|---|
| `SES-01` | Actions | Reorderable list of Lock, Log out, Suspend, Reboot, Shut down. Each row has a drag handle and an eye toggle, like the widget editor. | That order, all shown `[ASSUMED]` |
| `SES-02` | Display | Grid, List | Grid `[ASSUMED]` |
| `SES-03` | Grid rows | Single row, Multiple rows; shown only when Display is Grid | Single row |
| `SES-04` | Open near widget | Switch. Off opens the panel centred. | Off `[ASSUMED]` |

- **`SES-05`** *Grid* shows large square buttons (glyph above label): all in one row, or wrapped onto several rows. *List* shows one action per row (glyph, then label).
- **`SES-06`** Activating an action runs it immediately. Action implementations (logind calls, compositor-native log out, lock before suspend) are ported from the reference.
- **`SES-07`** Keyboard: arrow keys move, Enter activates, Escape closes.
- Tooltip: "Session".

### 6.4 Wallpaper `[REF]`

- **`WALL-01`** Port the reference's wallpaper feature: `[wallpaper]`, `[wallpaper.automation]` and `[backdrop]`, with their defaults.
- **`WALL-02`** Settings kept (names as in the v5.5 docs; confirm against the checkout):

| Group | Settings |
|---|---|
| General | Enabled · folder (empty means the XDG Pictures folder) · fill mode (center, crop, fit, stretch, repeat, span) · fill colour · per-monitor folders |
| Transitions | Effect pool (fade, wipe, disc, stripes, zoom, honeycomb, vortex, pixel, diamond, golden, melt, crt) · duration (1500 ms) · edge smoothness (0.3) · transition on startup · same effect on all monitors |
| Slideshow | Enabled · interval (1800 s) · order (random, alphabetical) · include sub-folders · pause while a window is fullscreen |
| Backdrop | Enabled · blur intensity · tint intensity (a blurred copy of the wallpaper for compositor overviews such as niri's) |

- **`WALL-03`** Dropped because they belong to the theme engine or to the reference's own picker: light and dark folders, wallpaper-derived colours, favourites and their theme presets, solid-colour wallpapers, the picker's monitor selector. Colour options accept a hex value.
- **`WALL-04`** The Wallpaper page holds the settings above plus a button that opens the wallpaper picker (the same popup as the Wallpaper widget).
- **`WALL-05` Rendering.** One background-layer surface per output containing a `GtkGLArea`. Transitions use the reference's shaders (`ARCH-23`). Images decode off the main thread; the current wallpaper stays on screen until the next one is ready. Oversized images are downscaled as in the reference.
- **`WALL-06`** PNG, JPEG and WebP MUST work. Other formats the reference supports SHOULD work when a decoder is installed.
- **`WALL-07`** With no wallpaper chosen, the background is the fill colour (`REF-22` rules out the reference's bundled image).
- **`WALL-08`** The chosen wallpaper persists across restarts and appears at startup without a transition unless "transition on startup" is on.

### 6.5 Launcher

| ID | Setting | Values | Default |
|---|---|---|---|
| `LCH-01` | Display | List, Grid | List |
| `LCH-09` | Recent first | Toggle | Off |

These are the only launcher settings. Everything below is behaviour.

- **`LCH-02`** The launcher is a centred floating panel with a search field that has focus on open. It opens from the Launcher widget or `shelly msg launcher toggle`.
- **`LCH-03`** It lists installed applications from desktop entries (honouring `NoDisplay`, `Hidden`, `OnlyShowIn`). *List* shows icon, name and description per row. *Grid* shows icons with names underneath (the reference's `app_grid`).
- **`LCH-04` `[REF]`** Matching, ranking and the order shown for an empty query come from the reference's application provider, including its usage-based boost. The one setting is `LCH-09` (owner, 2026-11-20): off, the list for an empty query is alphabetical and ignores launch counts; on, it is the reference's order (launched applications first, by launch count). Typed queries are not affected.
- **`LCH-05` Calculations.** When the query is a mathematical expression, the result appears as the first row. Enter copies it to the clipboard and closes the launcher. Use the same engine as the reference's calculator provider so units and functions behave the same. No network access: currency rates are not downloaded.
- **`LCH-06`** Keyboard: arrow keys move the selection, Enter launches, Escape closes. Clicking a result launches it.
- **`LCH-07` `[REF]`** Applications start detached from the shell and receive focus. Terminal applications are wrapped in a terminal the way the reference does it.
- **`LCH-08`** Not included: categories, tabs, pinned apps, emoji, window, session and wallpaper providers, command prefixes, application actions, auto-paste.

### 6.6 Lock screen

`[NEW]` two-step flow; `[REF]` everything else.

```
            lock                any key / click / scroll            password accepted
Unlocked ─────────► 1. Cover ─────────────────────────────► 2. Sign-in ─────────────────► Unlocked
                        ▲                                        │
                        └──── Escape (empty field) / 30 s idle ──┘
```

- **`LOCK-01` Step 1, Cover.** The lock background (wallpaper with the configured blur and tint), a large clock and the date. No user information.
- **`LOCK-02` Step 2, Sign-in.** The user's photo (circular), their full name (login name if there is none), a focused password field, a feedback line (wrong password, checking, Caps Lock, fingerprint prompt), and the session action buttons the reference shows on its lock screen. Modelled on GNOME and Windows 11.
- **`LOCK-03`** Any key press, click, scroll or touch moves from step 1 to step 2 with a short animation (the cover slides up and fades). A printable key that caused the move is entered into the password field.
- **`LOCK-04`** Step 2 returns to step 1 on Escape when the field is empty (Escape first clears a non-empty field) and after 30 seconds without input. `[ASSUMED]`
- **`LOCK-05`** Photo: AccountsService `IconFile`, then `~/.face`, then a user glyph. Name: AccountsService `RealName`, then the GECOS field, then the login name.
- **`LOCK-06`** Authentication uses PAM (service name `shelly`) in the helper process `shelly-pam-helper` (`ARCH-04`), as in the reference, so PAM modules are never loaded into the shell. The shell starts the helper for an attempt, passes the password over a pipe (never on the command line or in the environment), and reads the result without blocking the main loop. A helper that does not answer is killed and the attempt counts as failed; a helper that crashes or is missing never unlocks the session. A wrong password shakes and clears the field and shows the PAM message.
- **`LOCK-07` `[REF]`** All other behaviour and settings come from the reference's `[lockscreen]`: `enabled`, `lock_before_suspend`, `dnd`, `grace_period_seconds`, `fingerprint`, `allow_empty_password`, `blurred_desktop`, `transition` (effect pool), `transition_duration`, `edge_smoothness`, `blur_intensity`, `tint_intensity`, `tint_color`, `wallpaper`, `monitors`; plus logind lock and unlock signals, per-output surfaces, and the rule that skips transitions when screens are off.
- **`LOCK-08`** Dropped: greeter sync, and lock-screen keyboard shortcuts for session actions.
- **`LOCK-09`** Locking is triggered by `shelly msg lock`, the session panel, suspend (when enabled), logind's lock signal, and the idle screen-off (`PWR-17`).

Security requirements (all MUST):

- **`LOCK-20`** Lock through `ext-session-lock-v1` (gtk4-layer-shell's session-lock API). If the compositor lacks it, locking is unavailable and lock actions are disabled. Never imitate a lock with a fullscreen window.
- **`LOCK-21`** The session unlocks only after PAM succeeds, or within the reference's grace period when that option is enabled.
- **`LOCK-22`** If Shelly dies while locked, the session stays locked (the protocol guarantees this). Shelly keeps a marker in `$XDG_RUNTIME_DIR` while locked and, if it starts with the marker present, locks again before showing anything else.
- **`LOCK-23`** The password is never logged and its buffer is cleared after each attempt.
- **`LOCK-24`** No notification content, toast, OSD or panel is visible while locked.
- **`LOCK-25`** `ARCH-24` applies: no popovers or tooltips on lock surfaces.

### 6.7 Notifications `[REF]`

- **`NOT-01`** Port the reference's notification feature: the `org.freedesktop.Notifications` daemon, toasts, history, Do Not Disturb, and the `[notification]` settings with their defaults.
- **`NOT-02`** Settings kept (v5.5 names; confirm against the checkout):

| Group | Settings |
|---|---|
| General | `enable_daemon`, `show_app_name`, `show_actions`, `show_progress_bar` |
| Toasts | `position`, `layer`, `scale`, `width`, `background_opacity`, `border`, `border_color`, `border_width`, `follow_focused_output`, `offset_x`, `offset_y`, `monitors`, `newest_on_edge`, `collapse_on_dismiss`, `max_visible` |
| History | `keep_dismissed_in_history`, `group_by_app`, `history_retention_hours` |
| Filtering | Per-sender rules (`[notification.filter.*]`) |

- **`NOT-03`** The history is shown in the panel opened from the Notifications widget (`NTW-02`).
- **`NOT-04`** Toasts use Shelly's Toast component and tokens. Critical notifications keep the reference's distinct treatment.
- **`NOT-05`** History persists in the state directory in files private to the user. Encryption at rest is not ported. `[ASSUMED]`
- **`NOT-06`** Dropped: icon colourisation (theme engine) and calendar reminders.
- **`NOT-07`** Filtering rules are the lowest priority part of this feature and may land last.

### 6.8 OSD `[REF]`

- **`OSD-01`** Port the reference's OSD and its `[osd]` settings with their defaults: `position`, `position_vertical`, `orientation`, `hide_delay_ms`, `scale`, `background_opacity`, `border`, `border_color`, `border_width`, `follow_focused_output`, `offset_x`, `offset_y`, `monitors`.
- **`OSD-02`** Kinds kept, each with its own on/off switch as in `[osd.kinds]`: volume (output and input), brightness, Bluetooth, power profile, night light, Do Not Disturb, lock keys.
- **`OSD-03`** Kinds dropped because Shelly has no matching feature: Wi-Fi, caffeine, keyboard layout, media, media volume, privacy, keyboard backlight, custom. `[ASSUMED]`
- **`OSD-04`** An OSD appears whenever the underlying value changes, whoever changed it: a widget scroll, a hardware key bound in the compositor, or another program.

### 6.9 Power `[NEW]`

Idle handling in the spirit of hypridle, with separate timeouts on battery and on mains power. Each power source also has a refresh rate for the built-in display and a power profile (`PWR-05` to `PWR-08`, `PWR-30` to `PWR-38`).

| ID | Group | Setting | Values | Default |
|---|---|---|---|---|
| `PWR-01` | On battery | Turn screen off after | Never, 1, 2, 3, 5, 10, 15, 20, 30, 45 min, 1 h, 2 h | 5 min `[ASSUMED]` |
| `PWR-02` | On battery | Suspend after | Same list | 15 min `[ASSUMED]` |
| `PWR-03` | Plugged in | Turn screen off after | Same list | 10 min `[ASSUMED]` |
| `PWR-04` | Plugged in | Suspend after | Same list | Never `[ASSUMED]` |
| `PWR-05` | On battery | Refresh rate | Don't change, or one of the built-in display's refresh rates (`PWR-32`) | Don't change `[ASSUMED]` |
| `PWR-06` | On battery | Power profile | Don't change, Power Saver, Balanced, Performance | Don't change `[ASSUMED]` |
| `PWR-07` | Plugged in | Refresh rate | Same as `PWR-05` | Don't change `[ASSUMED]` |
| `PWR-08` | Plugged in | Power profile | Same as `PWR-06` | Don't change `[ASSUMED]` |

- **`PWR-10` `[REF]`** Idle detection uses `ext-idle-notify-v1` and respects idle inhibitors, both Wayland inhibitors and `org.freedesktop.ScreenSaver` D-Bus inhibits (video players, games). Port the reference's idle service for this.
- **`PWR-11`** "Turn screen off" powers off all outputs through the compositor backend. They come back on at the next user activity.
- **`PWR-12`** "Suspend" goes through logind. The session locks first when Lock Screen ▸ lock before suspend is on.
- **`PWR-13`** The power source comes from UPower. When it changes, the other pair of timeouts takes effect at once, measured against the time already spent idle.
- **`PWR-14`** A machine without a battery always uses the Plugged in values; the On battery group is disabled with a reason.
- **`PWR-15`** "Never" disables that action for that power source. The two actions are independent.
- **`PWR-16`** The same timeouts apply while the session is locked.
- **`PWR-17` Lock after screen-off.** When an idle timeout turns the screens off (`PWR-11`), the session locks 2 seconds later. There is no separate lock timeout and no setting for the delay: "Turn screen off after" is also the time to lock. Activity inside the 2 seconds turns the screens back on and cancels the lock. Nothing is locked when the lock screen is disabled (`[lockscreen] enabled`) or unavailable (`LOCK-20`), or when "Turn screen off after" is Never. The 2-second delay is a token-like constant in one place, cheap to change. `[ASSUMED]` for the cancel rule.

Refresh rate and power profile by power source (asked for by the owner on 2026-11-29):

- **`PWR-30`** When the power source changes (`PWR-13`), the refresh rate and the power profile of the new source are applied at once: unplugging the charger applies the On battery pair, plugging it in the Plugged in pair. "Don't change" leaves that value as it is.
- **`PWR-31`** The refresh rate is that of the built-in display only: the output whose connector is `eDP`, `LVDS` or `DSI`. External monitors are never touched. The change goes through the compositor backend at the display's current resolution, like the Battery popup's row (`BAT-03` row 4), and is not written to the compositor's config. The rate is stored in whole hertz; `0` is "Don't change". `[ASSUMED]` for the connector rule.
- **`PWR-32`** In Settings the Refresh rate dropdown lists "Don't change" and the distinct refresh rates the built-in display offers at its current resolution, in whole hertz (for example 60 Hz and 144 Hz). The Power profile dropdown lists "Don't change" and the profiles power-profiles-daemon offers. `SET-15` applies: the Refresh rate rows are disabled with a reason on a machine without a built-in display, when that display offers a single rate, and on a compositor without wlr-output-management; the Power profile rows when power-profiles-daemon is not running.
- **`PWR-33`** At startup the values of the power source the machine is on are applied, whatever source the previous session ended on.
- **`PWR-34`** A value that cannot be applied yet waits: a rate for the built-in display to be on, a profile for power-profiles-daemon. A built-in display that comes on (a lid opened) and a daemon that starts or restarts take the values of the current source. `[ASSUMED]`
- **`PWR-35`** The values are applied at those moments, and when the setting of the current source is changed (`CFG-06`); they are not enforced in between. A rate or profile chosen by hand (the Battery popup, another program) stays until the next change of power source. `[ASSUMED]`
- **`PWR-36`** Nothing is applied before UPower has reported the power source. A machine without UPower or without a battery counts as plugged in (`PWR-14`).
- **`PWR-37`** A rate the built-in display does not offer, or a profile the daemon does not offer, is not applied; it is logged, and Settings marks the stored value "(not offered)".
- **`PWR-38`** While an idle timeout has the screens off (`PWR-11`), a refresh rate that is due waits until the screens are back on; the power profile does not wait. `[ASSUMED]`

Game controllers:

- **`PWR-20`** Controller and joystick input counts as user activity. A screen MUST NOT turn off, and the machine MUST NOT suspend, while a controller is in use. This is needed because compositors do not see controller input, so their idle notifications ignore it.
- **`PWR-21`** A gamepad service watches joystick-class input devices (udev `ID_INPUT_JOYSTICK`), including hot-plugged ones, and records the time of the last real input.
- **`PWR-22`** Noise must not count: ignore motion-sensor device nodes (udev `ID_INPUT_ACCELEROMETER`) and analogue-axis changes inside a dead zone, so stick drift or a controller lying on a desk does not keep the screen on forever.
- **`PWR-23`** Idle logic combines both sources:

```
on compositor "idled" for timeout T:
    since = now - gamepad.last_activity
    if since < T:  wait (T - since), then run this check again   # controller in use: not idle yet
    else:          run the action
on compositor "resumed":            cancel pending checks; undo screen-off
on controller input while screens are off because of Shelly:    turn them back on
```

- **`PWR-24`** If controller devices cannot be read (permissions), log it once and continue without this feature.

### 6.10 Night Light `[REF]`

| ID | Setting | Values | Default (reference) |
|---|---|---|---|
| `NL-01` | Enabled | Switch | Off |
| `NL-02` | Force | Switch: hold the night temperature and ignore the schedule | Off |
| `NL-03` | Day temperature | Kelvin | 6500 |
| `NL-04` | Night temperature | Kelvin; at least 100 K below day | 4000 |
| `NL-05` | Schedule | Sunrise and sunset at my location, or Custom times | Sunrise and sunset |
| `NL-06` | Night starts / Day starts | `HH:MM` each; shown only for Custom times | — |

- **`NL-10`** Port the reference's night-light service: colour temperature through `wlr-gamma-control`, a one-hour fade centred on each boundary and anchored to the wall clock, instant application on enable, disable and force, and release of gamma control when disabled.
- **`NL-11`** Sunrise and sunset are computed locally from the coordinates of the Weather widget's location (`WX-04`). With no location and no custom times there is no schedule; the page says so and points to the Weather location setting. Force still works.
- **`NL-12`** If the compositor lacks gamma control, the page is disabled with a reason.
- **`NL-13`** Dropped: locating by IP address (`REF-20`) and the reference's scheduled brightness (a brightness feature, not night light).

### 6.11 Sounds `[NEW]`

Asked for by the owner on 2026-11-30: a short sound for each of five events, each chosen in Settings. The page is one group, "Events", of five rows.

| ID | Setting | Played when | Default |
|---|---|---|---|
| `SND-01` | Startup | Shelly starts for the first time in a login session (`SND-13`) | No sound |
| `SND-02` | Shutdown | The machine is about to power off or restart (`SND-14`) | No sound |
| `SND-03` | USB device connected | A USB device is plugged in (`SND-15`) | `usb_insert.wav` |
| `SND-04` | USB device removed | A USB device is pulled out (`SND-15`) | `usb_remove.wav` |
| `SND-05` | Notification | A notification's toast appears (`SND-16`) | `notification.wav` |

- **`SND-10`** Each setting is a sound file. Its row has a field showing the file, a button that plays it, and a button that chooses a WAV file from a file dialog; the field can also be edited by hand. An empty field is no sound. The three defaults are the owner's files in `assets/`, installed in the data directory's `sounds` folder; a value that is a bare file name (`notification.wav`) names a file there, anything else is a path, where a leading `~` is the home directory. Config table `[sounds]`: `startup`, `shutdown`, `usb_insert`, `usb_remove`, `notification`.
- **`SND-11`** Sounds are played through PipeWire as a stream with the role of a notification on the default output; the system volume and mute apply. There is no volume setting, no sound theme and no master switch: an event is silenced by emptying its field. `[ASSUMED]` Files are WAV: PCM of 8, 16, 24 or 32 bits or float of 32 or 64 bits, 1 to 8 channels, at most 16 MiB. A file that cannot be played is logged, and Settings does not store it: the field shows why.
- **`SND-12`** Files are read off the main loop (`NFR-01`). A sound asked for again while it is still playing is not started a second time.
- **`SND-13`** Startup: once for each login session, not again when the shell is restarted in the same session. PipeWire may come up after the shell at login; the sound is tried for up to 10 seconds. `[ASSUMED]`
- **`SND-14`** Shutdown: on logind's `PrepareForShutdown`, whoever asked for the power-off or restart. A "delay" inhibitor, held only while a shutdown sound is set, lets it play; it is released when the sound ends, at the latest after 4 seconds (logind waits 5 by default). Logging out plays nothing. `[ASSUMED]`
- **`SND-15`** USB: devices of the kernel's `usb` subsystem, from udev. Not heard: root hubs; devices the kernel calls fixed (a built-in webcam, a Bluetooth adapter being switched on or off); devices already plugged in when Shelly starts; anything from the moment the machine prepares to sleep until 5 seconds after it is back, and once it is shutting down. Devices arriving together (a hub, a dock) are one sound: a plug within a second of the last one is silent; the same for removals. A removal is heard only for a device whose arrival would have been. `[ASSUMED]`
- **`SND-16`** Notification: when the toast of a new notification appears. Not for an update of a notification that is already shown, not in Do Not Disturb (unless the notification bypasses it), not for one a filter hides, not while the session is locked (`LOCK-24`), and not when the sender set the `suppress-sound` hint. `[ASSUMED]`
- **`SND-17`** Without PipeWire nothing plays and nothing fails (`NFR-04`); the rows are disabled with the reason (`SET-15`).

---

## 7. Non-functional requirements

- **`NFR-01` Responsiveness.** The main loop never blocks on I/O. D-Bus calls, HTTP, file scans, image decoding and PAM are asynchronous or on worker threads.
- **`NFR-02` Idle cost.** When nothing changes, Shelly does not wake up beyond the clock tick and the system monitor's interval. No polling faster than once per second. Hidden widgets do not poll.
- **`NFR-03` Startup.** The bar SHOULD be on screen within about half a second of launch on typical hardware; slower services fill in afterwards.
- **`NFR-04` Robustness.** A missing or crashing peer (UPower, BlueZ, NetworkManager, PipeWire, power-profiles-daemon, AccountsService, the compositor's IPC socket) never crashes the shell. The dependent UI disables or hides itself and recovers when the peer returns.
- **`NFR-05` Privacy.** The only network requests are to Open-Meteo (geocoding and weather), and only once a location has been set. No telemetry, no update checks. Clipboard and notification history stay on disk in user-only files.
- **`NFR-06` Accessibility.** Settings and all panels are fully keyboard-operable; icon-only controls carry accessible names; text meets 4.5:1 contrast.
- **`NFR-07` Diagnostics.** `--verbose` enables debug logging with one log domain per service. Repeating errors are logged once, not on every poll.
- **`NFR-08` Code quality.** Warnings are errors in CI. One formatting style, enforced. RAII throughout; tests run clean under AddressSanitizer and UndefinedBehaviorSanitizer. Follow the reference's `CONTRIBUTING.md` conventions where they fit.

---

## 8. Build and packaging

- **`BLD-01`** Standard Meson workflow: `meson setup build`, `meson compile -C build`, `meson test -C build`, `meson install -C build`.
- **`BLD-02`** The executables run from the build directory without installing (data directory overridable through an environment variable) so development does not need root.
- **`BLD-03`** A debug option enables sanitizers.
- **`BLD-04`** Installed files: `shelly`, `shelly-settings`, `shelly-pam-helper` (in libexec, `ARCH-04`), the data directory (CSS, font, shaders, bundled SVGs), the Settings desktop entry, and the PAM service file.
- **`BLD-05`** The README documents dependencies per distribution, how to start Shelly from Hyprland, niri and Mango, example key bindings for the IPC commands, and the layer namespaces (`ARCH-25`).

| Dependencies | |
|---|---|
| Build and link | gtkmm-4.0 (GTK ≥ 4.16), gtk4-layer-shell ≥ 1.1, wayland-client, wayland-protocols, wayland-scanner, toml++, PipeWire, PAM, libudev, libevdev, libsoup 3 or libcurl, libqalculate, fontconfig |
| Runtime services | logind (systemd or elogind), UPower, NetworkManager, BlueZ |
| Optional at runtime | power-profiles-daemon, AccountsService, a fingerprint PAM module, NVIDIA's management library `libnvidia-ml.so.1` (the GPU widget on NVIDIA's driver, `GPU-11`) |

Adjust the list to what the ported reference code actually needs, and record each addition in `docs/DECISIONS.md`.

---

## 9. Testing and definition of done

- **`TEST-01` Unit tests** (no display needed) cover at least: config schema, validation and atomic writes; the workspace model (fixed and dynamic, scrolling with and without wraparound); the idle state machine with a fake clock, including power-source changes and controller deferral; night-light schedule maths; weather response parsing and unit conversion; calculator integration; launcher ranking; notification filter rules.
- **`TEST-02` Manual matrix** in `docs/TESTING.md`: Hyprland, niri and Mango × horizontal and vertical bar × one and two monitors × 1× and fractional scale. Updated at every milestone.
- **`TEST-03`** The README explains how to run Shelly inside a nested compositor session for development.
- **`TEST-04` Lock screen checks**: wrong password, empty password, Caps Lock, monitor hot-plug while locked, suspend and resume while locked, killing the shell while locked.

A requirement is **done** when all of these hold:

1. It behaves as specified on Hyprland, niri and Mango, or degrades as §7 requires.
2. Its settings are in the schema, editable in Settings, applied live, and found by search.
3. It uses only shared tokens and components and passes the `DS-53` checklist.
4. Bar widgets have their tooltip and follow the gesture table.
5. For `[REF]` items, the parity file is complete and every kept option is accounted for.
6. Tests exist where §9 asks for them, and the build is warning-free.
7. Nothing outside this document was added.

---

## 10. Milestones

| # | Scope | Exit criteria |
|---|---|---|
| M0 Foundations | Study the reference and write `docs/parity/REFERENCE.md`. Meson skeleton with both executables. Config schema, store and live reload. IPC. Tokens, glyph font, component library, gallery. `docs/design/DESIGN.md`. | Clean build; `shelly --check-config` works; the gallery shows every component; the design document is agreed. |
| M1 Bar core | Bar surfaces and all Bar settings except auto-hide. Lanes, widget host, hover, tooltips. Compositor backends. Workspaces, Active window, Clock (without calendar). | A usable bar on Hyprland, niri and Mango, horizontal and vertical. |
| M2 Settings app | Window, sidebar, search, Appearance page, Bar page with widget editor and widget sub-pages. | Every setting that exists so far is editable live and searchable. |
| M3 Status widgets | CPU, RAM, Network and Wi-Fi panel, Audio and popup, Battery and popup, Bluetooth and panel, Weather. | Each behaves per §6.3 and degrades cleanly when its service is missing. |
| M4 Panels | Launcher with calculator and its widget, Session, Clipboard, Calendar popup. | All keyboard-complete; IPC toggles work. |
| M5 Notifications and OSD | Daemon, toasts, history panel, Do Not Disturb, widget, Notifications page. OSD and its page. | `notify-send` cases pass: urgency levels, actions, replacement, timeouts, images. |
| M6 Wallpaper | Renderer, transitions, slideshow, picker popup and widget, Wallpaper page, backdrop. | Smooth transitions on every output; safe under monitor hot-plug. |
| M7 Lock screen | Two-step UI, PAM, transitions, lock before suspend, Lock Screen page. | `TEST-04` passes; `LOCK-20`–`LOCK-25` verified. |
| M8 Power and Night Light | Idle service, battery and mains timeouts, controller activity, Power page. Night light and its page. | Idle tests pass with a fake clock and on real hardware with a controller connected. |
| M9 Finish | Auto-hide On and Smart. Visual review of every surface. Accessibility and performance passes. README and packaging. | The definition of done holds for every ID in this document. |

---

## 11. Assumptions and open questions

The brief left these open. Each row states what this document assumed; everything is built that way unless the owner says otherwise. Items marked ★ change scope noticeably and are worth confirming first.

| # | Topic | Assumption taken | Alternative |
|---|---|---|---|
| 1 | Toolkit | GTK ≥ 4.16 with gtkmm, no libadwaita; TOML config; Meson. | Lower GTK floor; plain C API. |
| 2 | ★ System font (`APP-03`) | Set through GSettings `font-name` only (GTK apps). | Also write GTK `settings.ini` and Qt (qt5ct/qt6ct) configuration. |
| 3 | Bar geometry (`BAR-10`) | Full-length, flush, square corners; no margins or radius settings. | Floating or rounded bar. |
| 4 | Bar colour scope (`BAR-04`) | Colours only the bar. Panels, toasts and Settings always use the fixed palette, whose default surface equals the default bar colour. | Derive all surfaces from the bar colour. |
| 5 | Auto-hide (`BAR-14`, `BAR-15`) | Hidden bars reserve no space; Smart also reveals from the screen edge, as the reference does. | Keep the gap reserved; Smart without edge reveal. |
| 6 | Defaults not given in the brief | Bar font size 13 px; "premium black" `#0B0B0E`; percentages on for CPU, RAM and Battery, off for Audio; network label off; default layout in Appendix B. | Any other values. |
| 7 | Launcher widget (`LW-02`, `LW-03`) | Icon choices are curated Tabler glyphs, bundled SVGs, or a user-chosen SVG file; a text field supplies the label. | Different icon sources. |
| 8 | Active window click (`AW-06`) | Left click toggles maximize, falling back to fullscreen where maximize does not exist. | Always true fullscreen. |
| 9 | Workspace colours (`WS-15`) | "Only relevant colours" means eight Noctalia roles plus nine GNOME accent colours. | A different list, or free colour picking. |
| 10 | ★ Network (`NET-03`) | **Decided by the owner (2026-11-16):** a Wi-Fi panel like Noctalia's. | Indicator and tooltip only (the original assumption). |
| 11 | Weather | No forecast popup; the tooltip carries the detail. | A forecast popup (the reference fetches a 6-day forecast). |
| 12 | Audio popup (`AUD-03`) | The level bars are draggable and each row has a mute button. | Read-only levels. |
| 13 | ★ Battery on desktops (`BAT-05`) | **Decided by the owner (2026-11-16):** the widget stays, without the battery rows. | Hide the widget when there is no battery (the original assumption). |
| 14 | ★ Calendar (`CLK-04`) | Month view only. | Port calendar accounts, events and reminders. |
| 15 | Popup placement defaults | Wallpaper and Session open centred unless "Open near widget" is on. Battery, Audio, Calendar, Notifications and Bluetooth open near their widget. Launcher and Clipboard open centred. | Other defaults. |
| 16 | Session actions (`SES-01`) | Lock, Log out, Suspend, Reboot, Shut down; no confirmation or countdown. | Add hibernate or a confirmation step. |
| 17 | ★ Storage (`CLW-04`, `NOT-05`) | Clipboard and notification history are stored unencrypted in user-only files. The reference encrypts them with a Secret Service key. | Port the encrypted storage (adds a keyring dependency). |
| 18 | OSD kinds (`OSD-02`) | Only kinds with a matching Shelly feature, plus lock keys. | Add or remove kinds. |
| 19 | ★ Power (`PWR-01`–`04`, `PWR-17`) | The four timeouts and their defaults as listed. **Decided by the owner (2026-11-16):** the session locks 2 seconds after an idle timeout turns the screens off; there is no separate lock timeout. Locking also happens before suspend. Controllers also block suspend. | A separate lock timeout; different defaults. |
| 19a | Power source values (`PWR-05`–`08`, `PWR-30`–`38`) | **Asked for by the owner (2026-11-29):** a refresh rate and a power profile for each power source, applied when the charger is plugged in or unplugged and at startup. Assumed: all four default to "Don't change"; only the built-in display's rate is switched; a value chosen by hand stays until the next change of source. | Enforce the values continuously; switch external monitors too; other defaults. |
| 19b | Sounds (`SND-01`–`SND-17`) | **Asked for by the owner (2026-11-30):** sounds for startup, shutdown, USB insert, USB remove and notifications, the owner's three WAV files as defaults and any WAV file by choice. Assumed: WAV only; no volume, theme or master switch; startup once per login session; shutdown also on restart; built-in USB devices and devices that come back after sleep are silent; a notification's sound goes with its toast. | A sound theme, more formats, a volume slider; sounds while locked. |
| 20 | Lock screen (`LOCK-04`) | Sign-in returns to the cover after 30 s without input. | Different timeout, or never. |
| 21 | Night light | No bar widget or shortcut; it is controlled from Settings. | — |
| 22 | ★ Not in the brief, therefore excluded | System tray, media controls, polkit agent, keyboard-layout indicator. Tray-only applications will have no icon in Shelly. | Add a tray widget. |

---

## Appendix A: Configuration file

`$XDG_CONFIG_HOME/shelly/config.toml`. Keys of `[NEW]` features are fixed here. Sections marked "reference keys" take their keys and defaults from the reference (§2.3).

```toml
[appearance]
font_family = ""            # "" = leave the system font as it is
system_font_size = 0        # pt; 0 = leave as it is

[bar]
thickness = 34              # "Height" in Settings; width on vertical bars
position = "top"            # top | bottom | left | right
background_opacity = 1.0    # 0.0 - 1.0
color = "#0B0B0E"
font_size = 13              # px
font_weight = 500           # 400 | 500 | 600 | 700
autohide = "off"            # off | on | smart
start  = ["launcher", "workspaces", "active_window"]
center = ["clock"]
end    = ["weather", "cpu", "ram", "gpu", "disk", "wallpaper", "clipboard",
          "network", "bluetooth", "audio", "battery", "notifications", "session"]

[widget.launcher]
visible = true
display = "icon"            # icon | text | both
icon = ""                   # Tabler glyph name, "bundled:<name>" or "file:/path/to/icon.svg"; "" = default
text = "Apps"
bold = false

[widget.wallpaper]
visible = true
open_near_widget = false

[widget.active_window]
visible = true
display = "both"            # icon | text | both
empty_text = ""
bold = false

[widget.weather]
visible = false
unit = "celsius"            # celsius | fahrenheit

[widget.workspaces]
visible = true
type = "fixed"              # fixed | dynamic
count = 6
show_labels = true
scroll_wrap = false
style = "minimal"           # pills | minimal | circle | rectangular
focused_color  = "primary"  # role name, or "gnome:<name>"
occupied_color = "secondary"
empty_color    = "secondary"
urgent_color   = "error"

[widget.cpu]
visible = false
show_percentage = true      # "Show value" in Settings
value = "usage"             # usage | temperature

[widget.ram]
visible = false
show_percentage = true
value = "percentage"        # percentage | used

[widget.gpu]
visible = false
show_percentage = true
value = "usage"             # usage | temperature
device = "discrete"         # discrete | integrated

[widget.disk]
visible = false
show_percentage = true
value = "percentage"        # percentage | used

[widget.network]
visible = true
show_label = false

[widget.battery]
visible = true
show_percentage = true

[widget.audio]
visible = true
show_percentage = false

[widget.clock]
visible = true
font_weight = 0             # 0 = inherit from bar
# + reference keys: format, vertical_format, tooltip_format, timezone

[widget.notifications]      # visible + reference keys
[widget.clipboard]          # visible + reference keys ([shell] clipboard_*)
[widget.bluetooth]          # visible + reference keys

[widget.session]
visible = true
actions = ["lock", "logout", "suspend", "reboot", "shutdown"]   # order
hidden_actions = []
display = "grid"            # grid | list
grid_rows = "single"        # single | multiple
open_near_widget = false

[launcher]
display = "list"            # list | grid

[location]                  # written by the Weather widget's location picker and the Night Light page
name = ""
# latitude = 0.0
# longitude = 0.0
custom_schedule = false
sunset = "20:30"
sunrise = "07:30"

[power.battery]
screen_off_after = 300      # seconds; 0 = never
suspend_after = 900
refresh_rate = 0            # Hz of the built-in display; 0 = don't change
power_profile = "unchanged" # unchanged | power-saver | balanced | performance

[power.plugged_in]
screen_off_after = 600
suspend_after = 0
refresh_rate = 0
power_profile = "unchanged"

[sounds]                    # a file name alone is one of Shelly's own sounds; "" = no sound
startup = ""
shutdown = ""
usb_insert = "usb_insert.wav"
usb_remove = "usb_remove.wav"
notification = "notification.wav"

[wallpaper]                 # reference keys, incl. [wallpaper.automation]
[backdrop]                  # reference keys
[lockscreen]                # reference keys
[notification]              # reference keys
[osd]                       # reference keys, incl. [osd.kinds]
[nightlight]                # reference keys: enabled, force, temperature_day, temperature_night
```

## Appendix B: Default bar layout

`[ASSUMED]` The brief does not give one.

| Lane | Widgets, in order |
|---|---|
| Start | Launcher · Workspaces · Active window |
| Center | Clock |
| End | Weather (hidden) · CPU (hidden) · RAM (hidden) · GPU (hidden) · Disk (hidden) · Wallpaper · Clipboard · Network · Bluetooth · Audio · Battery · Notifications · Session |

Weather starts hidden because it needs a location; CPU, RAM, GPU and Disk start hidden to keep the default bar calm. A configuration file written before the GPU and Disk widgets existed gets each right after the widget before it in this order (GPU after RAM, Disk after GPU), in whichever lane that one is, hidden.

## Appendix C: GNOME accent colours

Used by the workspace colour dropdowns (`WS-15`). Config values are `gnome:<name>`.

| Name | Hex |
|---|---|
| Blue | `#3584e4` |
| Teal | `#2190a4` |
| Green | `#3a944a` |
| Yellow | `#c88800` |
| Orange | `#ed5b00` |
| Red | `#e62d42` |
| Pink | `#d56199` |
| Purple | `#9141ac` |
| Slate | `#6f8396` |

## Appendix D: Links

- Noctalia documentation (v5+): https://docs.noctalia.dev/noctalia/
- Noctalia source: https://github.com/noctalia-dev/noctalia
- gtk4-layer-shell (layer shell, session lock, linking notes): https://github.com/wmww/gtk4-layer-shell
- Tabler Icons: https://tabler.io/icons
- Open-Meteo: https://open-meteo.com/
