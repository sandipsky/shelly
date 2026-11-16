# Shelly — Implementation Plan

This plan turns §10 of `docs/requirements.md` into ordered tasks. The requirements define scope and exit criteria; `docs/ARCHITECTURE.md` describes the structure the tasks build towards. Milestones are done in order, and each one's exit criteria must hold before the next starts (`SCOPE-04`).

Task lists are a starting point. They will change once the Noctalia reference has been read, because for `[REF]` features the reference decides the settings and behaviour (`REF-03`).

## Before M0: prerequisites

Nothing can be built or verified until these are in place.

| # | Item | Why |
|---|---|---|
| P1 | A Linux development environment with Wayland, and Hyprland, niri and MangoWM available (nested sessions are enough to start). | Shelly is Linux and Wayland only. The current machine is Windows. |
| P2 | `git init`, a `.gitignore`, and a first commit of `docs/` and `CLAUDE.md`. | The repo is not under version control. |
| P3 | A Noctalia v5 checkout in a sibling folder (`../noctalia`), at a recorded tag or commit. The requirements were checked against v5.5.0. | `REF-01`. Every `[REF]` feature depends on it. |
| P4 | Owner's answers to the ★ questions in §11 of the requirements: system font scope (2), network panel (10), battery widget on desktops (13), calendar scope (14), history encryption (17), power timeouts and lock timer (19), tray and media exclusion (22). | They change scope noticeably. Unanswered ones are built as assumed and logged in `docs/OPEN_QUESTIONS.md`. |
| P5 | A domain for the application IDs, replacing the `io.shelly.*` placeholders (§3.4). | Cheaper to settle before IDs spread through the code. |

## How every feature is built

The same loop applies to each feature in every milestone.

1. Read the requirement IDs for the feature.
2. For `[REF]` features, write `docs/parity/<feature>.md` first: reference files read, every setting with key, type, default and range, behaviours and edge cases, what is dropped and why (`REF-10`).
3. Add the feature's settings to the config schema (`CFG-02`).
4. Build or port the service, with unit tests where §9 asks for them.
5. Build the UI from shared components and tokens only (`DS-10`, `DS-20`).
6. From M2 onwards, add the Settings rows in the same change. Features built in M1 get theirs in M2.
7. Check against the definition of done (§9) and the `DS-53` checklist; update `docs/TESTING.md`.
8. Record decisions in `docs/DECISIONS.md` and open points in `docs/OPEN_QUESTIONS.md` (`SCOPE-03`). Cite requirement IDs in commits.

## M0 — Foundations

**Goal:** a building skeleton, the config system, IPC, and the design system, with the reference understood.

| # | Task | IDs |
|---|---|---|
| 0.1 | Read the reference in the order §2.1 gives: `ARCHITECTURE.md`, `CONTRIBUTING.md`, `example.toml`, `docs/user/`, `BUILDING.md`. Write `docs/parity/REFERENCE.md` with the resolved path, exact version, and a map from each Shelly feature (§2.5) to reference files. | `REF-01`, `REF-03` |
| 0.2 | Check the reference `LICENSE`; create `THIRD_PARTY_NOTICES.md`. | `REF-21` |
| 0.3 | Meson skeleton: both executables, the static core library, the gallery, a test target, sanitizer option, warnings as errors, a formatter config. Verify gtk4-layer-shell links before `libwayland-client`. | `BLD-01`–`03`, `ARCH-03`, `ARCH-20`, `NFR-08` |
| 0.4 | Choose the test framework and HTTP library; record both. | §3.1 |
| 0.5 | Config schema table, covering the Appendix A keys for `[NEW]` features. | `CFG-02` |
| 0.6 | Config store: load, validate, clamp, last-good fallback, locked atomic single-key writes, file watch with debounce, per-key change signals. | `CFG-01`, `CFG-03`–`06` |
| 0.7 | `shelly --check-config` with line numbers; `--version`; `--verbose` logging with per-service domains. | `CFG-07`, `NFR-07` |
| 0.8 | Generate `docs/CONFIG.md` from the schema. | `CFG-02` |
| 0.9 | Single-instance `Gtk::Application`; `shelly msg …` parsing and forwarding for the full command set, with handlers stubbed. | `ARCH-01`, `IPC-01` |
| 0.10 | Run uninstalled from the build directory through a data-directory environment variable. | `BLD-02` |
| 0.11 | Design study, then `docs/design/DESIGN.md`: final tokens, component specs, a layout sketch per surface. | `DS-50`, `DS-51` |
| 0.12 | `tokens.css` and its mirror in `core/`; copy accent role values from the reference palette. | `DS-10`, `DS-11` |
| 0.13 | Bundle the owner-supplied `assets/tabler.ttf`, register it privately, generate the glyph table at build time from the names inside the font, `Icon` component. Outline glyphs only; the font also contains `-filled` ones. Record the font's Tabler version and licence in `THIRD_PARTY_NOTICES.md`. | `DS-30`–`32`, `REF-21` |
| 0.14 | Component library in `ui/components/`, every state styled, visible focus rings, independent of the user's GTK theme. | `DS-20`–`22`, `ARCH-26` |
| 0.15 | `shelly-gallery` showing every component in every state. | `DS-52` |
| 0.16 | Decide how panels detect a click outside on layer-shell (see ARCHITECTURE §7.3). | `DS-42` |

**Tests:** config schema, validation and atomic writes (`TEST-01`).

**Exit criteria:** clean build; `shelly --check-config` works; the gallery shows every component; the design document is agreed by the owner.

## M1 — Bar core

**Goal:** a usable bar on all three compositors, horizontal and vertical.

| # | Task | IDs |
|---|---|---|
| 1.1 | Parity files: bar, compositor backends, workspaces, active window, clock. | `REF-10` |
| 1.2 | `CompositorBackend` interface with capability queries; startup selection. | `ARCH-11`, `ARCH-12` |
| 1.3 | Port the Hyprland, niri and Mango backends; generic backend on `ext-workspace-v1` and foreign-toplevel. Bind extra globals on GDK's display. Reconnect handling. | `ARCH-12`, `ARCH-13`, `ARCH-21` |
| 1.4 | Bar window per output on the `top` layer with namespace `shelly-bar`; hotplug. | `BAR-10`, `MON-01`, `ARCH-25` |
| 1.5 | Bar settings applied live: height, position, opacity, colour with automatic foreground contrast, font size, font weight. Auto-hide Off only. | `BAR-01`–`06`, `BAR-13`, `BAR-17` |
| 1.6 | Lanes with true centring and overflow rules; vertical layout. | `BAR-11`, `BAR-12` |
| 1.7 | Widget host: visibility, lane order from config, hover tint, tooltips, gesture dispatch, scroll normalisation. | `WGT-01`–`05`, `DS-40`, `DS-41`, `DS-43`, `DS-44` |
| 1.8 | `RotatedBin` container. | `ARCH-22` |
| 1.9 | Workspaces widget: fixed and dynamic, four styles, colour roles and GNOME accents, click, scroll with wraparound, urgent colour (no flash), hover. | `WS-01`–`18`, `MON-02` |
| 1.10 | Active window widget: icon, title, truncation, rotation, maximize and close. | `AW-01`–`07` |
| 1.11 | Clock widget without the calendar popup. | `CLK-01`–`03` |
| 1.12 | Start `docs/TESTING.md` with the manual matrix. | `TEST-02` |

**Tests:** workspace model, fixed and dynamic, scrolling with and without wraparound.

**Exit criteria:** a usable bar on Hyprland, niri and Mango, horizontal and vertical. Settings are edited in `config.toml` by hand until M2.

## M2 — Settings app

**Goal:** everything built so far is editable live and searchable.

| # | Task | IDs |
|---|---|---|
| 2.1 | Window: custom title bar, default and minimum size, remembered size, single instance, desktop entry using the owner-supplied `assets/settings.svg` as the application icon (confirm its source and licence for `THIRD_PARTY_NOTICES.md`). `shelly msg settings` opens or focuses it. | `SET-01`, `SET-06`, `IPC-01` |
| 2.2 | Sidebar with the nine fixed entries; page stack; pages built from the schema as groups of rows. Pages for later milestones show only what exists. | `SET-02`–`05` |
| 2.3 | Row behaviour: immediate apply, debounce, dependent rows disabled or hidden, reset to default, unavailable options disabled with a reason. | `SET-10`–`12`, `SET-15` |
| 2.4 | Keyboard operation throughout. | `SET-13`, `NFR-06` |
| 2.5 | "Shell not running" banner. | `SET-14` |
| 2.6 | Search: index from the schema, results replace navigation, jump to row and highlight, Escape, empty state, `Ctrl+F`. | `SET-20`–`25` |
| 2.7 | Appearance page: font family dropdown, system font size, GSettings handling and fallback. | `APP-01`–`06`, `DS-12` |
| 2.8 | Bar page. | `BAR-01`–`08` |
| 2.9 | Widget editor: three lists, drag within and between lists, keyboard moves, eye, gear, tooltips, live update. | `SET-30`–`36` |
| 2.10 | Widget sub-pages with back button and breadcrumb for Workspaces, Active window and Clock. | `SET-34`, `WGT-05` |

**Exit criteria:** every setting that exists so far is editable live and searchable.

## M3 — Status widgets

**Goal:** the indicator widgets and their popups.

| # | Task | IDs |
|---|---|---|
| 3.1 | Parity files: system monitor, network, audio, battery, brightness, power profile, bluetooth, weather and location. | `REF-10` |
| 3.2 | Panel manager: one open at a time, close rules, near-widget and centred placement, focus policy, bar stays revealed. | `DS-42`, `MON-03` |
| 3.3 | System monitor service; CPU and RAM widgets. | `CPU-01`, `RAM-01`, `SYS-01`, `SYS-02` |
| 3.4 | Network service and widget; `docs/parity/network.md`, then the Wi-Fi panel. | `NET-01`–`05` |
| 3.5 | Audio service; widget with scroll; Output and Input popup. | `AUD-01`–`04` |
| 3.6 | Battery, brightness and power-profile services; widget with brightness scroll; popup with battery, brightness, power profile, refresh rate and health rows. Refresh rate needs the backend's output modes. | `BAT-01`–`05`, `ARCH-11` |
| 3.7 | Bluetooth service, widget and panel. | `BTW-01`, `BTW-02` |
| 3.8 | Weather service on Open-Meteo, location search through Open-Meteo geocoding, shared `[location]`, widget. No Noctalia endpoints. | `WX-01`–`05`, `REF-20` |
| 3.9 | Settings sub-pages for each widget; "not available" hints in the widget editor. | `WGT-03`, `WGT-05` |

**Tests:** weather response parsing and unit conversion.

**Exit criteria:** each widget behaves per §6.3 and degrades cleanly when its service is missing.

## M4 — Panels

**Goal:** the keyboard-driven panels and their IPC toggles.

| # | Task | IDs |
|---|---|---|
| 4.1 | Parity files: launcher (application provider, `app_grid`, calculator), session, clipboard, calendar. | `REF-10` |
| 4.2 | Application index, matching, ranking, usage boost. | `LCH-03`, `LCH-04` |
| 4.3 | Launcher panel: list and grid, keyboard, detached launch, terminal wrapping. Launcher page. | `LCH-01`–`02`, `LCH-06`–`08` |
| 4.4 | Calculator through the reference's engine, offline. | `LCH-05` |
| 4.5 | Launcher widget: display modes, glyph set, bundled and custom SVGs. | `LW-01`–`04`, `DS-33` |
| 4.6 | Session service and panel: grid and list, reorderable actions, placement, keyboard. Session widget and sub-page. | `SES-01`–`07` |
| 4.7 | Clipboard history service on a data-control protocol; panel with search, preview, pin, delete, clear, images; sensitive entries skipped; files mode 0600. Widget and sub-page. | `CLW-01`–`04`, `ARCH-27` |
| 4.8 | Calendar popup for the clock. | `CLK-04` |
| 4.9 | Wire the `launcher`, `clipboard` and `session` IPC toggles; panels open on the focused output. | `IPC-01`, `IPC-02` |

**Tests:** launcher ranking; calculator integration.

**Exit criteria:** all panels keyboard-complete; IPC toggles work. The session panel's Lock action stays disabled until M7.

## M5 — Notifications and OSD

| # | Task | IDs |
|---|---|---|
| 5.1 | Parity files: notifications, OSD. | `REF-10` |
| 5.2 | Notification daemon on `org.freedesktop.Notifications`. | `NOT-01` |
| 5.3 | Toasts with the Toast component; all kept toast settings; critical treatment. | `NOT-02`, `NOT-04`, `MON-04` |
| 5.4 | History with persistence in user-only files, retention, grouping. | `NOT-02`, `NOT-05` |
| 5.5 | Notifications widget and history panel with Do Not Disturb, clear all, per-entry actions, empty state. | `NTW-01`, `NTW-02`, `NOT-03` |
| 5.6 | Notifications page. | `NOT-02` |
| 5.7 | OSD surface, settings and the kept kinds, triggered by any change to the underlying value. OSD page. | `OSD-01`–`04` |
| 5.8 | Per-sender filter rules, last. | `NOT-07` |
| 5.9 | Route config problems to a toast, once per problem. | `CFG-03` |

**Tests:** notification filter rules.

**Exit criteria:** `notify-send` cases pass: urgency levels, actions, replacement, timeouts, images.

## M6 — Wallpaper

| # | Task | IDs |
|---|---|---|
| 6.1 | Parity file: wallpaper, automation, backdrop, shaders. | `REF-10` |
| 6.2 | Background-layer surface per output with a `GtkGLArea`; off-thread decode; downscaling; fill modes and fill colour. | `WALL-05`–`07`, `ARCH-23` |
| 6.3 | Port the transition shaders; effect pool, duration, edge smoothness, startup and multi-monitor options. | `WALL-02` |
| 6.4 | Slideshow: interval, order, sub-folders, pause on fullscreen; per-monitor folders; persistence across restarts. | `WALL-02`, `WALL-08` |
| 6.5 | Backdrop surface with blur and tint. | `WALL-02` |
| 6.6 | Picker popup with lazy cached thumbnails and the three shared controls; Wallpaper widget; `wallpaper toggle` IPC. | `WPW-01`–`04` |
| 6.7 | Wallpaper page with the picker button. | `WALL-04` |

**Exit criteria:** smooth transitions on every output; safe under monitor hot-plug.

## M7 — Lock screen

Security-critical. Review `LOCK-20`–`25` before starting and again before closing the milestone.

| # | Task | IDs |
|---|---|---|
| 7.1 | Parity file: lock screen. | `REF-10` |
| 7.2 | Session lock through gtk4-layer-shell's session-lock API, one surface per output; lock actions disabled where the protocol is missing. | `LOCK-20`, `ARCH-24` |
| 7.3 | PAM service file and authentication in the `shelly-pam-helper` process; buffer cleared; nothing logged. | `ARCH-04`, `LOCK-06`, `LOCK-21`, `LOCK-23` |
| 7.4 | Runtime marker and relock on startup, before any other surface appears. | `LOCK-22` |
| 7.5 | Cover and Sign-in steps, transition between them, return rules, photo and name lookup, feedback line, session buttons. No popovers or tooltips. | `LOCK-01`–`05`, `LOCK-25` |
| 7.6 | Reference `[lockscreen]` settings: background blur and tint, transitions, grace period, fingerprint, DND, monitors, lock before suspend, logind signals. | `LOCK-07`, `LOCK-08` |
| 7.7 | Suppress toasts, OSD and panels while locked. | `LOCK-24` |
| 7.8 | Triggers: `shelly msg lock`, session panel, suspend, logind. Lock Screen page. | `LOCK-09` |

**Exit criteria:** `TEST-04` passes (wrong password, empty password, Caps Lock, hot-plug while locked, suspend and resume while locked, killing the shell while locked); `LOCK-20`–`25` verified.

## M8 — Power and Night Light

| # | Task | IDs |
|---|---|---|
| 8.1 | Parity files: idle, night light. | `REF-10` |
| 8.2 | Idle state machine as pure logic with a fake clock. | `PWR-13`, `PWR-15`, `PWR-23` |
| 8.3 | Idle service on `ext-idle-notify-v1` with Wayland and ScreenSaver inhibitors; screen off through the backend; suspend through logind with lock first. | `PWR-10`–`12`, `PWR-16` |
| 8.4 | Gamepad service: udev joystick devices with hot-plug, accelerometer and dead-zone filtering, permission fallback. | `PWR-20`–`22`, `PWR-24` |
| 8.5 | Power page with both groups; On battery disabled on machines without a battery. | `PWR-01`–`04`, `PWR-14` |
| 8.6 | Night-light service: gamma control, fades, force, release on disable; local sunrise and sunset from the weather location; custom times. | `NL-10`, `NL-11`, `NL-13` |
| 8.7 | Night Light page, including the no-location and no-gamma-control states. | `NL-01`–`06`, `NL-12` |

**Tests:** idle state machine including power-source changes and controller deferral; night-light schedule maths.

**Exit criteria:** idle tests pass with a fake clock and on real hardware with a controller connected.

## M9 — Finish

| # | Task | IDs |
|---|---|---|
| 9.1 | Auto-hide On and Smart, including overview handling on niri. | `BAR-14`, `BAR-15` |
| 9.2 | Visual review of every surface against the checklist, at 1×, 1.25×, 1.5× and 2×, horizontal and vertical. | `DS-53` |
| 9.3 | Accessibility pass: keyboard operation, accessible names, contrast. | `NFR-06` |
| 9.4 | Performance pass: startup time, idle wakeups, hidden widgets not polling. | `NFR-02`, `NFR-03` |
| 9.5 | Robustness pass: stop and restart each peer service and the compositor socket. | `NFR-04`, `ARCH-13` |
| 9.6 | Install rules; README with dependencies per distribution, compositor start-up, key bindings, layer namespaces, nested-session development. | `BLD-04`, `BLD-05`, `TEST-03` |
| 9.7 | Walk every requirement ID against the definition of done; close or hand over everything in `docs/OPEN_QUESTIONS.md`. | §9 |

**Exit criteria:** the definition of done holds for every ID in the requirements.

## Risks

| Risk | Affects | Mitigation |
|---|---|---|
| The reference is built on its own renderer and event loop, so "port and adapt" may mean more rewriting than expected. | All `[REF]` services | Port one small service early in M1 (clock or system monitor) to measure the effort before committing to estimates. |
| Click-outside-to-close on layer-shell surfaces. | Every panel | Decide in M0 (task 0.16) from the reference's approach. |
| Link order and sharing GDK's Wayland connection. | All surfaces, extra protocols | Verified in M0 (0.3) and M1 (1.3) before anything depends on them. |
| Lock screen correctness. | M7 | Follow the protocol API only, test `TEST-04` on all three compositors, never fall back to a fake lock. |
| Compositor differences in maximize, refresh-rate setting, output power and overview state. | M1, M3, M8, M9 | Capability queries in the backend from the start; UI disables itself. |
| No hardware to test with: battery, Bluetooth, controller, two monitors, fingerprint reader. | M3, M7, M8 | List what was and was not tested on real hardware in `docs/TESTING.md`. |
| Scope creep from reading the reference. | Everything | `SCOPE-01`; anything tempting goes to `docs/OPEN_QUESTIONS.md`, not into the code. |

## Documents this plan produces

| File | Created in | Purpose |
|---|---|---|
| `docs/parity/REFERENCE.md` | M0 | Reference path, version, feature-to-file map |
| `docs/parity/<feature>.md` | Start of each `[REF]` feature | Parity record |
| `docs/design/DESIGN.md` | M0 | Tokens, component specs, surface sketches |
| `docs/DECISIONS.md`, `docs/OPEN_QUESTIONS.md` | M0, ongoing | Decisions and unresolved points |
| `docs/CONFIG.md` | M0, generated | Config reference |
| `docs/TESTING.md` | M1, updated each milestone | Manual test matrix |
| `THIRD_PARTY_NOTICES.md` | M0 | Licences of ported and bundled material |
| `README.md` | M9 (drafted earlier as needed) | Dependencies, setup, key bindings |
