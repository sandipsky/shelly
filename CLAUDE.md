# Shelly

A lean desktop shell for Wayland compositors (Hyprland, niri, MangoWM), inspired by Noctalia v5. C++20, GTK4 through gtkmm-4.0 (no libadwaita), gtk4-layer-shell, Meson, TOML config. Two executables: `shelly` (shell and CLI) and `shelly-settings`, both linking a static `libshelly-core`; from M7 also a small `shelly-pam-helper` for lock-screen authentication (`ARCH-04`).

**`docs/requirements.md` is the specification and defines scope.** Read the relevant section before working on anything. If something is not written there, it is not part of Shelly.

Two companion documents sit beside it; the requirements win where they disagree:

- `docs/ARCHITECTURE.md` — processes, layers, config flow, services, surfaces, threading.
- `docs/IMPLEMENTATION_PLAN.md` — prerequisites and the ordered task list for milestones M0 to M9.

## Status

**M9 (Finish) is built; its exit criterion is walked ID by ID in `docs/STATUS.md` and waits for the owner's tests on a real machine.** Auto-hide On and Smart as a pure state machine (`core/autohide.*`, fake-clock tests) driving the bar window: the surface stays mapped, its content slides out, a 3 px strip reveals it, nothing is reserved, a panel opened from the bar keeps it up, Smart reads the backend's new `active_workspace_has_windows()` and niri's overview. Panels and click shields learn an auto-hide bar's band from the bar manager. Bar tooltips are Shelly's own popovers on the inward side (`set_side_tooltip`, D240); `Row` names its control for screen readers (D241); the user's `gtk.css` is shut out by a theme replay above it (D247); wallpapers wait for the first bar frame (D245); waiting for PipeWire watches its socket instead of polling (D246); a hidden clock does not tick. `README.md` (dependencies, start-up per compositor, key bindings, namespaces, nested development) and `docs/STATUS.md` are new. Checked in a headless sway, a scripted niri socket and fake daemons; focus rings after Tab were never seen there (V12). The M9 decisions are D234 to D247; the owner's question Q63.

**M8 (Power and Night Light) is built; its exit criterion is half met: the idle tests pass with a fake clock, but no real controller was connected.** A pure idle state machine in `core/idle.*` (one ext-idle-notify notification per distinct timeout of both power sources, controller deferral, the 2 s lock after screen-off), `IdleService` (UPower's power source, ScreenSaver and logind inhibits, screens off through the backend: Hyprland `dpms`, niri `PowerOffMonitors`, Mango `sleep_monitor`, elsewhere wlr-output-power-management; suspend through the session service; screens back on after sleep), `ScreenSaverService` (`org.freedesktop.ScreenSaver`), a gamepad service on libudev and libevdev (`core/gamepad.*` decides what counts), night light on wlr-gamma-control with the reference's schedule maths in `core/night_light.*`, its OSD kind, and the Power and Night Light pages. Checked in a headless sway with dbusmock's logind and UPower and virtual uinput pads; a real controller, real gamma (headless outputs take no ramp) and the target compositors are open (V11). The M8 decisions are D219 to D233; the owner's questions Q55 to Q62. Unit tests and the running shell are clean under ASan and UBSan.

**M7 (Lock screen) is built; its exit criterion is mostly verified, in a headless sway on llvmpipe.** A pure model in `core/lock.*` (the transition choice, the two steps, the grace window, the status line, the session buttons, monitor selection, capture conversion), `shelly-pam-helper` (`src/pam_helper/`, PAM service `shelly`, started per attempt by `services/pam_authenticator.*`, killed after 15 s), `LockService` (the lock state toasts, OSD, panels, bars and wallpapers follow), `LoginSession` (logind Lock and Unlock, `LockedHint`, `PrepareForSleep`, the sleep delay inhibitor), fingerprint (fprintd), accounts, the desktop capture (wlr-screencopy), and `ui/lock/` (one window per monitor through gtk4-layer-shell's session-lock API, the reference's lock transitions over a GL cover, the Cover and Sign-in steps), the marker and relock (`LOCK-22`), and the Lock Screen page. gtk4-layer-shell stubs every non-lock surface made while Shelly holds a lock, so nothing else is made until it ends (D200). Caps Lock, unplugging while locked, real PAM with the right password and the target compositors are open (V10). The M7 decisions are D199 to D218; the owner's questions Q49 to Q54. Unit tests and the running shell are clean under ASan and UBSan.

**M6 (Wallpaper) is built; its exit criterion is only partly verified, in a headless sway on llvmpipe.** A pure model in `core/wallpaper.*` (fill modes, span and coverage, halving, transition parameters, the per-output switching rules, the slideshow's picks, the remembered-wallpaper file), the wallpaper service (choices in `$XDG_STATE_HOME/shelly/wallpaper.json`, folder scans, gdk-pixbuf decoding and cached thumbnails on workers, the slideshow timer, the fullscreen pause through `Backend::watch_fullscreen()`), one `GtkGLArea` per output on the background layer with the reference's twelve transition shaders verbatim (`ui/wallpaper/`), the niri-only backdrop with blur and tint, the picker popup and Wallpaper widget, `shelly msg wallpaper toggle`, and the Wallpaper page (new controls: chips, folder fields, duration steppers, a per-monitor folder list, the picker button). Hot-plug *out* could not be verified: headless sway's own `output unplug` hangs in many runs (V9). The M6 decisions are D182 to D198; the owner's questions Q43 to Q48. Unit tests, the running shell and Settings are clean under ASan and UBSan.

**M5 (Notifications and OSD) is built; its exit criterion is verified in a headless sway only.** The notification daemon on `org.freedesktop.Notifications` (a pure manager in `core/notifications.*`: replacement, timeouts, held-back closes, filters, Do Not Disturb, history), toasts on their own layer surfaces placed by a pure stack model (`core/toast_stack.*`), history files in the state directory, the history panel and Notifications widget, the OSD with its trigger trackers (`core/osd.*`) for volume, brightness, Bluetooth, power profile, Do Not Disturb and lock keys, config problems as toasts (`CFG-03`), and the Notifications and OSD pages, including families of user-named tables in the schema for `[notification.filter.<name>]`. The `notify-send` cases were checked with an equivalent D-Bus client (`notify-send` is not installed here), PipeWire and dbusmock; not on Hyprland, niri or Mango (V8). The M5 decisions are D164 to D181; the owner's questions Q38 to Q42. Unit tests and the running shell are clean under ASan and UBSan.

**M4 (Panels) is built; its exit criterion is verified in a headless sway only.** The launcher (List and Grid, the reference's ranking with its usage boost, detached launching with terminal wrapping and the activation token, the libqalculate calculator on a worker), the Launcher widget with its icon picker and bundled SVGs, the session service and panel (logind actions, log out through uwsm, the compositor or logind; Lock disabled until M7), clipboard history on ext/wlr data-control (history files, pins, re-offering after an app closes, image action, auto-paste through a virtual keyboard) with its panel and widget, the calendar popup of the clock, and the `launcher`, `clipboard` and `session` IPC toggles on the focused output. Checked against a fake logind, fake session commands and real sway clipboard traffic; not on Hyprland, niri or Mango (V7). The M4 decisions are D144 to D163; the owner's questions Q31 to Q37. Unit tests and the running shell are clean under ASan and UBSan.

**M3 (Status widgets) is built; its exit criterion is verified against fake daemons only.** The panel manager (one panel at a time, near-widget placement, click shield, Escape), the CPU, RAM, Network (Wi-Fi panel, secret agent), Audio (Output and Input popup), Battery (battery, brightness, power profile, refresh rate, health), Bluetooth (panel, pairing agent) and Weather widgets, their services, the location search in Settings and the widget editor's availability hints. Checked in a headless sway against python-dbusmock's UPower, NetworkManager, BlueZ and power-profiles-daemon, a real PipeWire with null devices and the real Open-Meteo; not on real hardware, real daemons or the three target compositors (V6). The M3 decisions are D122 to D143; the owner's questions Q18 to Q30. Unit tests and the running shell are clean under ASan and UBSan.

**M2 (Settings app) is built.** The window with its sidebar, search, the Appearance page (font family and size, applied to GSettings by the shell), the Bar page with the widget editor, and the sub-pages of Workspaces, Active window and Clock. Every built setting is editable live and searchable; this was checked in a headless sway with the shell running, not on the three target compositors. The tree builds clean and 165 test cases pass, also under ASan and UBSan, and the Settings app ran clean under ASan. The M2 decisions are D86 to D112 in `docs/DECISIONS.md`. The owner answered every open question of M1 and M2 on 2026-11-17 (D113 to D121); what is still unverified is in `docs/OPEN_QUESTIONS.md` (V1 to V5).

Each schema entry names the milestone that built it (`milestone_of()` in `schema.cpp`); `kBuiltMilestone` (`src/core/config/schema.hpp`) is 9, so Settings shows everything.

**M1 (Bar core) is built; its exit criterion is not verified.** "A usable bar on Hyprland, niri and Mango" has **not** been checked: none of the three runs on this machine (V1). The backends were tested against fake compositors and the bar in a headless sway (`docs/TESTING.md`). M2 was started on the owner's request with this still open.

M0 (Foundations) is complete and the owner agreed `docs/design/DESIGN.md` (D38).

Every milestone is built. What is left is verification on Hyprland, niri and Mango and on real hardware (`docs/OPEN_QUESTIONS.md`, V1 to V16; `docs/TESTING.md`, "Verifying on a real machine"), and the owner's answers to Q18 to Q83.

**After M9, on the owner's request (2026-11-29): a refresh rate and a power profile for each power source** (`PWR-05` to `PWR-08`, `PWR-30` to `PWR-38`). Four settings on the Power page, all "Don't change" by default; a pure machine in `core/power_mode.*` and `services/power_mode_service.*` apply the current source's pair when the charger is plugged in or unplugged, at startup, and when the setting changes, never in between. Only the built-in display (`eDP`, `LVDS`, `DSI`) is switched, through `Backend::set_output_mode()`. Settings fills the two dropdowns from the machine itself. Unit-tested; no switch by the charger was tried on any compositor (V13). With it came a fix for the Battery popup selecting the old refresh rate when reopened: Hyprland reports a mode change without the closing `done`, so `OutputManagement` publishes the list without one too (D275). The decisions are D268 to D276; the owner's questions Q64 to Q67.

**After M9, on the owner's request (2026-11-30): sounds** (§6.11, `SND-01` to `SND-17`). A tenth Settings page, Sounds, with one WAV file for each of five events in `[sounds]`: startup (once per login session), shutdown (logind's `PrepareForShutdown`, behind a delay inhibitor held only while a sound is set), USB device connected and removed (udev, through the pure `sound::UsbGate`), notification (with its toast). `core/sound.*` holds the WAV parser and the rules; `services/sound_player.*` plays each sound as a PipeWire stream on the main loop; `services/sound_service.*` and `services/usb_service.*` hear the events. The owner's `assets/*.wav` are the defaults for USB and notifications, installed in `<data>/sounds/`. Checked against a private PipeWire with a null sink, the recording compared with the files; never through real speakers, a real plug, shutdown or login (V14). The decisions are D277 to D283; the owner's questions Q68 to Q72.

**After M9, on the owner's request (2026-12-04): a second value for CPU and RAM, a GPU widget and a Disk widget** (§6.3: `CPU-02`, `RAM-02`, `GPU-01` to `GPU-13`, `DISK-01` to `DISK-10`, `SYS-03` to `SYS-07`). There are seventeen widgets now. A left click switches CPU and GPU between usage and temperature, and RAM and Disk between percentage and amount; the choice is the setting `widget.<id>.value`, and the tooltip carries both. Disk is the root partition and nothing else, counted as `df` counts it and asked every 10 s. "Show percentage" of these widgets reads "Show value" (the key is still `show_percentage`). The GPU widget shows the discrete or the integrated card (`widget.gpu.device`). `core/gpu.*` holds its rules; `services/sysmon_probe.*` finds sensors and cards in sysfs (Settings uses it too, to disable what the machine does not have), `services/drm_clients.*` adds up an Intel card's usage from `/proc/<pid>/fdinfo`, `services/nvml.*` loads NVIDIA's library with `dlopen`; a card that is powered down is never woken. CPU is the glyph `cpu`, RAM `memory`, GPU `gpu`, Disk `database`; `memory` and `gpu` were appended to `assets/tabler.ttf` with `tools/add_glyphs.py`. Unit-tested, read on the owner's laptop outside the shell, and Settings seen offscreen; the widgets were never seen on a bar (V15). The decisions are D284 to D300; the owner's questions Q73 to Q80.

**After M9, on the owner's request (2026-12-05): the calendar popup laid out anew, with Bikram Sambat** (`CLK-05` to `CLK-07`). The month and year sit at the left over a caption naming the other calendar's months, the grid is in a Card, and an AD and BS switch sits under it, lasting until the popup closes; `widget.clock.calendar` (default `ad`) picks the one it opens in. A BS day shows its AD day under it. `core/bikram_sambat.*` converts through a table of month lengths for 2000 to 2090 BS (14 April 1943 to 13 April 2034) read from three open-source tables (D310); outside it there is no BS date and the switch is hidden. Unit-tested over every day of the table; the popup seen only offscreen, on Broadway (V16). The decisions are D309 to D311; the owner's questions Q81 to Q83.

Read `docs/DECISIONS.md` before changing how something already built works, `docs/parity/REFERENCE.md` before reading the reference, and the feature's `docs/parity/<feature>.md` before touching a `[REF]` feature.

## Assets supplied by the owner

- `assets/tabler.ttf` — the Tabler Icons font for all UI glyphs (`DS-30`). It carries glyph names, so the build-time name table (`DS-31`) can be generated from the font itself. It contains both outline and `-filled` glyphs; use outline only (`DS-32`). With the owner's agreement two upstream glyphs, `memory` and `gpu`, were appended on 2026-12-04; a glyph the font lacks is added the same way, with `tools/add_glyphs.py`, which leaves every existing glyph as it is (D284).
- `assets/settings.svg` — the application icon for `shelly-settings` (desktop entry and window icon). It is a full-colour app icon, not a UI glyph.
- `assets/notification.wav`, `assets/usb_insert.wav`, `assets/usb_remove.wav` — the default sounds of three events (`SND-03` to `SND-05`), installed under the same names in the data directory's `sounds` folder. Their origin and licence are not recorded (Q68).

The requirements name `data/fonts/tabler-icons.ttf` (`DS-30`, §3.4). The files stay where the owner put them; the build reads them from `assets/`. Do not rename, move or replace them without asking.

## Commands

```sh
meson setup build                 # configure (once)
meson compile -C build            # build
meson test -C build               # unit tests, CLI checks, link order, CONFIG.md freshness
meson install -C build            # install
./install.sh [--restart]          # install missing dependencies, release build into /usr/local (sudo where needed), then restart the shell (D248, D249)
./package.sh [--source]           # dist/shelly-VERSION-ARCH.tar.gz (prebuilt) or -src.tar.gz, each with its install.sh

meson compile -C build config-doc # regenerate docs/CONFIG.md after changing the schema
clang-format -i $(find src tests -name '*.cpp' -o -name '*.hpp')   # before every commit

# Sanitizers (BLD-03): Meson's own option, in a second build tree.
meson setup build-asan -Db_sanitize=address,undefined -Db_lundef=false && meson test -C build-asan

shelly --check-config             # validate config.toml, with line numbers; exit 1 if it reports anything
shelly --verbose                  # debug logging, one log domain per service
shelly msg <launcher|clipboard|session|wallpaper> toggle
shelly msg lock
shelly msg settings
```

M8 needs libudev's and libevdev's development files (`libudev-dev`, `libevdev-dev`); `evtest` helps look at a controller by hand. M7 needs libpam's development files (`libpam0g-dev`; only `shelly-pam-helper` links it) and, at run time, the PAM service file `data/pam/shelly` in `/etc/pam.d/` (without it PAM uses `other`). The session-lock declarations stand in when the distribution's gtk4-layer-shell lacks `gtk4-session-lock.h` (Ubuntu). M6 needs libepoxy (comes with GTK's development files) and, at run time, a gdk-pixbuf WebP loader (`webp-pixbuf-loader`, or a gdk-pixbuf built with glycin) for WebP wallpapers. M5 needs nothing new to build; `notify-send` (libnotify-bin) helps testing by hand. M3 needs, beyond M2: `libwireplumber-0.5-dev` (PipeWire), `libsoup-3.0-dev` and glib-networking at run time (weather). M4 adds `libqalculate-dev` (the calculator) and xkbcommon (already pulled in by GTK); `wl-clipboard` helps testing the clipboard by hand. For manual tests without hardware, python3-dbusmock fakes UPower, NetworkManager, BlueZ and power-profiles-daemon on a private system bus (`docs/TESTING.md`, M3).

Running from the build tree (`BLD-02`): the executables are `build/src/shelly`, `build/src/shelly-settings` and the dev-only `build/src/shelly-gallery`. They find their CSS, font and icon through `SHELLY_DATA_DIR`, which `meson devenv` sets to `build/data`:

```sh
meson devenv -C build ./src/shelly-gallery        # every component in every state (DS-52)
meson devenv -C build ./src/shelly --verbose
meson devenv -C build ./src/shelly-settings
```

Tests are Catch2 3 (`tests/`, linking `shelly-core` only, no display needed).

Shelly is Linux and Wayland only. It cannot be built or run on Windows natively; use a Linux machine, VM or WSL with a nested compositor (`TEST-03`). On this machine it is built in WSL (Ubuntu). Two things to know there:

- Keep the build tree on the Linux filesystem, not under `/mnt/c`: `meson setup ~/shelly-build /mnt/c/.../shelly`. It is many times faster.
- WSLg's compositor has no layer-shell. To see windows, or to capture them, start a headless sway and take screenshots with grim: `WLR_BACKENDS=headless WLR_RENDERER=pixman sway`, then `swaymsg exec …`. Use `GSK_RENDERER=cairo` for the Shelly program.

## Generated files

- `docs/CONFIG.md` comes from the schema. Never edit it by hand; a test fails when it is stale.
- `glyph_table.hpp` and `tokens_generated.hpp` are made at build time from `assets/tabler.ttf` and `data/css/tokens.css`. They are not in the repository.

## Rules that apply to every change

- **Scope guard (`SCOPE-01`).** Do not add settings, widgets, sidebar entries, panels, IPC commands or dependencies that the requirements do not list, even when Noctalia has them. §1.3 lists the explicit non-goals.
- **Reference first (`SCOPE-02`).** Noctalia v5 lives in a sibling folder (for example `../noctalia`; identify it by `ARCHITECTURE.md`, `example.toml`, `meson.build`). It is read-only: never modify it, depend on it at build time, or vendor it wholesale. The local checkout beats the online docs and this spec for `[REF]` details.
- **Parity before code (`REF-10`).** For each `[REF]` feature, write `docs/parity/<feature>.md` (files read, every setting with key, type, default and range, edge cases, what was dropped and why) and implement against it.
- **Ask instead of guessing (`SCOPE-03`).** Unresolved points go in `docs/OPEN_QUESTIONS.md`; decisions taken go in `docs/DECISIONS.md` with a one-line rationale.
- **Milestone order (`SCOPE-04`).** Work through §10 in order (M0 to M9) and meet each exit criterion before starting the next.
- **Cite requirement IDs** (`BAR-03`, `LOCK-20`, …) in commits, TODOs, tests and questions.
- **Tags.** `[REF]` = copy Noctalia's behaviour, keys and defaults. `[NEW]` = specified in full in the requirements. `[ASSUMED]` = build as written but keep it cheap to change (§11).
- **No calls to `noctalia.dev` or `api.noctalia.dev` (`REF-20`).** The only network traffic is Open-Meteo, and only once a location is set. No Noctalia names, logos or wallpapers in the UI or assets (`REF-22`). Keep MIT notices on ported code and maintain `THIRD_PARTY_NOTICES.md` (`REF-21`).

## Architecture

Dependencies point downwards only (§3.3):

```
ui/          bar, widgets, panels, toasts, OSD, launcher, lock screen, wallpaper
services/    state + signals, no widgets
compositor/  CompositorBackend + hyprland / niri / mango / generic
core/        config, tokens, glyphs, utilities (no GTK widgets, unit-testable)
```

- Widgets never touch D-Bus, sockets or Wayland protocols; they go through a service (`ARCH-10`).
- Every setting is declared once in the schema table in `src/core/config/schema.cpp`. Validation, Settings search, reset-to-default and `docs/CONFIG.md` are generated from it (`CFG-02`). Every setting applies live (`CFG-06`): read values from `config::Store::snapshot()` and subscribe with `Store::connect(key, …)`; change them with `Store::set()`.
- All colours, sizes, radii and durations come from the tokens in `data/css/tokens.css`, mirrored in `core/` as `shelly::tokens`. No hard-coded values (`DS-10`): `components.css` has no literal colour, size or duration. Shared components are built once in `ui/components/` and reused, including in Settings (`DS-20`).
- The compositor is reached only through `compositor::Backend` (`src/compositor/backend.hpp`). Each backend's protocol logic is a pure model (`*_model.cpp`, unit-tested from text) driven by a thin asynchronous driver (`*_backend.cpp`); `compositor/ipc/unix_socket.*` does the socket I/O on the main loop.
- Bar widgets subclass `ui::bar::BarWidget` and are built in `ui/bar/widget_factory.cpp`; `WidgetHost` applies visibility, hover, tooltip and gestures for all of them. A widget opens its popup with `BarWidget::toggle_panel()`; `ui::PanelManager` (`ui/panels/`) owns every panel's lifetime and placement (`DS-42`).
- Services that talk to system daemons use `services/dbus.hpp`: `dbus::Proxy` and `dbus::ObjectManager` cache properties and follow the name owner (`ARCH-13`); calls are asynchronous and dropped once their owner is destroyed. A service that polls or reads files does it only while a widget watches (`NFR-02`) and on a `SerialWorker` (`NFR-01`).
- Settings pages are generated from the schema (`settings/settings_page.cpp`): a setting's `control` picks its row (`settings/setting_row.cpp`); `Control::Custom` settings live in a bespoke editor (the widget editor). A new feature's settings appear once its milestone is built; give them a `group` and, for a widget, the widget's name as `subpage`.
- Custom `Gtk::Widget` containers must unparent their children when GTK disposes them (connect `signal_destroy`), not only in the C++ destructor: GTK finalizes a managed widget before gtkmm runs it (D110).
- Glyphs are named in code as `glyphs::glyph("name")`, which is checked at compile time against the font (`DS-31`). Outline names only; a `-filled` name does not compile (`DS-32`).
- The main loop never blocks on I/O (`NFR-01`). A missing or crashing peer never crashes the shell (`NFR-04`).
- Warnings are errors; tests run clean under ASan and UBSan (`NFR-08`).

GTK4 and Wayland traps are listed in §3.5 (`ARCH-20` to `ARCH-27`). Read them before touching layer-shell linking, extra Wayland protocols, rotated text, shaders, lock surfaces or clipboard history.

## Definition of done

§9 has the full list. In short: works on Hyprland, niri and Mango or degrades cleanly; settings are in the schema, editable live and searchable; only shared tokens and components are used and the `DS-53` checklist passes; `[REF]` parity file is complete; tests exist where §9 asks; nothing outside the requirements was added.
