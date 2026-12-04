# Shelly — Architecture

This document describes how Shelly is put together. `docs/requirements.md` says *what* to build and is authoritative; where the two disagree, the requirements win and this file is wrong.

Statements here are of two kinds:

- **Required** — taken from the requirements, cited by ID.
- **Proposed** — a design choice made here to fill a gap. Marked "(proposed)". Each one must be confirmed against the Noctalia reference during M0 and recorded in `docs/DECISIONS.md`, or replaced.

This document was written before a reference checkout was available. Since M0 one is (`docs/parity/REFERENCE.md`), and the proposals M0 touched are settled in `docs/DECISIONS.md`: the two static libraries (D5), generating the token mirror (D10), watching the config directory and writing off the main loop (D11, D12), and how a click outside closes a panel (D8). The proposals about services and backends are still unchecked; each is confirmed in its feature's parity file. One statement below is known to be wrong about the reference: it has no `wlr-output-power-management` support, so that path in the generic backend is new code, not a port. Since M1 the compositor layer (§5) exists as D59 to D69 describe: each backend is a pure, tested protocol model with a thin asynchronous driver, all IPC runs on the main loop without blocking, and niri is read from its own IPC alone rather than through the reference's three-source join (D61). Since M2 the Settings app (§7.6) exists as D86 to D112 describe; it settles the proposals of §2 and §3 about how Settings learns that the shell runs (D106) and which services it instantiates (D111): so far only the system font, which it reads while the shell writes it (D98). Since M3 the panel manager (§7.3) and the status services (§6) exist as D122 to D143 describe: system daemons are read through a shared GDBus layer (`services/dbus.hpp`) whose proxies and object managers follow their peer's name owner; audio runs on WirePlumber's client library on GTK's own main context, with no PipeWire thread (§8 is corrected); output modes come from `wlr-output-management` for every backend (D129). Settings also uses services for the place search and for the widget editor's availability hints (D139, D140). Since M4 the launcher, clipboard and session panels exist as D144 to D163 describe: the shell's IPC toggles open them on the focused output; clipboard history speaks data-control on GDK's connection and keeps its files on a worker; the calculator runs libqalculate on a worker; session actions go through logind over D-Bus. Since M5 notifications and the OSD exist as D164 to D181 describe: the notification service owns `org.freedesktop.Notifications` through GDBus and drives a pure manager in `core/` (filters, history, Do Not Disturb), decoding pictures on a worker; toasts and the OSD are layer surfaces built by `ui/notifications/` and `ui/osd/`, placed by a pure stack model and fed by pure trigger trackers; the config schema gained families of user-named tables for the filters (D176). Since M6 the wallpaper exists as D182 to D198 describe: a pure model in `core/wallpaper.*`, a service that keeps the chosen wallpapers in the state directory and decodes on workers, one `GtkGLArea` per output on the background layer running the reference's transition shaders (with a GTK-drawn fallback without GL), the niri-only backdrop, and a fullscreen watch on wlr-foreign-toplevel-management attached to every backend as output management is. Since M7 the lock screen exists as D199 to D218 describe: `ui/lock/` locks through gtk4-layer-shell's session-lock API with one view window per monitor and a controller (`LockScreen`); a `LockService` in `services/` carries the lock state everything else follows; PAM runs in `shelly-pam-helper`, started per attempt and read from the main loop; logind's Lock, Unlock, `PrepareForSleep`, `LockedHint` and a sleep delay inhibitor live in `LoginSession`; the desktop is captured through wlr-screencopy for the transitions. The library stubs any other surface made while Shelly holds a lock, so bars, wallpapers and toasts are held back until it ends (D200). Since M8 idle and night light exist as D219 to D233 describe: a pure idle state machine in `core/idle.*` driven by an `IdleService` that registers one ext-idle-notify notification per distinct timeout of both power sources (so a change of power source counts against the time already idle), follows ScreenSaver and logind idle inhibits, game controllers (a gamepad service on libudev and libevdev, read on the main loop) and UPower, turns screens off through the backend (each compositor's IPC, or wlr-output-power-management elsewhere), locks 2 s later without a transition, and suspends through the session service; night light ports the reference's gamma service onto wlr-gamma-control with its schedule maths in `core/night_light.*`.

## 1. System overview

```
                    ┌──────────────────────────── shelly (io.shelly.Shell) ────────────────────────────┐
 compositor         │  ui/         bar · widgets · panels · toasts · OSD · launcher · lock · wallpaper │
 key bindings       │     │ reads state, calls methods                                                 │
   │                │  services/   audio · battery · network · notifications · idle · nightlight · ...  │
   ▼                │     │                                                                            │
 `shelly msg …` ───►│  compositor/ CompositorBackend: hyprland · niri · mango · generic                │
 (GApplication)     │     │                                                                            │
                    │  core/       config schema + store · tokens · glyphs · utilities                 │
                    └───────┬──────────────────────────────────────────────────────────────────────────┘
                            │ watches / writes
                  $XDG_CONFIG_HOME/shelly/config.toml
                            │ watches / writes
                    ┌───────┴──────── shelly-settings (io.shelly.Settings) ────────┐
                    │  settings/   window · sidebar · search · pages               │
                    │  core/ + ui/components/  (same library as the shell)         │
                    └──────────────────────────────────────────────────────────────┘
```

The two processes never talk to each other directly. The config file is the only shared channel: either side writes a key, both sides watch the file and reload (`CFG-04`, `CFG-05`).

## 2. Processes and build targets

| Target | Kind | Installed | Purpose |
|---|---|---|---|
| `shelly` | executable | yes | The shell, a single-instance `Gtk::Application`. Also the CLI: `shelly msg …` is forwarded to the running instance by GApplication's command-line handling, no custom socket (`ARCH-01`). |
| `shelly-settings` | executable | yes | Settings app. A separate process so a crash there cannot take down the bar or lock screen (`ARCH-02`). Normal window, single instance (`SET-01`). |
| `libshelly-core` | static library | no | Config schema and store, design tokens, glyph table, shared UI components. Linked by both executables (`ARCH-03`). |
| `shelly-gallery` | executable | no | Dev-only: every component in every state (`DS-52`). |
| unit tests | executables | no | Run by `meson test`; no display needed (`TEST-01`). |

Notes:

- `ARCH-03` puts shared UI components in `libshelly-core`, while §3.3 says `core/` contains no GTK widgets and is unit-testable. (proposed) Build two internal static libraries, `shelly-core` (from `src/core/`, no GTK widget code) and `shelly-components` (from `src/ui/components/`), and treat the pair as "libshelly-core". Unit tests link only the first.
- **Link order (`ARCH-20`).** gtk4-layer-shell must come before `libwayland-client` in the link line of `shelly`. Verify in the final binary; a wrong order silently turns layer surfaces into ordinary windows.
- `shelly msg settings` starts `shelly-settings`, or focuses it if it is running. (proposed) The shell spawns the process and relies on the Settings app's own GApplication single-instance activation to focus an existing window.
- `SET-14` needs Settings to know whether the shell is running. (proposed) Check whether the shell's GApplication ID is owned on the session bus.

## 3. Layers

Dependencies point downwards only (§3.3).

| Layer | Directory | Contains | May depend on |
|---|---|---|---|
| UI | `src/ui/`, `src/settings/` | Surfaces, widgets, panels, pages | services, compositor, core |
| Services | `src/services/` | State and signals. No widgets. | compositor, core |
| Compositor | `src/compositor/` | `CompositorBackend` and its implementations | core |
| Core | `src/core/` | Config, tokens, glyphs, utilities | nothing in Shelly |

Rules:

- Widgets never touch D-Bus, sockets or Wayland protocols. They read state from a service and call methods on it (`ARCH-10`).
- Services own all I/O and handle their peer disappearing and returning without a restart (`ARCH-13`, `NFR-04`).
- `shelly-settings` uses core and components. (proposed) It also instantiates the few services it needs for capability checks and pickers, such as geocoding for the location search (`WX-01`) and capability probes for `SET-15`, rather than asking the shell.

Repository layout follows §3.4 of the requirements, with one difference: `requirements.md` lives in `docs/`, not at the root.

## 4. Core

### 4.1 Config schema

One table is the only place a setting is declared (`CFG-02`). Each entry carries:

| Field | Used by |
|---|---|
| key (`bar.thickness`) | Store, file I/O |
| type, default, range or allowed values | Validation and clamping (`CFG-03`), reset to default (`SET-12`) |
| label, description, search keywords | Settings rows, search index (`SET-21`) |
| page, group, optional sub-page | Settings layout (`SET-04`, `SET-34`), search result location (`SET-22`) |
| visibility and enablement conditions | "shown only when" and disabled-with-reason rows (`SET-11`) |

Generated from the table: validation, the Settings search index, reset actions and `docs/CONFIG.md`. Keys for `[NEW]` features are fixed in Appendix A of the requirements; `[REF]` keys keep the reference's names and defaults (§2.2) and come from each feature's parity file.

### 4.2 Config store

```
read:   file ──parse──► validate against schema ──► typed snapshot ──► per-key change signals
write:  set(key, value) ─► lock ─► re-read file ─► apply one key ─► write temp ─► rename ─► unlock
watch:  file monitor ─► debounce ~100 ms ─► read path
```

- Missing file means defaults. Invalid values are clamped or defaulted, logged, and reported once as a toast. A file that fails to parse keeps the last good snapshot. Config problems never crash or exit (`CFG-03`).
- Writes are one key at a time under an advisory lock, atomic through rename (`CFG-04`). Because rename replaces the inode, the watcher must monitor the directory, not just the file. (proposed)
- Consumers subscribe to individual keys, so a change updates only the surfaces that need it (`CFG-06`, `BAR-17`). Target: visible within about 200 ms.
- GUI writes normalise the file; comments are not preserved (`CFG-05`).
- `shelly --check-config` runs the read path and prints problems with line numbers (`CFG-07`).

Paths (`CFG-01`):

| Directory | Contents |
|---|---|
| `$XDG_CONFIG_HOME/shelly/` | `config.toml` |
| `$XDG_STATE_HOME/shelly/` | Clipboard and notification history, launcher usage counts, Settings window size |
| `$XDG_CACHE_HOME/shelly/` | Wallpaper thumbnails, weather cache |
| `$XDG_RUNTIME_DIR` | Lock marker (`LOCK-22`) |

### 4.3 Tokens and glyphs

- Tokens are defined once in `data/css/tokens.css` as CSS custom properties and mirrored in `core/` for GL and drawing code (`DS-10`). (proposed) Generate one from the other at build time so they cannot drift.
- Runtime-variable values (bar colour, opacity, font size and weight, font family) are applied by updating custom properties on a CSS provider, not by rebuilding widgets. This is why GTK ≥ 4.16 is required.
- The Tabler TTF is registered privately at startup (`DS-30`). A name-to-codepoint table is generated at build time and unknown names fail the build (`DS-31`). The font is the owner-supplied `assets/tabler.ttf`, which carries glyph names, so the table can be generated from the font itself. It lives in `assets/` rather than the `data/fonts/` path the requirements name.
- `assets/settings.svg` is the application icon of `shelly-settings`. It is installed as an app icon and referenced by the desktop entry; it is not part of the glyph system.
- Appearance is independent of the user's GTK theme and user CSS; all style classes are prefixed `shelly-` (`ARCH-26`).

## 5. Compositor layer

`CompositorBackend` is one interface with four implementations: `hyprland`, `niri`, `mango`, `generic`. It exposes (`ARCH-11`):

| Capability | Consumers |
|---|---|
| Workspaces: id, name, output, focused, occupied, urgent | Workspaces widget, Smart auto-hide |
| Switch to workspace, including an empty one | Workspaces widget |
| Active window: app id, title, output | Active window widget |
| Toggle maximize, close active window | Active window widget |
| Outputs with modes; set refresh rate | Battery popup (`BAT-03`) |
| Output power on/off: Hyprland `dpms`, niri `PowerOffMonitors`/`PowerOnMonitors`, Mango `sleep_monitor`/`wakeup_monitor`; elsewhere wlr-output-power-management, attached to every backend (D221) | Idle service (`PWR-11`) |
| Log out | Session service |
| Overview state, where reported (niri) | Smart auto-hide (`BAR-15`), backdrop |
| Whether the active workspace of an output has windows, and a signal when windows change (D238) | Smart auto-hide (`BAR-15`) |

- The backend is chosen at startup from the environment (`ARCH-12`).
- The generic backend uses `ext-workspace-v1`, `wlr-foreign-toplevel-management`, `wlr-output-management` and `wlr-output-power-management` where available.
- Each capability is queryable. A missing one disables the dependent UI rather than failing (`ARCH-12`, `SET-15`).
- Backends are ported and adapted from the reference (§2.2), with its event loop and timers swapped for GLib.
- Extra Wayland globals are bound on GDK's `wl_display` with Shelly's own registry listener, on the main thread. No second connection unless a protocol requires one (`ARCH-21`).

## 6. Services

Each service is a main-thread object holding state, emitting change signals and exposing methods. All are ported from the reference unless marked new.

| Service | Peer or protocol | Used by |
|---|---|---|
| Audio | PipeWire, through WirePlumber's `mixer-api` and `default-nodes-api` (D127) | Audio widget and popup, OSD |
| Battery | UPower | Battery widget and popup, idle and power mode (power source) |
| Brightness | sysfs backlight per output, logind `SetBrightness` (D128) | Battery widget scroll and popup, OSD |
| Power profile | power-profiles-daemon (optional) | Battery popup, OSD, power mode |
| Network | NetworkManager, read through its ObjectManager; secret agent for Wi-Fi (D132) | Network widget, Wi-Fi panel |
| Bluetooth | BlueZ | Bluetooth widget and panel, OSD |
| System monitor | As in the reference for CPU usage and memory. Since 2026-12-04 also temperatures and graphics cards: `sysmon_probe` finds the sensors and cards in sysfs, `drm_clients` adds up an Intel card's engine time from `/proc/<pid>/fdinfo`, `nvml` loads NVIDIA's library at run time, and `sysmon_probe::read_disk()` asks how full the root filesystem is; the rules are in `core/sysmon.*` and `core/gpu.*` | CPU, RAM, GPU and Disk widgets; Settings, for what this machine has |
| Weather | Open-Meteo over HTTP | Weather widget |
| Location and sun times | Local computation; Open-Meteo geocoding | Weather, night light |
| Notifications | Owns `org.freedesktop.Notifications` | Toasts, history panel, widget, OSD (DND) |
| Clipboard history | `ext-data-control-v1` or `wlr-data-control` (`ARCH-27`), chosen once the first list of globals has arrived (D155); a virtual keyboard for auto-paste (D156) | Clipboard widget and panel, the launcher's calculator copy |
| Applications | Desktop entries through GIO (D147), usage counts (D148) | Launcher, active window icon |
| Calculator | libqalculate, offline, on a worker (D150) | Launcher |
| Wallpaper | Folder scans, the slideshow timer, gdk-pixbuf decoding and cached thumbnails on workers (D190, D194, D195); the chosen wallpapers in the state directory (D182) | Wallpaper and backdrop surfaces, picker, lock background (M7) |
| Idle | `ext-idle-notify-v1` on GDK's connection, one notification per distinct timeout (D219); drives `idle::Machine` and carries out its effects through the backend, the lock service and the session service (D220 to D223) | Power feature |
| Power mode | Feeds `power_mode::Machine` (`core/power_mode.*`) the power source from UPower once it is settled, the built-in display from the backend's output list and the profiles of power-profiles-daemon; sets the display's mode through the backend and the active profile through the Power profile service (D268 to D272) | Power feature (`PWR-30` to `PWR-38`) |
| ScreenSaver | Owns `org.freedesktop.ScreenSaver` (Inhibit, UnInhibit, ActiveChanged); logind's `BlockInhibited` idle block (D224) | Idle, lock screen (`ActiveChanged`) |
| Sound | `SoundService` hears the five events of §6.11 and plays each one's WAV file through `SoundPlayer`: one PipeWire stream per sound on a WirePlumber core of its own, files read on a worker and parsed by `core/sound.*` (D278). It holds logind's shutdown delay while a shutdown sound is set (D281) and keeps the startup marker (D280). Settings has a `SoundPlayer` of its own for the play buttons (D283) | Sounds feature (`SND-01` to `SND-17`) |
| USB | udev `usb_device` add and remove, watched only while a USB sound is set; `sound::UsbGate` decides what is heard (D282) | Sound |
| Gamepad (new) | libudev + libevdev: joystick event nodes and hot-plug, read on the main loop, 1 s quiet after counted input (D226) | Idle |
| Night light | `wlr-gamma-control` on GDK's connection, one control per output while on; the schedule maths in `core/night_light` (D228 to D231) | Night Light page, OSD |
| Session | logind over D-Bus, the compositor's log out, uwsm (D152); Suspend locks first (D214) | Session panel, lock screen, idle |
| Lock state (new) | `LockService`: whether a lock is asked for or held, and how to start one (D199) | Session actions, IPC, panels, toasts, OSD, bars, wallpapers |
| Login session | logind: this session's Lock and Unlock, `LockedHint`, `PrepareForSleep`, the sleep delay inhibitor (D214) | Lock screen |
| Authentication | `shelly-pam-helper`, PAM service `shelly`, per attempt, 15 s limit (D205) | Lock screen |
| Fingerprint | fprintd over D-Bus (D207) | Lock screen |
| Accounts | AccountsService (optional), `~/.face`, GECOS (D212) | Lock screen |
| Screen capture | wlr-screencopy on GDK's connection, converted on a worker (D201) | Lock screen's transitions and `blurred_desktop` |
| System font (new) | GSettings `org.gnome.desktop.interface` | The shell applies Appearance › Font to it; the Appearance page reads it (D98) |

Rules for every service:

- **No blocking on the main loop (`NFR-01`).** D-Bus calls are asynchronous. HTTP, file scans, image decoding and PAM are asynchronous or run on worker threads, and results are marshalled back to the main loop.
- **Idle cost (`NFR-02`).** No polling faster than once per second. A service with no visible consumer does not poll.
- **Availability.** Each service reports whether it is usable. Widgets render nothing when it is not (`WGT-03`); Settings shows the option disabled with a reason (`SET-15`).
- **Logging (`NFR-07`).** One log domain per service; a repeating error is logged once.
- **Network (`REF-20`, `NFR-05`).** Only Open-Meteo, only after a location is set. Never `noctalia.dev`.

### 6.1 Idle state machine

Kept in `services/` as pure logic with an injected clock so it is unit-testable (`TEST-01`). Inputs: compositor idle and resume notifications, power source, gamepad last-activity time, config timeouts.

```
on compositor "idled" for timeout T:
    since = now - gamepad.last_activity
    if since < T:  wait (T - since), then check again
    else:          run the action (screen off | suspend)
on compositor "resumed":   cancel pending checks; undo screen-off
on controller input while Shelly turned screens off:   turn them back on
on power source change:    switch to the other timeout pair, measured against time already idle
```

Covers `PWR-10` to `PWR-24`. The gamepad service ignores accelerometer nodes and axis movement inside a dead zone (`PWR-22`), and degrades to a single log line when devices are unreadable (`PWR-24`).

Built in M8 (D219 to D227) as `idle::Machine` in `core/idle.*`, unit-tested with a fake clock:

```
compositor idled(T) ─┐                       ┌─► screens off (backend) ─► 2 s ─► lock (instant)
compositor resumed ──┤                       ├─► screens on
UPower OnBattery ────┼─► idle::Machine ──────┼─► suspend (session service; locks first)
controller input ────┤   (one notification   └─► (deadline) ─► tick(): deferred checks, the lock
ScreenSaver/logind ──┤    per distinct timeout
PrepareForSleep ─────┘    of both sources)
```

An action that ran stays done until activity, also across a change of power source; an inhibit release makes every countdown but those of actions that ran start again; waking from sleep and new settings start everything over. Screens that cannot be turned off make "Turn screen off after" act as Never (D221).

## 7. UI layer

### 7.1 Surfaces

| Surface | Kind | Namespace (`ARCH-25`) | Per output |
|---|---|---|---|
| Bar | Layer surface, `top` layer (`BAR-10`) | `shelly-bar` | Yes (`MON-01`) |
| Popups and panels | Layer surface | `shelly-panel` | On the opening bar's output (`MON-03`) or the focused one (`IPC-02`) |
| Launcher | Layer surface | `shelly-launcher` | Focused output |
| Toasts | Layer surface | `shelly-toast` | As in the reference (`MON-04`) |
| OSD | Layer surface | `shelly-osd` | As in the reference |
| Wallpaper | Layer surface, background layer (`WALL-05`) | `shelly-wallpaper` | Yes |
| Backdrop | Layer surface | `shelly-backdrop` | Yes |
| Lock | `ext-session-lock-v1` surface, through gtk4-layer-shell (D199) | — | Exactly one per output (`ARCH-24`) |

Output hotplug adds and removes per-output surfaces without a restart (`MON-01`).

### 7.2 Bar

```
BarWindow (one per output)
└── three lanes: Start · Center · End        Center is centred on the bar itself (BAR-11)
    └── WidgetHost per widget                hover tint, tooltip, gestures, visibility
        └── the widget                       reads one or more services
```

- Exactly seventeen widgets, each in one lane with a shown/hidden flag (`WGT-01`). The host applies the common rules; the widget supplies content.
- Gestures come from the table in `DS-44` and nowhere else. Scroll input is normalised once in the host: one wheel notch is one step, touchpad deltas accumulate to a threshold (`DS-43`).
- Vertical bars stack glyph above text. Sideways text uses one shared `RotatedBin` container, since `GtkLabel` has no angle property (`ARCH-22`, `AW-05`).
- Values that update use tabular figures and reserve their widest width (`DS-04`).
- Colour, opacity, font and widget changes update surfaces in place; only a position change may recreate them (`BAR-17`).
- Auto-hide Off sets an exclusive zone (`BAR-13`). On and Smart reserve none and reveal from the screen edge (`BAR-14`, `BAR-15`, D234). The surface stays mapped; its content slides out and the input region shrinks to a 3 px strip (D236). Whether a bar is shown is one pure rule, `core/autohide` (D237).
- Bar tooltips open on the side of the bar that faces into the screen (`DS-41`, D240).

### 7.3 Panels

A single panel manager owns popup and panel lifetime and enforces `DS-42`:

- One open at a time; opening another closes the first.
- Closes on a second click of its widget, a click outside, or Escape.
- Placement is "near widget" (aligned along the bar, 8 px from the bar edge, clamped on screen) or "centre".
- The bar stays revealed while its panel is open. An auto-hide bar reserves nothing, so the manager is told its band: near-widget panels keep their distance from it and the click shields leave it out (D239).
- Keyboard focus is taken only when the panel has text input or keyboard navigation.

Built in M3 (D8, D122 to D124). A panel is a layer surface on the `overlay` layer (`shelly-panel`), anchored to its bar's edge with an exclusive zone of 0 and centred on its widget. A click outside it lands on a "click shield": one near-invisible layer surface per output on the `top` layer (`shelly-panel-shield`), anchored to all edges with an exclusive zone of 0, so it keeps off the space the bars reserve and a click on a bar reaches the bar. Each panel's content is built when it opens and destroyed when it closes. Panels take the keyboard while open, since every one has controls that need it (`NFR-06`).

### 7.4 Shader surfaces

`GskGLShader` is deprecated, so every shader effect (wallpaper and lock transitions, blur) renders in a `GtkGLArea` with normal widgets layered above it in a `GtkOverlay` (`ARCH-23`). The reference's GLSL transition shaders are ported near-verbatim (§2.2). Images decode off the main thread and the current wallpaper stays up until the next is ready (`WALL-05`).

### 7.5 Lock screen

```
Unlocked ──lock──► Cover ──any input──► Sign-in ──PAM ok──► Unlocked
                     ▲                      │
                     └─ Escape (empty) / 30 s idle
```

Security rules, all mandatory (`LOCK-20` to `LOCK-25`):

- Lock only through `ext-session-lock-v1`. If the compositor lacks it, lock actions are disabled. Never imitate a lock with a fullscreen window.
- Unlock only after PAM succeeds, or within the reference's grace period when enabled.
- A marker file in `$XDG_RUNTIME_DIR` exists while locked. If Shelly starts and finds it, it locks again before showing anything else.
- PAM runs in the helper process `shelly-pam-helper` (`ARCH-04`, `LOCK-06`), started per attempt and read asynchronously. The password is never logged and its buffer is cleared after each attempt.
- No notification content, toast, OSD or panel is visible while locked.
- No popovers, tooltips or dropdowns on lock surfaces (`ARCH-24`).

Built in M7 (D199 to D218):

```
shelly msg lock / Lock / logind Lock / PrepareForSleep
        │
        ▼
LockService ── state ──► panels close, toasts and OSD hide, bars and wallpapers hold (D200, D202)
        │
        ▼
LockScreen ── capture (wlr-screencopy, 500 ms) ──► GtkSessionLockInstance ──► LockWindow per monitor
   │  steps, grace, status, marker, DND, LockedHint            GtkOverlay: background GLArea
   │                                                                       Cover / Sign-in widgets
   └── Enter ──► PamAuthenticator ──socket──► shelly-pam-helper ──► PAM ("shelly")
                                                               transition GLArea (capture, masked)
```

### 7.6 Settings app

```
SettingsWindow
├── Sidebar: search field · nine fixed entries (SET-03)  ──or──  search results (SET-22)
└── Page stack: page ─► groups (cards) ─► rows (label, description, control)
                 └── sub-pages for widget settings, with back button and breadcrumb (SET-34)
```

- Pages and rows are built from the schema wherever possible, so every setting is searchable by construction (`SET-21`). Custom editors exist for the widget editor (`SET-30` to `SET-36`), the session action list (`SES-01`) and pickers. A setting appears once the milestone that builds its feature is reached (D86).
- Changes apply immediately; sliders are debounced, text fields commit on Enter or focus loss (`SET-10`).
- Same tokens and components as the shell (`SET-05`).

## 8. Threading

| Thread | Work |
|---|---|
| Main (GLib main loop) | All GTK, all service state, Wayland protocol handling, GDBus async callbacks, timers |
| Worker threads or async I/O | PAM, image decoding and thumbnailing, folder scans, HTTP, libqalculate evaluation if it can be slow |
| PipeWire | No thread of its own: WirePlumber's `WpCore` runs on the main context, as the reference also dispatches PipeWire on its main thread (D127) |

Service state is only touched on the main thread. Workers hand results back through the main context (`post_to_main_context`). Since M3 the workers are: the system monitor's `/proc` reads, backlight discovery and the sysfs fallback write, rfkill, and the weather cache (each a `SerialWorker`). M4 adds the calculator (libqalculate lives on its worker for its whole life), the launcher's usage file, the clipboard's files and checksums, and the clipboard panel's image decoding. M6 adds the wallpaper's folder scans and state files, its decoding, and two thumbnail workers. M7 adds no thread for PAM: the helper is another process, read from the main loop; the passwd lookup and the photo's decoding (accounts) and the capture's conversion run on workers. M8 adds none: controller events are read without blocking on the main loop, at most once a second per controller while it is in use (D226), and the gamma ramp is a small memfd written in place.

## 9. IPC

The command set in `IPC-01` is complete: `launcher toggle`, `clipboard toggle`, `session toggle`, `wallpaper toggle`, `lock`, `settings`, plus `--version` and `--check-config`. A second `shelly` invocation without `msg` prints a message and exits. Adding a command is a scope change (`SCOPE-01`).

## 10. Failure handling

| Situation | Behaviour |
|---|---|
| Config missing, invalid or unparseable | Defaults, clamp, or last good config; never exit (`CFG-03`) |
| D-Bus peer absent or restarting | Dependent UI hides or disables, recovers when the name returns (`ARCH-13`, `NFR-04`) |
| Compositor socket drops | Backend reconnects (`ARCH-13`) |
| Protocol not supported | Feature disabled with a reason in Settings (`SET-15`, `NL-12`, `LOCK-20`) |
| Weather fetch fails | Keep last value; tooltip shows last update time (`WX-05`) |
| Controller devices unreadable | Log once, continue without the feature (`PWR-24`) |
| Shell dies while locked | Session stays locked; relock on restart (`LOCK-22`) |
| Settings app crashes | Shell unaffected (`ARCH-02`) |

## 11. Testing

- Logic that can be tested without a display lives in `core/` or as pure classes in `services/` with injected clocks and fake peers: config schema and atomic writes, workspace model, idle state machine, night-light schedule maths, weather parsing, calculator, launcher ranking, notification filters (`TEST-01`).
- A debug Meson option enables ASan and UBSan (`BLD-03`); warnings are errors in CI (`NFR-08`).
- Visual review uses `shelly-gallery` and the `DS-53` checklist. Compositor coverage uses the manual matrix in `docs/TESTING.md` (`TEST-02`).
