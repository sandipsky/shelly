# Testing

How Shelly is tested, and what has and has not been checked (`TEST-02`). Updated at every milestone.

## Automated

`meson test -C build` runs, without a display:

| Test | Covers |
|---|---|
| `unit` | Catch2 suite (`TEST-01`): config schema, validation and atomic writes; the store's live reload; glyphs; tokens and contrast; IPC parsing; the workspace model (Fixed and Dynamic, labels, states, scrolling with and without wraparound); scroll steps; clock formats and time zones; window-icon matching; the Hyprland, niri and Mango protocol models; the three IPC backends against fake compositors on real sockets, including reconnecting and time-outs. From M2: the Settings search (`SET-21`, `SET-25`), the system font's parsing and what is applied (`APP-03`, `APP-04`), the remembered window size (`SET-06`), which settings are built, forced values (`WS-13`), and how floats are written |
| `command-line` | `shelly --version`, `--check-config` with line numbers, argument errors, `msg` without a running shell |
| `link-order` | `ARCH-20`: gtk4-layer-shell before libwayland-client in the `shelly` binary |
| `config-doc-is-current` | `docs/CONFIG.md` matches the schema |

The same suite runs under AddressSanitizer and UndefinedBehaviorSanitizer (`NFR-08`):

```sh
meson setup build-asan -Db_sanitize=address,undefined -Db_lundef=false && meson test -C build-asan
```

## Manual matrix (`TEST-02`)

Hyprland, niri and Mango × horizontal and vertical bar × one and two monitors × 1× and fractional scale. Status at the end of M1:

| Compositor | Horizontal, 1 monitor, 1× | Vertical | 2 monitors | Fractional scale |
|---|---|---|---|---|
| Hyprland | **Not tested** | **Not tested** | **Not tested** | **Not tested** |
| niri | **Not tested** (scripted niri socket only, below) | **Not tested** | **Not tested** | **Not tested** |
| Mango | **Not tested** | **Not tested** | **Not tested** | **Not tested** |
| sway (generic backend, not a target) | Tested, headless | Tested, left and right | Not tested | Not tested |

None of the three target compositors runs on the development machine (WSL). This is the open exit criterion of M1 (`docs/OPEN_QUESTIONS.md`, V1).

## What was checked by hand in M1

In a headless sway session (`WLR_BACKENDS=headless`), with a virtual pointer for hover, clicks, wheel and touchpad, and screenshots with grim.

| Check | How | Result |
|---|---|---|
| Bar on the `top` layer, full width, reserving its thickness (`BAR-10`, `BAR-13`) | sway, generic backend | Pass |
| Position Top, Bottom, Left, Right, changed live (`BAR-02`, `BAR-17`) | Rewriting `config.toml` while running | Pass |
| Height, colour with automatic text colour, opacity, font size and weight, live (`BAR-01`, `BAR-03`–`BAR-06`) | Same | Pass |
| Centre lane on the midpoint; the title shrinks first on a narrow output (`BAR-11`) | 520 px wide output, long title | Pass (after D70) |
| Hover tint, tooltips (`DS-40`, `DS-41`) | Virtual pointer | Pass |
| Clock: default, two-line, bold, tooltip (`CLK-01`–`CLK-03`) | Config changes | Pass |
| Active window: icon fallback, ellipsis, tooltip, empty text, rotated title on left and right bars (`AW-01`–`AW-07`) | foot windows | Pass |
| Right click closes the active window (`AW-06`) | sway, foreign-toplevel `close` | Pass |
| Left click maximizes (`AW-06`) | — | **Not checked**: sway has no maximized state |
| Workspaces: four styles, dots, Fixed and Dynamic, urgent colour, hover colour, click, wheel, touchpad, vertical (`WS-01`–`WS-18`) | Real shell against a scripted niri socket | Pass |
| Workspaces on sway | — | Hidden, as `WGT-03` requires: sway offers no workspace protocol |
| Two monitors, hotplug (`MON-01`, `MON-02`) | — | **Not checked** |
| Fractional scale (`DS-53`) | — | **Not checked** |

## What was checked by hand in M2

In a headless sway session, with the shell running beside Settings where the check needs it, keyboard input through `wtype`, a virtual pointer that can hold a button for drags, and screenshots with grim. Config and state went to a throw-away `XDG_CONFIG_HOME` and `XDG_STATE_HOME`; GSettings to its memory or keyfile backend.

| Check | How | Result |
|---|---|---|
| Window: title bar, default and minimum size, nine sidebar entries with glyphs (`SET-01`–`SET-03`, `SET-06`) | 1280 × 800 and 720 × 480 outputs | Pass |
| Size remembered (`SET-06`) | Floating window resized to 1000 × 700, closed, opened again | Pass: `settings-window.ini`, mode 0600, same size back. Tiled and maximized not tried |
| Single instance; `shelly msg settings` focuses it (`SET-01`, `IPC-01`) | Second launch through the shell | Pass: exit 0, one window |
| Pages built from the schema, groups as D29 (`SET-04`); later pages say which milestone brings them (D86) | Every page | Pass |
| Every control writes and the bar follows (`SET-10`, `SET-36`, `CFG-06`) | Shell running; stepper (height), colour field and palette, slider (opacity 90 %), dropdown (Semibold), switch (scroll wraparound), colour dropdown, text field (tooltip format), eye (active window), segmented (position Left) | Pass: each key in `config.toml` within a second; the bar changed height, colour, weight, edge, and hid the window title |
| Slider writes while dragged, last value lands (`SET-10`, D91) | Keyboard Page Down | Pass. A pointer drag of the slider was not tried |
| Rejected value not written (D93) | Time zone `Mars/Base` | Pass: field marked, file unchanged |
| Reset button (`SET-12`) | Rows changed from their default | Shown; resetting was not clicked through by hand (the store's reset is unit-tested) |
| Shown only when, disabled with reason, forced value (`SET-11`, `WS-13`) | Type Dynamic; Show labels under Minimal | Pass: Number of workspaces hides, and its search result highlights Type; Show labels shows on, disabled, with the reason over its text and its switch |
| Height reads "Width" on a vertical bar (`BAR-01`) | Position Left | Pass |
| Shell-not-running banner (`SET-14`) | Settings with and without the shell | Pass: shown without, gone with |
| Unreadable `config.toml` (D107) | Syntax error written while Settings runs | Pass: error banner with the line; pages read-only |
| Search: results replace the list, location shown, Enter and click open the row, highlight, focus moves to it, Escape, no results (`SET-20`–`SET-24`) | Queries "work", "start", "show lab", "height", "zzz"; Ctrl+F | Pass |
| A result on a sub-page and in the widget editor (`SET-23`, `SET-34`) | "work" → Workspaces sub-page; "start" → Start lane | Pass |
| Widget editor: rows, gear on built widgets, eye, "Not available yet" (`SET-30`, `SET-31`, `SET-33`, `SET-35`, `WGT-03`) | Bar page | Pass |
| Drag within and between lanes; drop line; lifted row; empty lane takes drops; auto-scroll at the edge (`SET-32`) | Virtual pointer | Pass after D109 |
| Alt+arrows move rows (`SET-32`) | Clock with Alt+Left | Pass: moved to Start, one write |
| Sub-page breadcrumb and back (`SET-34`) | Workspaces, Active window, Clock | Pass |
| Font family: searchable, each family in its own face; family and size reach GSettings `font-name` through the shell (`APP-01`–`APP-04`, D98) | GSettings keyfile backend | Pass: `DejaVu Serif 11`, then `12`; Settings and the bar switched family |
| System font written only on change (D120) | Keyfile backend: family set by hand, first start; `gsettings set` to another font, restart; family edited while stopped, start; size edited while running | Pass: applied; left alone; applied (`DejaVu Sans 10`); applied at once (`13`) |
| Active window at least 80 px on a horizontal bar (D116) | `foot -T ab`, then Display Icon, then a left bar, with the clock right after it in Start | Pass: the clock stays in the same place for the short title and for the icon alone; no minimum on the left bar; with no window the widget takes no space |
| Size row disabled without the GSettings schema (`APP-06`) | — | **Not checked**: the schema is installed here |
| Keyboard throughout (`SET-13`) | Arrows in the sidebar, Tab into the page, Space on controls, Alt+Left back | Pass for the paths above; a full Tab walk of every page was not done |
| AddressSanitizer and UBSan on the running app (`NFR-08`) | ASan build: search, sub-pages, edits, close | Pass after D110 (it found a use-after-free in `Dropdown` and children left on custom containers) |
| 1.25×, 1.5×, 2× scale (`DS-53`) | — | **Not checked** |

## Verifying M1 on a real machine

For a Linux machine running Hyprland, niri or MangoWM. Nothing needs installing system-wide: Shelly runs from its build directory.

### 1. Dependencies

| Distribution | Command |
|---|---|
| Ubuntu 26.04, Debian testing | `sudo apt install build-essential pkg-config meson ninja-build libgtkmm-4.0-dev libgtk4-layer-shell-dev libwayland-dev wayland-protocols libtomlplusplus-dev nlohmann-json3-dev catch2 libfontconfig-dev clang-format` (the set the development machine uses) |
| Arch | `sudo pacman -S --needed base-devel meson ninja gtkmm-4.0 gtk4-layer-shell wayland wayland-protocols tomlplusplus nlohmann-json catch2 fontconfig clang` |

GTK must be 4.16 or newer, wayland-protocols 1.39 or newer. The Arch names were checked against archlinux.org on 2026-11-17: each package exists and ships the pkg-config file the build asks for (gtkmm-4.0 4.24, gtk4 4.24, gtk4-layer-shell 1.3, wayland-protocols 1.50, tomlplusplus 3.4, nlohmann-json 3.12, catch2 3.16). `clang` is only for `clang-format`.

Arch's compiler is newer than the one Shelly has been built with (GCC 15.2, gtkmm 4.20). The build treats warnings as errors, so a warning that only a newer compiler or gtkmm gives would stop it. If the build fails on a warning rather than an error, configure with `meson setup build -Dwerror=false`, and send the warning back so it can be fixed.

### 2. Build and test

```sh
meson setup build && meson compile -C build && meson test -C build
```

### 3. Run

Log in to the compositor normally, then from a terminal inside it:

```sh
meson devenv -C build ./src/shelly --verbose 2>&1 | tee shelly.log
```

Another bar (Waybar, the compositor's own) can stay running; the two stack. Stop Shelly with Ctrl+C. To try settings, edit `~/.config/shelly/config.toml` while it runs; `docs/CONFIG.md` lists every key.

The first lines of the log say which backend was chosen: `compositor: hyprland`, `niri` or `mango`. If it says `none recognised`, the compositor's environment variable did not reach the terminal.

### 4. What to check

On each compositor, top bar first, then `position = "left"`:

1. **Workspaces** (`WS-01`–`WS-18`): the indicators match the compositor; switching with a key binding updates them; clicking one switches; the wheel steps one workspace per notch and stops at the ends; the four `style` values; `type = "dynamic"`; an urgent window colours its workspace.
2. **Active window** (`AW-01`–`AW-07`): icon and title follow focus; a long title ends in `…`; **left click maximizes**, **right click closes** (`AW-06`, never tried on these compositors); no window gives an empty widget.
3. **Clock** (`CLK-01`–`CLK-03`): the time, the date tooltip, `format = "{:%H:%M:%S}"` ticking every second.
4. **Bar** (`BAR-01`–`BAR-17`): `thickness`, `color`, `background_opacity`, `font_size`, `font_weight` and `position` apply within a second, without restarting; windows do not go under the bar.
5. With two monitors: one bar each, each showing its own workspaces; unplugging and plugging back.

### 4a. Settings (M2)

With the shell running, start `meson devenv -C build ./src/shelly-settings`, or `shelly msg settings`. Change Bar › Height, Colour, Position and the widget lanes, and the bar should follow within a second. Appearance › Font family should also change the font of GTK applications.

### 5. What to send back

`shelly.log`, a screenshot of anything that looks wrong, and the compositor's version. With `--verbose`, every workspace change is logged as `workspaces: [...]` and every focus change as `active window: ...`, which is usually enough to see where the backend and the compositor disagree.

## Hardware not available

Battery, Bluetooth, a game controller, two monitors and a fingerprint reader are not available on the development machine; later milestones list what they could not test here.
