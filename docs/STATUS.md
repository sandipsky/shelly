# Status: every requirement against the definition of done

M9's last task (`docs/IMPLEMENTATION_PLAN.md`, 9.7): each ID of `docs/requirements.md` walked against the definition of done in §9. State at the end of M9, 2026-11-19.

## How to read this

§9 says a requirement is done when (1) it behaves as specified on Hyprland, niri and Mango, or degrades as §7 requires; (2) its settings are in the schema, editable in Settings, live and searchable; (3) it uses only shared tokens and components and passes `DS-53`; (4) bar widgets have their tooltip and follow the gesture table; (5) `[REF]` items have a complete parity file; (6) tests exist where §9 asks, and the build is warning-free; (7) nothing outside the document was added.

**Condition 1 is open for everything that touches the compositor.** None of Hyprland, niri and Mango runs on the development machine (WSL, `docs/OPEN_QUESTIONS.md` V1). Everything was checked against the generic backend in a headless sway, the three backends against fake compositor sockets in the unit tests, and the niri backend also against a scripted niri socket with the real shell. The walk-through in `docs/TESTING.md` ("Verifying on a real machine") is what closes condition 1; the last column below says which part of it a requirement needs.

Conditions 2 to 7 hold for every row unless the row says otherwise: every setting is declared once in the schema and is editable, live and searchable (a unit test checks that every built setting is searchable; `kBuiltMilestone` is 9, D235); the build has no warnings with `-Werror`; the unit tests pass, also under AddressSanitizer and UndefinedBehaviorSanitizer; the parity files listed under `REF-10` exist; nothing outside the requirements was added (every addition the reference tempted is a question in `docs/OPEN_QUESTIONS.md`, not code).

| Status | Meaning |
|---|---|
| **Done** | Built, and checked here as far as this machine allows (unit tests, headless sway, fake daemons) |
| **Partly** | Built; a stated part is not met or could not be checked here |
| **Rule** | A rule for how Shelly is built; kept throughout |
| **Owner** | Built as the parity file or decision says, with a question to the owner still open |

"Real machine §n" points to the numbered checks in `docs/TESTING.md`, "Verifying on a real machine".

## 0. How the document is used

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `SCOPE-01` | Scope guard | Rule | Questions Q18–Q63 instead of additions; §1.3 non-goals absent | — |
| `SCOPE-02` | Reference first | Rule | `docs/parity/*.md` cite the reference file and line for each behaviour | — |
| `SCOPE-03` | Ask instead of guessing | Rule | D1–D244, Q1–Q63 | Answers to Q18–Q63 |
| `SCOPE-04` | Milestones in order | Partly | M0–M9 in order; M2 was started with M1's exit criterion open, on the owner's request | M1's criterion (V1) |

## 2. Reference

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `REF-01` | The reference checkout, recorded | Done | `docs/parity/REFERENCE.md`: `../noctalia-main`, 5.5.0 | — |
| `REF-02` | Reference read-only, not a build dependency | Rule | Nothing in `meson.build` refers to it | — |
| `REF-03` | Local checkout authoritative | Rule | Differences noted in each parity file | — |
| `REF-10` | Parity file before code | Done | `docs/parity/`: bar, compositor-hyprland, -niri, -mango, -generic, workspaces, active-window, clock, calendar, system-monitor, network, audio, battery, bluetooth, weather, launcher, session, clipboard, notifications, osd, wallpaper, lockscreen, idle, nightlight | — |
| `REF-11` | Options dropped only for non-goals | Owner | Each parity file's "Dropped" table; borderline drops asked (Q27, Q44) | Q27, Q44 |
| `REF-12` | Kept options on their feature's page, grouped as the reference | Done | Schema groups from the reference's Settings registry (parity files) | — |
| `REF-20` | No calls to noctalia.dev | Done | No such host in `src/` or `data/`; weather and places from Open-Meteo only | — |
| `REF-21` | MIT notices, `THIRD_PARTY_NOTICES.md` | Done | Notices on ported files; Noctalia, Tabler, the Settings icon, libqalculate listed | — |
| `REF-22` | No Noctalia names, logos, wallpapers | Done | None in UI strings, CSS or assets (`WS-15`'s palette heading says "Palette") | — |

## 3. Technology and architecture

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `ARCH-01` | Single-instance shell; `shelly msg` through GApplication | Done | `command-line` test; M2, M4 checks | — |
| `ARCH-02` | Settings is its own process | Done | `shelly-settings` | — |
| `ARCH-03` | Static `libshelly-core` linked by both | Done | `src/meson.build` (core, compositor, services, components) | — |
| `ARCH-04` | `shelly-pam-helper` in libexec, without GTK or core | Done | Installed to `libexec`; links libpam and the C++ runtime only (ldd, M9) | — |
| `ARCH-10` | Widgets only through services | Done | Code structure; reviewed per milestone | — |
| `ARCH-11` | Backend interface: workspaces, active window, maximize, close, outputs, power, log out, overview | Partly | Unit tests of the three models and backends against fake sockets; generic backend in sway | V1, V2: real machine §4 (1, 2), §4c.3, §4g.1 |
| `ARCH-12` | Backend chosen from the environment; missing capabilities disable UI | Done | Unit test of detection; sway without workspaces hides the widget (`WGT-03`) | Real machine §3 (which backend the log names) |
| `ARCH-13` | Peers disappearing and returning | Done | M9 robustness run: UPower, NetworkManager, BlueZ, power-profiles-daemon, logind, PipeWire, the niri socket each stopped and started; reconnect unit tests for all three IPC backends | Restarting the real compositor's IPC is not possible; a real daemon restart (`systemctl restart upower`) |
| `ARCH-20` | gtk4-layer-shell before libwayland-client | Done | `link-order` test | — |
| `ARCH-21` | Extra protocols on GDK's connection | Done | All protocol clients bind on GDK's `wl_display` | — |
| `ARCH-22` | `RotatedBin` for sideways text | Done | Active-window title on left and right bars (M1, M9 screenshots) | — |
| `ARCH-23` | Shaders in `GtkGLArea` | Done | Wallpaper and lock transitions (M6, M7) | A GPU (V9) |
| `ARCH-24` | Lock surfaces: one per output, no popups | Done | Code review; no popover or tooltip on lock windows | — |
| `ARCH-25` | Layer namespaces | Done | `shelly-bar`, `-panel`, `-launcher`, `-toast`, `-osd`, `-wallpaper`, `-backdrop` (and `-panel-shield`); README | A niri layer rule (real machine §4e.5) |
| `ARCH-26` | Independent of the GTK theme and user CSS | Done | `shelly-` classes; GTK's built-in theme forced (D9); since M9 the user's `gtk.css` is shut out by a theme replay above it (D247): the bar, a popup and Settings unchanged under `GTK_THEME=HighContrastInverse` and a hostile `gtk.css` (before D247 they were not) | Real machine §4h.7 |
| `ARCH-27` | Clipboard through data-control | Done | ext/wlr data-control on sway (M4) | Each compositor's data-control (V7) |

## 3.6–3.8 Configuration, IPC, monitors

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `CFG-01` | One config file; state and cache directories | Done | `core/paths`; unit tests | — |
| `CFG-02` | One schema table generates validation, search, reset, CONFIG.md | Done | `config-doc-is-current` test; schema tests | — |
| `CFG-03` | Defaults, clamping, last good config, a toast once | Done | Store unit tests; M5 toast check | — |
| `CFG-04` | One key per write, locked, atomic | Done | Writer unit tests | — |
| `CFG-05` | Both processes watch and reload | Done | Store reload test; every manual check edits the file live | — |
| `CFG-06` | Live within ~200 ms, surfaces kept | Done | M2 checks; bar changes in place (`BAR-17`) | — |
| `CFG-07` | `--check-config` with line numbers | Done | `command-line` test | — |
| `IPC-01` | The six commands | Done | `command-line` test; M4, M6, M7 checks | Bind them in each compositor (real machine §4c) |
| `IPC-02` | IPC panels on the focused output | Partly | Focused output from each backend; sway has one output and no focus report | Two monitors on each compositor |
| `MON-01` | One bar per output, hot-plug | Partly | Plugging in (`create_output`) checked; unplugging hangs headless sway (V9) | Real machine §4.5, §4e.3 |
| `MON-02` | Each bar's workspaces | Done | Workspace model tests per output; scripted niri | Two monitors |
| `MON-03` | Panel on its bar's output | Done | Panel manager takes the anchor's output | Two monitors |
| `MON-04` | Toasts, OSD, wallpaper, lock follow the reference on several outputs | Partly | Two headless outputs (M5, M6, M7) | `follow_focused_output` on a compositor that reports focus (V8) |

## 4. Design system

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `DS-01` | One visual language | Done | Shared tokens and components; screenshots of every surface (M9 review) | — |
| `DS-02` | Quiet chrome | Done | `DESIGN.md`, agreed (D38) | — |
| `DS-03` | Predictable interaction | Done | `WidgetHost` applies gestures for all widgets | — |
| `DS-04` | No jitter | Partly | Tabular figures; bar widgets reserve no width by the owner's choice (D252); a clock format with day or month names still changes width (V3) | — |
| `DS-05` | Short, purposeful motion | Done | Motion tokens; instant without animations | — |
| `DS-10` | Tokens only | Done | `tokens.css` and its C++ mirror; no literal colour, size or duration in the CSS | — |
| `DS-11` | Reference role names | Done | Token tests (values of the reference's palette) | — |
| `DS-12` | Font family from Appearance | Done | M2 check | — |
| `DS-20` | Components built once, reused | Done | `ui/components/`, used by Settings and the shell; side tooltips and accessible names added there in M9 | — |
| `DS-21` | No stock-themed widget | Done | Gallery; M9 review | — |
| `DS-22` | Visible focus rings | Partly | A ring for every component in the stylesheet; drawn in the gallery with the states set by hand; GTK puts `:focus-visible` on the right control after Tab (M9 log). No ring was seen on screen after Tab in the test session (V12) | Real machine §4h.3 |
| `DS-30` | Tabler font, private | Done | `assets/tabler.ttf`, installed as `fonts/tabler-icons.ttf`, registered through fontconfig | — |
| `DS-31` | Glyph table at build time | Done | `glyph_table.hpp`; unknown names fail to compile | — |
| `DS-32` | Outline glyphs only | Done | `-filled` names do not compile | — |
| `DS-33` | Images that are not glyphs | Done | Icon theme, avatar, wallpapers, launcher SVGs | — |
| `DS-40` | Hover tint | Done | M1; kept while a panel is open (D72) | — |
| `DS-41` | Tooltips: inward side, ~500 ms | Done | M9: Shelly's own bar tooltips on all four edges (D240) | — |
| `DS-42` | Panels: one at a time, close rules, placement, bar stays revealed | Done | M3, M4; M9 with auto-hide (D239) | — |
| `DS-43` | Scroll steps | Done | Scroll unit tests; one step per notch, also on workspaces (D73, confirmed by the owner in D113) | A real touchpad |
| `DS-44` | Gesture table | Done | Per widget, M1–M6 | — |
| `DS-50` | Design study | Done | `DESIGN.md` §1 | — |
| `DS-51` | `DESIGN.md` agreed | Done | D38 | — |
| `DS-52` | Gallery | Done | `shelly-gallery` | — |
| `DS-53` | Visual checklist, 1×–2×, vertical | Partly | M9 review at 1×, 1.25×, 1.5×, 2×, top and left bars, in a software renderer; tooltips of vertical bars fixed (D240); the Minimal empty label's contrast raised (D242) | A real display at fractional scale (real machine §4h.4); Hyprland, niri, Mango |

## 5. Settings app

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `SET-01` | Normal window, single instance, three ways to open | Done | M2 | — |
| `SET-02` | Sidebar with search, page on the right | Done | M2 | — |
| `SET-03` | Exactly ten entries (Sounds since 2026-11-30, D277) | Done | M2, M9 screenshots; the Sounds page offscreen (`docs/TESTING.md`, "Sounds") | — |
| `SET-04` | Pages of groups of rows | Done | M2; description wraps to two lines (T1) | — |
| `SET-05` | Same tokens and components | Done | — | — |
| `SET-06` | Size, minimum, remembered, own title bar | Partly | Floating window in sway (D105) | Tiled and maximized (V5) |
| `SET-10` | Immediate apply, debounce, commit on Enter | Done | M2 | — |
| `SET-11` | Dependent rows disabled or hidden | Done | M2, M7, M8 | — |
| `SET-12` | Reset to default | Done | Shown; store reset unit-tested | Clicking through by hand |
| `SET-13` | Keyboard throughout | Partly | M2, M8; rows' controls named for screen readers (D241). In M9's session Tab stepped through the sidebar's pages instead of entering the page, unlike M2 (V12) | Real machine §4h.3 |
| `SET-14` | Shell-not-running banner | Done | M2 | — |
| `SET-15` | Unusable options disabled with a reason | Done | M3 (availability), M7, M8 | Each compositor's capabilities |
| `SET-20`–`SET-25` | Search | Done | Search unit tests; M2 | — |
| `SET-30`–`SET-36` | Widget editor | Done | M2 | — |

## 6.1 Appearance

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `APP-01`–`APP-04` | Font family and size through GSettings `font-name` | Done | System-font unit tests; M2 keyfile backend | GTK applications on the real desktop picking it up |
| `APP-05` | Shelly's sizes unaffected | Done | — | — |
| `APP-06` | No GSettings schema: size disabled | Partly | Code path only; the schema is installed here | A system without `gsettings-desktop-schemas` |

## 6.2 Bar

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `BAR-01`–`BAR-06` | Height, position, opacity, colour, font size, weight | Done | M1, M2 | Real machine §4.4 |
| `BAR-07` | Auto-hide Off, On, Smart | Done | M9 (D234–D239) | Real machine §4h |
| `BAR-08` | Widget editor | Done | M2 | — |
| `BAR-10` | One bar per output, top layer, flush | Done | M1 | Two monitors |
| `BAR-11` | Three lanes, true centre, title shrinks first | Done | M1 (D70) | — |
| `BAR-12` | Vertical bars | Done | M1, M3, M9 | — |
| `BAR-13` | Off reserves its space | Done | M1; M9 (usable area 0 34 1280 686) | — |
| `BAR-14` | On: hidden, edge reveal, no space | Done | `core/autohide` tests; M9 in sway (strip, leave, panel, workspace reveal, vertical) | Real machine §4h |
| `BAR-15` | Smart | Done | Unit tests; M9 against a scripted niri socket (empty workspace, window, overview, switching) | Real niri overview; Hyprland and Mango workspaces |
| `BAR-16` | Hover and tooltips | Done | M9 (D240) | — |
| `BAR-17` | In-place updates; only position recreates | Done | M1, M3 (D143); auto-hide mode in place (M9) | — |

## 6.3 Bar widgets

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `WGT-01`–`WGT-05` | Seventeen widgets, text, availability, tooltip, sub-pages | Done | M1–M6; GPU and Disk after M9 | — |
| `LW-01`–`LW-04` | Launcher widget | Owner | M4 | Q32 (bundled SVGs) |
| `WPW-01`–`WPW-04` | Wallpaper widget and popup | Owner | M6 | Q47; real machine §4e.1 |
| `AW-01`–`AW-05`, `AW-07`, `AW-08` | Active window | Done | M1, M2; `AW-08` and the inert room after a short text (D259, D260) built, not seen running | Real machine §4.2 |
| `AW-06` | Maximize and close | Partly | Close checked on sway; maximize never tried (V2) | Real machine §4.2 |
| `WX-01`–`WX-05` | Weather | Owner | Unit tests (parsing, units); real Open-Meteo (M3) | Q29, Q30 |
| `WS-01`–`WS-15`, `WS-17`, `WS-18` | Workspaces | Done | Workspace model tests; scripted niri (M1); Minimal empty label at 0.68 for contrast (D242) | Q63; real machine §4.1 |
| `WS-16` | Urgent colour | Done | Scripted niri (M1) | Urgency from a real application |
| `CPU-01`, `RAM-01`, `SYS-01`, `SYS-02` | CPU and RAM | Owner | `/proc` parsing tests; M3 | Q18 (colour tint) |
| `CPU-02`, `RAM-02`, `SYS-03`–`SYS-07` | The second value of CPU and RAM, the click, the tooltips, the glyphs | Owner | Sensor choice and formats unit-tested; the system monitor run on the owner's laptop; Settings rows and glyphs offscreen (`docs/TESTING.md`, "CPU, RAM and GPU widgets") | V15: the widgets on a bar, the click; Q73, Q74, Q78; real machine §4j |
| `DISK-01`, `DISK-02`, `DISK-10` | Disk widget: the root partition | Owner | Block arithmetic and formats unit-tested; the root partition read on the owner's laptop and compared with `df`; Settings rows and glyph offscreen | V15: the widget on a bar; Q79, Q80; real machine §4j |
| `GPU-01`–`GPU-13` | GPU widget | Owner | `tests/test_gpu.cpp` against made-up `/sys` and `/proc`; Intel `i915` and NVIDIA (NVML) read on the owner's laptop; Settings rows offscreen, the disabled states with the machine's second card and sensors hidden | V15: the widget on a bar; AMD, Arc, `nouveau`; a card that powers down; Q75–Q77; real machine §4j |
| `NET-01`–`NET-05` | Network widget and Wi-Fi panel | Partly | NetworkManager mock (M3) | V6: a real network, password, wrong password; real machine §4b.1 |
| `BAT-01`–`BAT-05` | Battery widget and popup | Partly | UPower and power-profiles-daemon mocks (M3) | V6: a real battery, backlight, several refresh rates; Q19–Q23 |
| `AUD-01`–`AUD-04` | Audio | Done | PipeWire with null devices (M3); PipeWire restarting (M9) | Real devices (real machine §4b.2) |
| `CLK-01`–`CLK-04` | Clock and calendar | Owner | Format and calendar unit tests; M1, M4 | Q36 |
| `NTW-01`, `NTW-02` | Notifications widget and history panel | Done | M5 | Real applications (V8) |
| `CLW-01`–`CLW-04` | Clipboard | Owner | Unit tests; M4 with sway's data-control | Q33; real machine §4c.2 |
| `BTW-01`, `BTW-02` | Bluetooth | Partly | BlueZ mock (M3) | V6: real pairing; Q26–Q28 |
| `SES-01`–`SES-07` | Session | Owner | M4 against a fake logind | Q34, Q35; real machine §4c.3 |

## 6.4–6.10 Features

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `WALL-01`–`WALL-04`, `WALL-07`, `WALL-08` | Wallpaper settings, page, persistence | Owner | Unit tests; M6 | Q43–Q48 |
| `WALL-05` | Renderer, off-thread decode | Partly | llvmpipe in sway (M6) | A GPU; unplugging (V9) |
| `WALL-06` | PNG, JPEG, WebP | Done | M6 (glycin decodes WebP here) | A system with `webp-pixbuf-loader` |
| `LCH-01`–`LCH-09` | Launcher | Owner | Ranking and calculator unit tests; M4 | Q31; focus of the launched window (V7) |
| `LOCK-01`–`LOCK-05`, `LOCK-07`–`LOCK-09` | Lock screen | Owner | Lock unit tests; M7 | Q49–Q54; real machine §4f |
| `LOCK-06`, `LOCK-21`, `LOCK-23` | PAM in the helper, unlock only through PAM or grace, buffer cleared | Partly | Fake and real helper, wrong password with real PAM (M7) | The right password with real PAM (V10) |
| `LOCK-20` | ext-session-lock-v1 only | Done | M7; lock actions disabled without it (code) | A compositor without it |
| `LOCK-22` | Relock after a crash | Partly | M7 in sway | Hyprland's `allow_session_lock_restore` (V10) |
| `LOCK-24`, `LOCK-25` | Nothing else visible while locked; no popovers | Done | M7 | — |
| `NOT-01`–`NOT-07` | Notifications | Owner | Manager and filter unit tests; M5 | Q38, Q39, Q42; real `notify-send` and applications (V8) |
| `OSD-01`–`OSD-04` | OSD | Owner | Trigger unit tests; M5 | Q40 (lock-key polling cost, measured in M9), Q41 |
| `PWR-01`–`PWR-04`, `PWR-10`–`PWR-17` | Power | Owner | Idle state machine with a fake clock; M8 with dbusmock | Q55, Q56, Q58, Q59; real machine §4g |
| `PWR-05`–`PWR-08`, `PWR-30`–`PWR-38` | Refresh rate and power profile by power source | Owner | `power_mode::Machine` unit tests; read-only on the owner's laptop and Settings offscreen (`docs/TESTING.md`, "Power source values") | An actual switch on plugging in, unplugging and at startup (V13); Q64–Q67; real machine §4g.7 |
| `PWR-20`–`PWR-24` | Game controllers | Partly | Virtual uinput pads (M8) | A real controller (V11); Q57 |
| `SND-01`–`SND-17` | Sounds: startup, shutdown, USB, notification | Owner | WAV, USB and notification rules unit-tested; player, service and page against a private PipeWire with a null sink, the recording compared with the files (`docs/TESTING.md`, "Sounds") | Real speakers, a real plug, shutdown and login (V14); Q68–Q72; real machine §4i |
| `NL-01`–`NL-13` | Night light | Owner | Schedule maths unit tests; M8 | Colours really changing (headless sway refuses ramps); Q60–Q62 |

## 7. Non-functional

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `NFR-01` | Main loop never blocks on I/O | Done | Workers and async calls throughout (`SerialWorker`, GDBus, libsoup, the PAM helper) | — |
| `NFR-02` | Idle cost | Owner | M9: 0.24 wake-ups a second idle without the lock-keys OSD; 3.3 with it (its 1 s LED poll, on by default, Q40); hidden CPU, RAM, Weather and Clock widgets do not tick (D243); waiting for PipeWire no longer polls (D246) | Q40 |
| `NFR-03` | Bar within ~0.5 s | Done | M9: the first bar's first frame 62–84 ms after the start in a headless sway (was 141–256 ms before the wallpaper waited for it, D245) | Real machine §4h.5 |
| `NFR-04` | Missing or crashing peers never crash the shell | Done | M3, M8; M9 robustness run on the ASan build: every peer stopped and started, the widgets hid or fell back and came back | Real daemons |
| `NFR-05` | Privacy | Done | Only Open-Meteo, only with a location; history files 0600 | — |
| `NFR-06` | Keyboard, accessible names, contrast | Partly | Keyboard operation of Settings and every panel (M2, M4, M9); names added in M9 (D241); contrast unit test incl. the Minimal empty label (D242) | Focus rings (V12); a screen reader (no AT-SPI here): real machine §4h.3, §4h.8 |
| `NFR-07` | `--verbose`, one domain per service, repeats once | Done | `core/log`; M9 removed a repeating PipeWire message (D246) and logs the startup time and panel focus | — |
| `NFR-08` | Warnings as errors, one format, RAII, sanitizers | Done | `werror=true`, `.clang-format`, ASan/UBSan runs every milestone | — |

## 8–9. Build, packaging, testing

| ID | Requirement | Status | Evidence | Still to check |
|---|---|---|---|---|
| `BLD-01` | Standard Meson workflow | Done | — | — |
| `BLD-02` | Uninstalled runs | Done | `meson devenv`, `SHELLY_DATA_DIR` | — |
| `BLD-03` | Sanitizer option | Done | `-Db_sanitize=address,undefined` | — |
| `BLD-04` | Installed files | Done | `meson install --destdir` (M9): binaries, helper in libexec, data, desktop entry, icon, PAM file | A system install with `--sysconfdir=/etc` (Q53) |
| `BLD-05` | README | Done | `README.md` (M9) | Arch and Fedora package names not checked on those systems |
| `TEST-01` | Unit tests | Done | Every area §9 lists (`docs/TESTING.md`, Automated) | — |
| `TEST-02` | Manual matrix | Partly | sway only | Hyprland, niri, Mango × orientations × monitors × scale |
| `TEST-03` | Nested development in the README | Done | `README.md`, Development | — |
| `TEST-04` | Lock screen checks | Partly | Wrong and empty password, hot-plug in, suspend, kill (M7) | Caps Lock, unplug while locked, right password (V10) |
