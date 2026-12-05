# Testing

How Shelly is tested, and what has and has not been checked (`TEST-02`). Updated at every milestone.

## Automated

`meson test -C build` runs, without a display:

| Test | Covers |
|---|---|
| `unit` | Catch2 suite (`TEST-01`): the idle state machine with a fake clock (timeouts per power source, screen-off and the lock 2 s later, the cancel window, power-source changes against the time already idle, controller deferral and wake, inhibits and their release, waking from sleep), what counts as controller input, the refresh rate and power profile of each power source (which display counts, its whole-hertz rates, startup on either source, plugging in and unplugging, a value chosen by hand, a display or daemon that appears later, what the machine does not offer, screens off), the sounds (where a setting's file is, WAV files of every sample format and broken ones, the size limit, which notifications are heard, which USB devices count, a hub's devices as one sound, silence around sleep and at shutdown, the startup marker), night-light schedule maths (sunrise and sunset against published times, custom times across midnight, polar day and night, the centred fade, the day-and-night rule, the linked sliders, the gamma ramp), the night-light OSD, the backends' screen-power requests; config schema, validation and atomic writes; the store's live reload; glyphs; tokens and contrast; IPC parsing; the workspace model (Fixed and Dynamic, labels, states, scrolling with and without wraparound); scroll steps; clock formats and time zones; window-icon matching; the Hyprland, niri and Mango protocol models; the three IPC backends against fake compositors on real sockets, including reconnecting and time-outs. From M2: the Settings search (`SET-21`, `SET-25`), the system font's parsing and what is applied (`APP-03`, `APP-04`), the remembered window size (`SET-06`), which settings are built, forced values (`WS-13`), and how floats are written. From M3 (`[sysmon]`, `[audio]`, `[battery]`, `[network]`, `[bluetooth]`, `[weather]`): `/proc` parsing and the CPU delta, audio glyphs and the scroll target, battery glyphs, thresholds, times, health, brightness steps and refresh-rate lists, Wi-Fi security, merging and texts, Bluetooth kinds, order, tooltips and service names, and Open-Meteo's forecast and place-search responses with unit conversion (`TEST-01`). From M4 (`[launcher]`, `[calculator]`, `[calendar]`, `[clipboard]`, `[session]`): fzy and the launcher's ranking against the parity file's 20 worked examples with and without usage, the 50-result cut, Exec preparation and terminal wrapping (the reference's own cases), the usage file; the calculator against libqalculate itself (`TEST-01`), including the switched-off `command`; the month grid, ISO weeks and the turn of the year; clipboard type choice, previews, duplicates, pins, trimming by count and bytes, and the manifest. From M5 (`[notifications]`, `[filters]`, `[toasts]`, `[osd]`): markup removal, UTF-8 cutting, timeouts, actions and urgency as the daemon cleans them; the notification filter rules (`TEST-01`: tokens, content patterns, invalid patterns, order, urgencies, read from `config.toml`); the manager with a fake clock (ids, replacement, duplicates, expiry, pause and resume, held-back closes and actions from history, replies, history rules, unread, retention, Do Not Disturb); the history file and its merge; filter tables as config members (load, write, remove, change keys); toast placement (first fit, queue, newest on edge, `max_visible`, hold, resize); OSD content and triggers (volume settle and hold-back, devices, brightness, baselines, lock keys from a fake sysfs). From M6 (`[wallpaper]`): fill modes and effects by name, the effects' random parameters, the easing, span and texture coverage on two outputs, the halving of oversized images (the reference's 16384 × 9216 example), placement for the renderer without GL, the switching rules (first wallpaper at once, a newer request replacing a decode, reversing, resuming and queueing a transition, instant changes, fading in, failed decodes), natural order, the alphabetical and random slideshow and its memory file, image files with and without sub-folders and a symlink loop, `~` expansion, monitor selectors, the remembered-wallpaper file, the interval as a duration. From M7 (`[lock]`, `[pam]`): the lock effects' random parameters and defaults, the two steps (Escape, the 30 s return, no return while a password is checked), the grace window on the boot clock, the status line's order, the session buttons, monitor selection, capture conversion (8- and 10-bit formats, padding, upside-down buffers, short strides) and orientation, fprintd's results, the marker's path, the helper's reply parsing, and `PamAuthenticator` against a fake helper that speaks the real protocol: right and wrong passwords, an empty one, a helper that crashes, answers another protocol, contradicts its exit status, says nothing, or hangs (killed after the time limit), a missing helper, and a cancelled attempt (`LOCK-21`). From M9 (`[autohide]`): auto-hide with a fake clock (Off, On, Smart, the panel hold, the reveal on a workspace switch with its debounce, a bar that stays through the debounce, mode changes), the 3 px trigger strip and the slide distance; and the contrast of an empty workspace's Minimal label (`NFR-06`) |
| `command-line` | `shelly --version`, `--check-config` with line numbers, argument errors, `msg` without a running shell |
| `link-order` | `ARCH-20`: gtk4-layer-shell before libwayland-client in the `shelly` binary |
| `config-doc-is-current` | `docs/CONFIG.md` matches the schema |

The same suite runs under AddressSanitizer and UndefinedBehaviorSanitizer (`NFR-08`):

```sh
meson setup build-asan -Db_sanitize=address,undefined -Db_lundef=false && meson test -C build-asan
```

## Manual matrix (`TEST-02`)

Hyprland, niri and Mango × horizontal and vertical bar × one and two monitors × 1× and fractional scale. Status at the end of M9:

| Compositor | Horizontal, 1 monitor, 1× | Vertical | 2 monitors | Fractional scale |
|---|---|---|---|---|
| Hyprland | **Not tested** | **Not tested** | **Not tested** | **Not tested** |
| niri | **Not tested** (scripted niri socket only, below) | **Not tested** | **Not tested** | **Not tested** |
| Mango | **Not tested** | **Not tested** | **Not tested** | **Not tested** |
| sway (generic backend, not a target) | Tested, headless | Tested, left and right | Two headless outputs (M5–M7); unplugging hangs headless sway (V9) | Tested at 1.25, 1.5 and 2 (M9, screenshots) |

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

## What was checked by hand in M3

In a headless sway session with the services faked: python-dbusmock's UPower, NetworkManager, BlueZ and power-profiles-daemon templates on a private system bus (`DBUS_SYSTEM_BUS_ADDRESS`), a real PipeWire and WirePlumber with two null devices ("Test Speakers", "Test Microphone"), and the real Open-Meteo over the network. A virtual pointer, `wtype` and grim as in M2. The scripts are described at the end of this section.

| Check | How | Result |
|---|---|---|
| CPU and RAM: glyph and percentage, live, width reserved (`CPU-01`, `RAM-01`, `SYS-01`, `SYS-02`, `DS-04`) | Shown in the End lane | Pass: values every 2 s; the neighbours did not move between 1 % and 13 % |
| Weather: glyph and temperature from Open-Meteo; a new place applies at once (`WX-01`–`WX-05`) | Berlin, then Munich picked in Settings | Pass: 5 °C, then 10 °C with the rain glyph; one request per place; cache written with mode 0600 |
| Network: glyph, label, panel near the widget, groups and order, lock marks (`NET-01`, `NET-03`) | NetworkManager mock with four access points, one active | Pass: "HomeNet" on the bar, the active network first, then "Available" in signal-level order |
| Network right click turns Wi-Fi off (D57) | Mock | Pass: `wifi-off` (the mock keeps the connection up; a real NetworkManager drops it) |
| NetworkManager restarting while the panel is open (`ARCH-13`, `NFR-04`) | Mock killed and started again with other networks | Pass: the panel showed the new instance's networks; no crash, clean under ASan |
| Audio: level and mute from PipeWire, scroll, popup with Output and Input (`AUD-01`–`AUD-03`) | PipeWire null sink | Pass: two wheel notches took 100 % to 90 %; popup rows with device names, levels and mute buttons |
| Battery: glyph, percentage, popup with the battery row and power profiles (`BAT-01`, `BAT-03`) | UPower and power-profiles-daemon mocks | Pass: 67 %, "3 h 10 min remaining", three profiles; brightness and refresh-rate rows hidden (no backlight; sway's headless output has one mode) |
| Bluetooth: glyph connected, panel groups, signal chip, actions (`BTW-01`, `BTW-02`) | BlueZ mock: a connected headset, a mouse in range | Pass: `bluetooth-connected`; "Connected" and "Available" groups |
| One panel at a time; the widget keeps its tint; a second click, Escape and a click outside close it (`DS-42`, `DS-40`) | All four popups in turn | Pass after D122 (the shield took no clicks while it drew nothing) |
| Near-widget placement, 8 px from the bar and from the screen's end (`DS-42`) | Right end of a top bar; bottom of a left bar | Pass after the far-side shadow room was capped |
| Vertical bar: numbers without the sign, `5°`, no network label (`BAR-12`, `NET-02`) | Position Left and Right | Pass |
| Settings: sub-pages for the M3 widgets, location search, credit (`WGT-05`, `WX-01`) | "Munich" typed, first result picked | Pass: ten results from Open-Meteo; one write of three keys |
| Sanitizers on the running shell (`NFR-08`) | ASan build through every popup, two position changes and a NetworkManager restart | Pass after D143 (a `Gtk-CRITICAL` on position changes, from M1) |

**Not checked:** a real NetworkManager (connecting, a wrong password, the secret agent, 802.1X), a real BlueZ (pairing and its prompts, scanning), a real battery and backlight (brightness scroll and slider, `SetBrightness`), refresh rates on a monitor with several (no compositor here offers more than one mode), power-profile switching against the real daemon, two monitors, fractional scale, and every one of the three target compositors (V1, V6). The mocks answer as their templates do, which is not always as the daemons do: NetworkManager's mock has no AgentManager and no `PrimaryConnection`; BlueZ's keeps an agent registered after its client leaves.

**How the M3 session is set up.** `dbus-daemon --session --fork --print-address` gives a private bus, exported as `DBUS_SYSTEM_BUS_ADDRESS`; `python3 -m dbusmock --system -t upower` (and `networkmanager`, `bluez5`, `upower_power_profiles_daemon`) runs each template on it, and their `org.freedesktop.DBus.Mock` (BlueZ: `org.bluez.Mock`) methods add a battery, a Wi-Fi device with access points, an adapter with devices. Inside `dbus-run-session`, `pipewire` and `wireplumber` run with `XDG_RUNTIME_DIR` set, and `pw-cli create-node adapter '{ factory.name=support.null-audio-sink … }'` makes the test devices. NetworkManager's mock needs `AddProperty` for `PrimaryConnection` and `ActiveAccessPoint`, and a hand-emitted `PropertiesChanged` for the shell to see them.

## What was checked by hand in M4

In a headless sway session (generic backend), with a private session bus, python-dbusmock's logind template on a private system bus, and `loginctl`, `systemctl` and `uwsm` replaced in `PATH` by scripts that only log (D162). Test applications were desktop files in `$XDG_DATA_HOME/applications`; clipboard traffic came from `wl-copy` and `wl-paste` inside the session. Pointer, `wtype` and grim as in M2.

| Check | How | Result |
|---|---|---|
| Launcher opens centred on the bar's output, field focused, alphabetical list, theme icons with the glyph as fallback, `NoDisplay` left out (`LCH-02`, `LCH-03`) | Launcher widget | Pass |
| Ranking while typing (`LCH-04`) | "f i" | Pass: "Foot Client" (the space matched, as in the reference) |
| Calculation as the first row; Enter copies it and closes (`LCH-05`) | `12*3.5` | Pass: `= 42`; `wl-paste` in the session gave `42` |
| Grid: five to a row, names under icons (`LCH-01`) | `[launcher] display = "grid"` while running | Pass |
| Launching detached, terminal wrapping, usage counted (`LCH-07`) | "texted" and a `Terminal=true` entry, Enter | Pass: the program in a session of its own, the terminal entry inside foot; `launcher-usage.json` mode 600 |
| Clipboard history: A, B, A gives three; image thumbnail; colour swatch; the calculator's copy listed (`CLW-01`) | `wl-copy` of text, a colour, a PNG | Pass; files 0600 in directories 0700 |
| Persistence and the start-up capture (`CLW-04`, point 14) | Shell restarted with a selection present | Pass: history back from disk, no duplicate of the current selection (after D155's fix) |
| Keep from closed apps (`CLW-03`) | `wl-copy`, then the owner killed | Pass: `wl-paste` still gave the text; no duplicate entry |
| Search, keys, delete confirmation, Enter copies and closes (`CLW-01`) | "SPACES", Down, Delete, Escape, Enter | Pass: case folded; the inline confirmation; the full text with its original spacing on the clipboard |
| History off: widget hidden, rows disabled, IPC refused (`WGT-03`, point 2) | Settings switch | Pass: "shelly: Clipboard history is off", status 1 |
| Session panel: grid and list, Lock disabled, keys (`SES-02`–`SES-07`) | Widget and IPC; Right, Down, Enter | Pass: nothing selected on opening; Lock passed over |
| Suspend through logind; Can* asked (`SES-06`) | Fake logind | Pass: `Suspend(true)`; `CanSuspend`, `CanReboot`, `CanPowerOff` on opening |
| Log out: uwsm, then the login-session commands (`SES-06`) | Fake `uwsm`, then without it | Pass: `uwsm check is-active compositor-only`, `uwsm stop`; then `systemctl --user stop graphical-session.target` |
| Calendar near the clock; Page Down keeps the day focused; week numbers live (`CLK-04`) | Clock click; `show_week_numbers` set while open | Pass: weeks 49 to 53, then 01 |
| IPC toggles open and close on the focused output (`IPC-01`, `IPC-02`) | The launcher, clipboard and session toggles of `shelly msg`, twice each | Pass, status 0 |
| Settings: Launcher, Clipboard and Session sub-pages, icon picker, action list, search into them (`LW-02`, `SES-01`, `CLW-03`, `SET-23`) | Search "launcher icon", "hidden actions", "clipboard history" | Pass after D160 (search opened the Bar page) |
| Sanitizers on the running shell (`NFR-08`) | ASan build through every panel, IPC toggles and two restarts | Pass after D163 |

**Not checked:** Hyprland, niri and Mango (log out, `focusmonitor`, the activation token giving focus, their data-control and virtual-keyboard support; V7); a real logind (Reboot and Shut down were not run, even against the fake); auto-paste reaching a real application (sway accepted the virtual keyboard; nothing was focused to receive it); the image action command; a `DBusActivatable` application; a vertical bar and two monitors for the new panels.

## What was checked by hand in M5

In a headless sway session (generic backend) on a private session bus, with PipeWire and WirePlumber (a null sink) for audio and python-dbusmock's power-profiles-daemon and BlueZ templates on a private system bus. `notify-send` is not installed there; a D-Bus client sent the same calls and printed the signals that come back (D181). Pointer, `wtype` and grim as before.

| Check | How | Result |
|---|---|---|
| Capabilities and server information (`NOT-01`) | `GetCapabilities`, `GetServerInformation` | Pass: `actions activation-token body persistence inline-reply`; `Shelly Shelly 0.1.0 1.2` |
| Urgency levels (`NOT-04`) | `-u low`, `normal`, `critical` | Pass: the critical toast's error border and still, full strip; the low toast kept out of history |
| Timeouts | `-t 2000`, `-t 0`, none | Pass: closed with reason 1 after 2 s; stays; 6 s |
| Actions by pointer, with activation token | `-A yes=Yes -A no=No --wait`, click "Yes" | Pass: `ActivationToken`, `ActionInvoked yes`, `NotificationClosed 2` |
| Inline reply | `-A inline-reply=Reply`, click, type, Enter | Pass: `NotificationReplied "on my way"`, reason 2 |
| Replacement | `-p`, then `-r <id>` | Pass: the toast changed in place, same id |
| Images | `image-path` to a PNG, `image-data` 64 × 64, a theme icon | Pass: square pictures at the slot's size (after the `Thumbnail` fix) |
| Markup | `<b>bold</b> a<br>b &amp; c <span>kept</span>` | Pass: "bold a", a line break, "b & c <span>kept</span>" |
| Hover pause, right-click dismiss | A 3 s toast hovered for 4 s; right click | Pass: still there while hovered, expired after leaving; reason 2 |
| `CloseNotification` | Live id; unknown id | Pass: reason 3, the toast leaves; `org.freedesktop.Notifications.Error.NotFound` |
| History panel (`NTW-02`) | Bell click | Pass: grouping with counts, relative times, the Reply action of a notification that expired with it, the date filter |
| Persistence (`NOT-05`) | Shell restarted | Pass: entries back; `notification_history.json` 600, `notification_history_assets/` 700 with PNGs 600 |
| Do Not Disturb (`NTW-01`) | Right click on the bell; a notification meanwhile | Pass: DND OSD; no toast; tooltip "1 new notification"; dot hidden |
| Settings applied live (`NOT-02`) | `position = "bottom_left"`, `max_visible = 2`, `newest_on_edge`, `scale = 1.25`, `border_color = "primary"` written while three toasts came | Pass: two shown, newest against the bottom edge, the third waiting |
| Config problems (`CFG-03`) | A string for `width`, 99 for `max_visible` | Pass: two "Config problem" toasts with line numbers; none again when the file was fixed |
| Two outputs (`MON-04`) | `swaymsg create_output` | Pass: the same stack on both |
| Volume OSD (`OSD-04`) | `wpctl set-volume`, `set-mute` | Pass: "35 %" with the bar; muted dims it |
| Power-profile and Bluetooth OSD | `ActiveProfile` set to `performance`; adapter `Powered` false, both from outside | Pass: "Performance"; "Bluetooth Off", dimmed |
| Filters applied live (`NOT-07`) | `[notification.filter.spam]` (no toast, no history) and a content pattern without toast, written while running | Pass: the first suppressed entirely, the second in history only, others shown |
| Settings: Notifications and OSD pages (`NOT-02`, `OSD-01`, `REF-12`) | Sidebar, scrolling; the monitor list and filter editor | Pass: the reference's groups; `outline_variant` in the colour field; the filter editor's writes checked in `config.toml` |

**Not checked:** Hyprland, niri and Mango (V8); `notify-send` itself; the brightness OSD on a real backlight; the lock-keys OSD (no keyboard LEDs in WSL; the reading is unit-tested against a fake sysfs); `follow_focused_output` with a compositor that reports focus; a vertical OSD and every position by eye; real applications as senders.

## What was checked by hand in M6

In a headless sway session (generic backend) on GLES 3.2 through Mesa's llvmpipe, one 1280 × 720 output and a second added with `swaymsg create_output`. Test wallpapers were made with gdk-pixbuf: quadrants of colour with a white marker at the top-left (so flips and crops show), a PNG, a JPEG, a WebP, a portrait JPEG, a PNG with transparent stripes, a 7680 × 4320 JPEG, one in a sub-folder, a broken PNG and a text file. Keys with `wtype`, screenshots with grim.

| Check | How | Result |
|---|---|---|
| No wallpaper chosen (`WALL-07`) | First start | Pass: the `surface` fill under the bar |
| Picker (`WPW-02`) | `shelly msg wallpaper toggle` | Pass: a 3-column grid with file names, the WebP and the transparent PNG drawn, the broken file marked; chips, Auto slideshow, the interval hidden while off; 664 px wide |
| Keyboard | Enter, Right, Down, Escape | Pass after a fix: the window's first focus went to the chips, so Enter toggled Fade (now the current tile takes focus once the grid is laid out) |
| First pick, then a transition (`WALL-05`) | Enter on a tile, then the next | Pass: the first at once; honeycomb captured half-way, right way up; the current tile ringed |
| Persistence (`WALL-08`) | Shell restarted | Pass: the chosen wallpaper 1.2 s after start, no transition; `wallpaper.json` 0600 |
| Fill modes | `fill_mode` written while showing the portrait image | Pass: crop, fit (letterboxed in the fill colour), center (1:1, middle), stretch, repeat (1:1 tiles from the top-left), span; each applied live, decoding again where the size to cover changed |
| `span` on two outputs | Second output at x = 1280 | Pass: one image across both, each its own half |
| Large image (`WALL-05`) | The 7680 × 4320 JPEG on 1280 × 720 | Pass: decoded at 1920 × 1080 |
| Broken file | The broken PNG picked by the slideshow | Pass: logged once, the current wallpaper (or the fill) stays |
| Slideshow (`WALL-02`) | 3 s and 4 s intervals, random | Pass: a start-up pick, then a change every 3–4 s, no repeats within a round |
| Pause while fullscreen | `foot` made fullscreen for 11 s, slideshow at 4 s | Pass: the watch bound only once the pause was on; no change while fullscreen; a change as soon as it left |
| Hot-plug in (`MON-01`) | `swaymsg create_output` | Pass after a fix: GDK listed the new monitor before its connector, and it got no wallpaper (D192) |
| Hot-plug out | `swaymsg output HEADLESS-2 unplug`, idle, with the picker open, mid-transition, slideshow running | Shelly stayed responsive and removed the surface whenever sway completed the unplug. **Sway itself hung in the unplug in many runs**, also with the wallpaper off; a lone animating GL client never caused it (V9, D198) |
| Backdrop (`WALL-02`) | `NIRI_SOCKET` pointing nowhere (niri backend), `[backdrop] enabled` | Pass: blurred and tinted, right way up; on sway it covers the wallpaper, as it would on niri without the layer rule |
| Settings: Wallpaper page (`WALL-04`, `REF-12`) | Sidebar | Pass: the four groups, the picker button, folder field and button, chips under their row, the per-monitor list once on |
| Sanitizers | Unit tests; the shell through picks, slideshow, fill modes, a new output and a restart; Settings opened on the page and closed | Pass: no ASan or UBSan report |

**Not checked:** Hyprland, niri and Mango (V9); a GPU (only llvmpipe); niri's overview with the backdrop rule; the Settings page's "Open picker" button by pointer (the harness had no working pointer or AT-SPI; its command was run directly); fractional scaling; GTK's animations switched off; the GL-less fallback (GL worked everywhere here); a lost GL context.

## What was checked by hand in M7

In a headless sway 1.11 session (generic backend) on GLES 3.2 through llvmpipe, `GSK_RENDERER=cairo`, one 1280 × 720 output and a second added with `swaymsg create_output`; a striped test wallpaper; python-dbusmock's logind on a private system bus with session `c1`; logging stand-ins for `systemctl`, `loginctl` and the power commands first on `PATH`. Unless noted, the shell ran as a copy with a fake PAM helper beside it that accepts the password "right" (D218). Keys with `wtype`, screenshots with grim.

| Check | How | Result |
|---|---|---|
| Lock through IPC (`LOCK-09`) | `shelly msg lock` | Pass: exit 0; the marker in `$XDG_RUNTIME_DIR`; a second `msg lock` while locked: exit 0, nothing more |
| Transition (`LOCK-07`) | Frames every 250 ms after locking and unlocking | Pass: desktop captured on every output (the log names the effect: diamond, disc, melt, zoom, crt, golden, fade seen); the capture over the lock screen, opening as a mask, and closing back at unlock; the GL cover composites with alpha over GTK's widgets |
| Cover (`LOCK-01`) | After the transition | Pass: the blurred, tinted wallpaper, the clock at display size, "Thursday, November 19"; no user information |
| Lifting the cover (`LOCK-03`) | Key "a" | Pass: Sign-in with one character in the field |
| Sign-in (`LOCK-02`, `LOCK-05`) | — | Pass: the user glyph in a circle (no AccountsService, no `~/.face`), the login name (empty GECOS), the field, "Type your password and press Enter.", Log out, Suspend, Reboot and a destructive Shut down |
| Wrong password (`LOCK-06`) | "wrong" Enter | Pass: the field shakes and empties, "Authentication failure" in the error colour, the field keeps focus |
| Real PAM, wrong password | The real shell and `shelly-pam-helper`, "wrong-password" | Pass: "Authenticating…" with the field disabled for pam_unix's 2 s delay, then "Authentication failure"; auth.log shows `pam_unix(shelly:auth)` from `shelly-pam-helper` (no `/etc/pam.d/shelly` was installed, so PAM used `other`) |
| Empty password | Enter on an empty field | Pass: nothing happens (`allow_empty_password` off) |
| Escape (`LOCK-04`) | "abc" Escape, then Escape | Pass: "Password cleared", then the Cover |
| 30 s without input (`LOCK-04`) | Space, then 31 s | Pass: back on the Cover |
| Right password | "right" Enter | Pass: the unlock animation, then the desktop; the marker removed |
| Killed while locked (`LOCK-22`) | SIGKILL to the shell | Pass: sway keeps the session locked (its red screen); the shell started again locks at once, without a transition, before any bar; after the unlock the bar and wallpaper appear (after a fix, D200) |
| Hot-plug while locked (`MON-01`) | `swaymsg create_output` | Pass: a lock window on the new output (after a fix, its connector name followed); its bar and wallpaper appear after the unlock (D200) |
| Two outputs | Typing on one | Pass: the other mirrors the step and the number of characters |
| Toasts while locked (`LOCK-24`) | A notification sent while locked, 20 s timeout | Pass: no toast while locked; after the unlock the toast shows, the bell has its unread dot |
| Panels while locked (`LOCK-24`) | `shelly msg launcher toggle`, `session toggle` | Pass: exit 1, "The session is locked" |
| logind (`LOCK-07`, `LOCK-09`) | `Session.Lock`, then `Session.Unlock` on the mock | Pass: locks and unlocks; `LockedHint` true, then false |
| Lock before sleep | The mock's `ListInhibitors` around `PrepareForSleep(true)` and `(false)` | Pass: a `sleep`/`delay` inhibitor from "Shelly" at start; the lock at `true`; released once the lock was painted; taken again at `false`; with the session already locked, released at once |
| Suspend with lock first (`PWR-12`) | Session panel: Right ×3, Enter | Pass: the lock, then logind's `Suspend(true)` on the mock once shown |
| Grace period | `grace_period_seconds = 5`; a key 2.5 s after locking; another lock, a key after 7 s | Pass: unlocked without a password the first time; the password asked the second |
| Lock screen off | `enabled = false` | Pass: `shelly msg lock` exits 1 with "Locking is not available: The lock screen is turned off"; Lock leaves the session panel and comes back when on |
| Settings: Lock Screen page (`REF-12`) | Ctrl+F "lock screen", Enter | Pass: the four groups, the monitor list with both outputs, every key found by search |
| Sanitizers (`NFR-08`) | Unit tests; the shell through a lock, an empty Enter, a wrong and a right password, logind's Lock, a new output while locked, SIGKILL and the relock; Settings opened on the Lock Screen page | Pass: no ASan or UBSan report; neither typed password appears in the shell's `--verbose` log (`LOCK-23`) |

**Not checked:** Caps Lock (the virtual keyboards here press it without locking the modifier); a monitor unplugged while locked (V9); the right password with real PAM; AccountsService, `~/.face` and a GECOS name; a fingerprint reader; Hyprland, niri and Mango; a GPU; GTK's animations off; the GL-less fallback; a compositor without the protocols; right click and long press on the field (no pointer). V10 in `docs/OPEN_QUESTIONS.md`.

## What was checked by hand in M8

In a headless sway 1.11 session (generic backend: ext-idle-notify-v1, wlr-output-power-management and wlr-gamma-control are offered), `GSK_RENDERER=cairo`, one 1280 × 720 output, timeouts of 1 to 3 minutes; python-dbusmock's logind and UPower on a private system bus; logging stand-ins for `systemctl`, `loginctl` and the power commands first on `PATH`; the shell as a copy with the fake PAM helper (D218). ScreenSaver clients were a small dbus-python script. Game controllers were **virtual pads made through uinput** (buttons, two sticks of −32768 to 32767 with `flat` 128, a hat), created by a root helper; udev tagged them `ID_INPUT_JOYSTICK=1`. Keys with `wtype`; screen power read from `swaymsg -t get_outputs`. The scripts are in the session scratchpad (`m8/scenario_*.sh`).

| Check | How | Result |
|---|---|---|
| Screen off (`PWR-11`) | Plugged in 60 s, no input | Pass: "screens off" at 60 s; sway reports `power: false` |
| Lock after screen-off (`PWR-17`) | — | Pass: locked 2 s after the screens went off, no transition; a key turns them on (`power: true`) over the lock screen's cover |
| Cancel window (`PWR-17`) | A key just after "screens off" | Pass: screens on; no lock in the following 5 s |
| Suspend (`PWR-12`) | Plugged in suspend 180 s | Pass: at 180 s, with the session already locked by the screen-off, logind's `Suspend(true)` on the mock |
| Waking (idle point 10) | `PrepareForSleep(true)`, then `(false)` on the mock, screens off | Pass: "back from sleep", screens on |
| ScreenSaver inhibit (`PWR-10`) | A client inhibits for 90 s with 60 s screen-off | Pass: nothing while held; the release restarts the countdown, screens off exactly 60 s after it |
| Inhibit renewal | Uninhibit and inhibit again within 0.4 s | Pass: "renewed within a second"; one release, at the end |
| A client that leaves the bus | Inhibit, exit without uninhibiting | Pass: "cleared 1 inhibit(s) of :1.7, which left the bus" |
| logind idle block | `BlockInhibited` set to `sleep:idle`, then `sleep` on the mock | Pass: held, then released |
| Power source (`PWR-13`) | Battery 60 s, mains 120 s; a battery appears; `OnBattery` true after 72 s idle | Pass: the On battery pair registered once the battery appeared; screens off at the unplug; plugging in again kept them off until a key (D220) |
| No battery (`PWR-14`) | Power page with only AC on the mock, then a battery added | Pass: the On battery rows disabled with "this machine has no battery. The Plugged in times always apply."; enabled when the battery appears; the bar's Battery widget shows 50 % |
| Unreadable controller (`PWR-24`) | A pad node `root:input 0660` | Pass: one warning, "cannot read the game controller /dev/input/event0 (Permission denied)…", the shell carries on |
| Hot-plug (`PWR-21`) | A second pad plugged in while running | Pass: "game controller /dev/input/event1: Shelly Test Pad"; unplugging it: "removed" |
| Controller holds idle back (`PWR-20`, `PWR-23`) | A button, a stick, the hat and a button 20 s apart, no keyboard | Pass: no screen-off while in use; off 60 s after the last pad input (140 s after the last key) |
| Controller wakes the screens (`PWR-23`) | A button while off and locked | Pass: screens on |
| Drift (`PWR-22`) | Stick wobbling between −1500 and 2000 three times, 15 s apart | Pass: ignored; screens off 61 s after the last real input |
| Night light on, forced (`NL-01`, `NL-02`) | `enabled` and `force` on | Pass: 4000 K at once; the OSD "Always On" with `moon-stars` |
| Fade (`NL-10`) | Custom times with night starting this minute | Pass: 5222 K "fading" (the middle of the fade is 5250 K); the OSD "Running" |
| Off (`NL-10`) | `enabled` off | Pass: "night light off", gamma released |
| No schedule (`NL-11`) | No place, Sunrise and sunset | Pass: logged once; the page shows "No location" with "Choose location" |
| Settings pages (`SET-03`, `SET-21`) | Ctrl+F "night temperature", "suspend after" | Pass: Night Light page in two groups, rows under the switch disabled while off; Power page in two groups |
| Schedule line (`NL-11`) | Berlin as the weather place, Sunrise and sunset | Pass: "Today in Berlin", "Sunrise 03:34, sunset 12:10": Berlin's 07:34 and 16:10 CET in the machine's own zone (America/São Paulo), as night light uses them |
| Linked sliders (`NL-04`) | Day 4500, night 4000; the night slider seven steps up by keyboard | Pass: night 4700 pushed day to 4800, both written to the file |
| Sanitizers (`NFR-08`) | Unit tests; the shell through screen-off, the lock, a wake, an inhibit and night light forced; Settings on the Night Light page with the sliders moved | Pass: no ASan or UBSan report |

**Not checked here:** a real game controller (V11); colours actually changing — headless sway offers wlr-gamma-control but refuses every ramp, as its outputs have no gamma table, so the gamma path was followed to the compositor's `failed` and no further; Wayland idle inhibitors (honoured by the compositor itself); Hyprland, niri and Mango and their screen-power commands; a real logind suspend; a real battery.

## What was checked by hand in M9

In a headless sway 1.11 session (generic backend), `GSK_RENDERER=cairo`, one 1280 × 720 output (and 1600 × 900, 1920 × 1080 and 2560 × 1440 for the scales), python-dbusmock's logind, UPower (with a battery), NetworkManager, BlueZ and power-profiles-daemon on a private system bus, PipeWire with a null sink where audio mattered, a persistent virtual pointer (`vptr2`) and `wtype`. Smart auto-hide was checked against a **scripted niri socket** (`fake_niri.py`: a snapshot of two workspaces, then events written to a fifo) with the real shell, since sway reports no workspaces. The scripts are described at the end of this section.

| Check | How | Result |
|---|---|---|
| Auto-hide On (`BAR-14`): starts hidden, reserves nothing | `autohide = "on"`, pointer away | Pass: nothing drawn; usable area 0 0 1280 720 |
| Reveal at the edge, hide on leave (`BAR-14`) | Pointer to y = 0, then away | Pass: "revealed" at once, "hidden" on leave |
| Only the strip reveals (D236) | Pointer to y = 20 while hidden, then y = 1 | Pass: nothing at 20; revealed at 1 |
| A panel keeps the bar up; its band stays usable (`DS-42`, D239) | Click the clock, pointer into the calendar; then a click on the session glyph while it is open | Pass: no hide while the calendar is open; the calendar 8 px below the bar; the click on the bar opened the session panel; the scrim leaves the bar alone |
| Panel closed, pointer away: hidden | Escape | Pass |
| Off reserves again, in place (`BAR-13`, `BAR-17`) | `autohide = "off"` | Pass: usable area 0 34 1280 686, no new surface |
| Vertical (`BAR-12`) | `position = "left"`, On | Pass: reveals at x = 0, hides at x = 640 |
| Smart on an empty workspace (`BAR-15`) | Scripted niri, no windows | Pass: shown, no space reserved |
| A window opens: hidden | `WindowOpenedOrChanged` on workspace 1 | Pass |
| Overview (`BAR-15`) | `OverviewOpenedOrClosed` true, then false | Pass: revealed, then hidden |
| Switching workspaces | To the empty workspace 2, back to 1 | Pass: shown at once on 2; back on 1 it stays up for the reveal (no hide within 0.4 s), then hides |
| Window closed: pinned again | `WindowClosed` | Pass: revealed |
| On: reveal on a workspace switch | `WorkspaceActivated` | Pass: revealed, then hidden |
| The niri socket goes away and comes back (`ARCH-13`) | Fake killed, started again | Pass: the shell reconnected (a second event stream) |
| Bar tooltips on the inward side (`DS-41`, D240) | Clock and Session on a top, bottom, left and right bar | Pass after D240: below, above, right and left of the bar, 4 px off, slid to stay on screen; nothing at 200 ms, shown by 1.1 s; moving to the next widget shows its tooltip within 150 ms. Before: on a left bar the tooltip ran off the screen's left edge |
| Visual review (`DS-53`) at 1×, 1.25×, 1.5×, 2× | Bar (top and left), its tooltip, calendar, battery and notification popups, launcher, clipboard, session, wallpaper picker, Settings, lock screen | Pass: sharp at every scale, popups 8 px from the bar, nothing clipped or shifted; long window titles end in `…` (horizontal) and run rotated (vertical). Settings tiled at 620 px by sway is cut at its 720 px minimum (sway ignores the minimum; not Shelly's) |
| Lock screen | `shelly msg lock`, frames every 0.5 s, a key | Pass: transition, Cover with clock and date, Sign-in with the user glyph, name, field and session buttons. (The scale runs caught it mid-transition, black, while the machine was compiling) |
| Theme and user CSS (`ARCH-26`, D247) | `GTK_THEME=HighContrastInverse` and a `gtk.css` with `* { color: red; background-color: yellow; border: 3px solid lime }` | **Fail before D247**: the bar, popups and Settings took the yellow, lime and red. Pass after D247: identical to a clean run |
| Startup (`NFR-03`, D244, D245) | Six starts, "first bar on screen" | 141–256 ms before D245 (the wallpaper's GL set-up ran first; several seconds under load); 54–73 ms after; 62–84 ms with D247's theme replay |
| Idle wake-ups (`NFR-02`) | Context switches of every thread over 90 s, idle | 3.3/s with the defaults, almost all the lock-keys OSD's 1 s LED poll and its worker (Q40); 0.24/s with that kind off (the clock and, before D246, the PipeWire retry); hidden CPU, RAM and Clock add nothing (D243) |
| Peers stop and return (`NFR-04`, `ARCH-13`) | ASan build; UPower, NetworkManager, BlueZ, power-profiles-daemon and logind killed and started again, PipeWire and WirePlumber too, the niri socket | Pass: the shell stayed up with no sanitizer report; the battery fell back to the mains glyph and returned at 40 %, the network glyph followed NetworkManager, Bluetooth appeared with its adapter, audio hid and came back; the lock screen without AccountsService showed the login name |
| Keyboard in the bar's popups (`NFR-06`) | Battery popup: Tab, Tab, Space; calendar: Page Down; Escape in each | Pass for operation: Tab walks the profile buttons (the `--verbose` focus log), Space picks Power Saver, Page Down turns the month, Escape closes |
| Focus rings (`DS-22`) | Tab in the battery popup, the calendar, Settings and the gallery | **Not seen.** GTK reports the focused control with `:focus` and `:focus-visible` (its CSS node, logged), the stylesheet has a ring for it, and rings forced in the gallery draw; but no ring appeared on screen after Tab, in panels or in Settings, also after a repaint. In Settings, Tab moved the sidebar's selection instead of entering the page, unlike M2. Not resolved here (V12) |
| Install (`BLD-04`) | `meson install --destdir` | Pass: `bin/shelly`, `bin/shelly-settings`, `libexec/shelly-pam-helper` (links libpam and the C++ runtime only), `share/shelly/{css,fonts,icons}`, the desktop entry and icon, `etc/pam.d/shelly` |
| Sanitizers (`NFR-08`) | Unit tests; the shell through the robustness run and a lock | Pass: no ASan or UBSan report |

**Not checked here:** Hyprland, niri and Mango themselves (auto-hide, Smart's window counting, the overview); a screen reader (no AT-SPI here; accessible names were checked in code, D241); focus rings by keyboard (V12); a real display at fractional scale; a GPU.

**How the M9 session is set up.** `session.sh OUT BUILD` runs `dbus-run-session`, a headless sway, the shell (unless `OUT/no-autostart`), and `vptr2` reading a fifo, then loops on `OUT/cmd.fifo` (`shot`, `run`, `bg`, `ptr`, `restart`, `kill`, `start`, `quit`); `lib.sh` adds `wait_for`, `absent`, `key` (wtype with a throw-away first key), `cfg` (rewrites `config.toml`), `usable` (sway's workspace rectangle). `sysbus.sh` starts the dbusmock templates and writes each pid, so a scenario can kill and restart one. `fake_niri.py SOCKET FIFO OUTPUT` answers niri's IPC. Idle wake-ups are the sum over `/proc/PID/task/*/status` of voluntary and involuntary context switches.

## What was checked for the power source values (2026-11-29)

`PWR-05` to `PWR-08` and `PWR-30` to `PWR-38`, on the owner's laptop: Arch Linux, GCC 16.2, Hyprland, `eDP-1` at 1920 × 1080 with 144 and 60 Hz modes, UPower with a battery on mains power, power-profiles-daemon 0.30 with three profiles. The installed shell was running in that session, so no power profile was switched, and the display mode only once, for the last row.

| Check | How | Result |
|---|---|---|
| The rules (`PWR-30`–`PWR-38`) | `tests/test_power_mode.cpp`: 13 cases on `power_mode::Machine`, `rates()` and `is_builtin()` | Pass |
| The settings (`PWR-05`–`PWR-08`) | Schema tests: defaults, any rate from 1 to 1000 or 0, the four profile values; `docs/CONFIG.md` regenerated | Pass |
| What Settings reads from the machine (`PWR-32`) | A read-only program linked against the build, with the Settings' own `WidgetAvailability` on the session's Wayland connection and system bus | Before the first answers: no row called unavailable. After them: rates 60 Hz and 144 Hz (current), profiles Power Saver, Balanced, Performance; UPower settled, on mains power, battery present; all four rows available |
| What the machine would switch (`PWR-30`, `PWR-33`) | The same program fed the real panel and profiles to `power_mode::Machine` with 60 Hz and Power Saver on battery, 144 Hz and Performance on mains; printed, not carried out | Starting on mains (144 Hz, Power Saver active): profile to Performance, rate untouched. Starting on battery: the 60 Hz mode, profile untouched |
| The Power page | `shelly-settings` from the build tree on GTK's Broadway backend inside `dbus-run-session`, a scratch config, screenshots through a headless browser | Refresh rate and Power profile rows in both groups, "Don't change" selected; the profile list shows the machine's three profiles; choosing Power Saver wrote `power_profile = 'power-saver'` under `[power.battery]` and showed the reset button; a `refresh_rate = 60` from the file shows as "60 Hz" |
| The output list after a mode change (`BAT-03` row 4, D275) | A program linked against the build: `OutputManagement` on the session's Wayland connection, verbose, asking for the panel's other rate and, 3 s later, for the first again | Pass on Hyprland 0.57.2: `done` once as `apply` was received, the list unchanged; 1.25 s later the list at 60 Hz, then "reported a change without its done"; the same on the way back to 144 Hz; `hyprctl monitors` at 144 Hz afterwards. Before D275 the list never left 144 Hz, which is the Battery popup selecting the old rate when reopened |
| A charger pulled and put back within that time (D276) | `tests/test_power_mode.cpp`: the source flips three times before the panel reports | Pass: each flip asks for the rate of its source |
| Sanitizers (`NFR-08`) | The unit tests; `shelly-settings` on Broadway through the Power page, both new dropdowns opened and a value chosen in each | Pass: no ASan or UBSan report. The sanitizer tree needed `-Dwerror=false` with GCC 16.2 (T5) |

**Not checked here:** the Battery popup itself after D275 (the installed shell was the old build; only the list it reads was checked); everything that needs the charger (V13): plugging in and unplugging, starting on each source, the wait while the screens are off, a lid that turns the panel off; niri, Mango and any compositor other than this Hyprland; the Refresh rate list on screen (Broadway is not Wayland, so there it holds only "Don't change" and the stored rate; the rates were read by the program above); the rows' disabled states on a machine without a built-in display, with a single rate, or without power-profiles-daemon. The steps for the owner are in "Verifying on a real machine", 4g.7.

## What was checked for the sounds (2026-11-30)

`SND-01` to `SND-17`, on the owner's laptop (Arch Linux, PipeWire 1.6.12, WirePlumber 0.5.19), **without a sound being heard**: everything that plays ran against a private PipeWire and WirePlumber (profile `policy`, so no hardware) whose only output is a null sink, in a directory of its own (`PIPEWIRE_RUNTIME_DIR`), on a private session bus. `pw-record` recorded what reached the sink, and a script looked for each source file in the recording and compared it sample for sample.

| Check | How | Result |
|---|---|---|
| The rules (`SND-10` to `SND-16`) | `tests/test_sound.cpp`: 12 cases; the schema tests for the page and the defaults | Pass |
| The player (`SND-11`, `SND-12`) | A program playing the owner's three files one after the other through `SoundPlayer`, then `README.md`, then one file twice at once | Pass: each played for its length (1326, 683 and 875 ms for files of 1291, 651 and 841 ms); the recording holds all of them with a largest difference of 0; `README.md` "not a WAV file"; the second of two requests skipped |
| Startup (`SND-13`) | The service with the peers it has in the shell, a scratch config with a startup sound, a scratch runtime directory | Pass: the sound at the first start, and `shelly-started-7` written; a second start in the same session silent |
| Notification (`SND-16`) | `Notify` over D-Bus to the service's own notification daemon, once plainly and once with `suppress-sound` | Pass: the first is in the recording, the second is not |
| Shutdown (`SND-14`) | A stand-in for logind on a private "system" bus that hands out inhibitor descriptors, says when each is closed, and emits `PrepareForShutdown(true)` | Pass: `Inhibit(shutdown, Shelly, "Play the shutdown sound", delay)` at start; the sound at the signal; the descriptor closed 0.87 s later (a file of 0.84 s) |
| What the recording holds | The three sounds in the order startup, notification, shutdown | Pass: each with a largest difference of 0, and no other audible sample |
| USB (`SND-15`) | The service's watcher on the real udev, read-only; `/sys/bus/usb/devices/*/removable` by hand | The watcher counts 5 devices plugged in: the hub (`removable`) and the four behind it (`unknown`); not the webcam and the Bluetooth adapter (`fixed`) nor the two root hubs. No plug event was produced |
| The Sounds page (`SND-10`, `SND-11`) | `shelly-settings` on GTK's Broadway backend, screenshots and input through a headless browser, the private PipeWire for the play buttons | Pass: the page between OSD and Power, five rows with field, play and browse; "No sound" for startup and shutdown; `/etc/hostname` entered: the field marked, "Not a WAV file.", nothing stored; `usb_remove.wav` entered: stored as `startup = 'usb_remove.wav'`, reset button shown; the play buttons of two rows: both sounds in the recording, largest difference 0 |
| No PipeWire (`SND-17`) | The player with an empty directory as `PIPEWIRE_RUNTIME_DIR` | Pass: "PipeWire is not running", the caller told so after 4 ms, nothing else happens |
| Sanitizers (`NFR-08`) | The unit tests; the player, the service (startup, both notifications, shutdown, a second start) and `shelly-settings` through the Sounds page, built with ASan and UBSan and run as above | Pass: no report, the same recordings. The sanitizer tree again needed `-Dwerror=false` (T5) |

**Not checked here** (V14): real speakers; a USB device really plugged in or pulled out; a real power-off or restart, where the question is whether the sound is out before the session ends; a real login, where PipeWire may come up after the shell (the retry of `SND-13` never had to run); the browse button's file dialog; the rows' disabled state without PipeWire.

## What was checked for the CPU, RAM, GPU and Disk widgets (2026-12-04)

`CPU-02`, `RAM-02`, `GPU-01` to `GPU-13`, `DISK-01` to `DISK-10` and `SYS-03` to `SYS-07`, on the owner's laptop: Arch Linux, Linux 7.3.6, GCC 16.2, Hyprland 0.57.2 on the Intel card at 144 Hz; Intel UHD Graphics (`0000:00:02.0`, `i915`, `card1`), NVIDIA GTX 1650 Ti (`0000:01:00.0`, NVIDIA's open kernel module 620.73, `card0`, runtime D3 "Not supported"); `coretemp` as `hwmon6`; root on ext4, 233 GiB. The installed shell was running in that session and was left alone: **no bar was started, so the widgets themselves were not seen.**

| Check | How | Result |
|---|---|---|
| The GPU rules (`GPU-03`, `GPU-06`, `GPU-10` to `GPU-12`) | `tests/test_gpu.cpp`, 14 cases: a card from its `uevent`, integrated or discrete, the card chosen, engine time from i915's and xe's fdinfo, usage from two samples (several clients, a new client, a client gone, two engines of a kind, a counter that went back), when a card that may sleep is read, the tooltip | Pass |
| Where the figures are on a machine (`SYS-05`, `GPU-11`, `GPU-13`) | The same file, against made-up `/sys` trees: an Intel and NVIDIA laptop, an AMD APU with a Radeon card, an Arc card, `nouveau`, a virtual machine; and made-up `/proc` trees: a descriptor shared by two processes, another card's clients, a descriptor closed or reused, a program started later, a kernel that tells no engine time | Pass |
| CPU temperature, amounts, tooltips (`SYS-04`, `SYS-05`, `SYS-06`) | `tests/test_status_widgets.cpp`: millidegrees, the sensor chosen on Intel, AMD and ARM machines and where there is none, "48 °C", "48°", "6.2 GiB" | Pass |
| The disk's figures (`DISK-02`, `DISK-10`, `SYS-04`) | `tests/test_status_widgets.cpp`: bytes from block counts, the percentage with blocks kept back for root, a full disk, counts that contradict each other; "74.1 GiB", "118 GiB", "1.5 TiB", "512 MiB"; the tooltip; the tint's thresholds. `tests/test_gpu.cpp`: `read_disk()` on a real directory and on a path that is not there | Pass |
| The settings (`CPU-02`, `RAM-02`, `GPU-01` to `GPU-03`, `DISK-01`, `DISK-02`) and old files (D289, D291) | Schema and load tests: seventeen widgets, the four Value rows shown only with Show value on, defaults, Appendix B; a file without `gpu` and `disk` in its lanes gets them after RAM with no problem reported, and Disk follows a GPU that was moved; `docs/CONFIG.md` regenerated | Pass |
| The icon font (`DS-30`, `DS-31`, D284) | A script over the old and the new `assets/tabler.ttf` | All 5958 codepoints of the old font map to the same glyph index and render to the same pixels; `GSUB`, `OS/2` and `name` are the same bytes; `glyf`, `loca` and `hmtx` start with the old tables; the two new names resolve at build time |
| The system monitor on this machine (`SYS-05`, `GPU-10`, `GPU-11`) | A program linked against the build's `SystemMonitor`, watching CPU, RAM and GPU for 14 s, once for each card and once switching cards half way | The probe: `hwmon6/temp1_input` for the CPU; `0000:00:02.0` integrated, `0000:01:00.0` discrete. Figures: "CPU 3 %, 41 °C", "RAM 6.4 of 15.4 GiB (41 %)", "Discrete GPU 0 %, 37 °C" (NVML), "Integrated GPU 3 %, 41 °C"; the switch of cards took effect at the next sample |
| The root partition against `df` (`DISK-10`, D299) | The same program, watching the disk too; `df -B1 /` beside it | "Disk 73.9 of 233 GiB (33 %)" and "73.9 GiB". `df`: size 250375106560 (233.2 GiB), used 79330074624 (73.9 GiB), available 158252142592, "34%": 33.4 % rounded up, where Shelly rounds to the nearest (Q79) |
| The Intel figure against a second reading (`GPU-11`, D293) | A script that sums the same per-client counters on its own, run at the same time as the program above; and the driver's idle counter beside both | The script 2.4 to 3.0 %, the monitor 2 to 3 %; the idle counter said the card was powered up 66 % of the time. One walk of `/proc` took the script 10 ms (284 processes, 3519 descriptors, 16 clients of the card) |
| The widget sub-pages (`SET-34`, `CPU-02`, `GPU-01` to `GPU-03`) | `shelly-settings` from the build tree on GTK's Broadway backend inside `dbus-run-session`, a scratch config, screenshots and clicks through a headless browser | Search for "graphics" lists Graphics card, Value and Show value under Bar › Widgets › GPU; the sub-page shows the three rows, all enabled on this machine; choosing Integrated and Temperature wrote `device = 'integrated'` and `value = 'temperature'` under `[widget.gpu]`; Show value off hides the Value row; the CPU sub-page has Show value and Value |
| The Disk sub-page (`DISK-01`, `DISK-02`) | The same Settings, with a config whose lanes name neither `gpu` nor `disk` | Search for "partition" lists Value and Show value under Bar › Widgets › Disk; the sub-page shows the two rows; choosing Amount wrote `value = 'used'` under `[widget.disk]`; in the widget editor GPU and Disk stand after RAM, and nothing was reported |
| The glyphs (`SYS-07`) | The widget editor on the same Settings | CPU a chip, RAM a memory module, GPU a graphics card, Disk the storage drum, at the size of the other rows' glyphs |
| The disabled rows (`SET-15`, `SYS-06`, `GPU-04`, `GPU-05`) | The same Settings started inside `bwrap` with `/sys/class/drm` reduced to the Intel card and `/sys/class/hwmon` and `/sys/class/thermal` empty; the config asking for the discrete card and for temperatures | Graphics card disabled, showing Integrated: "Not available: this machine does not have both an integrated and a discrete graphics card."; GPU ▸ Value disabled, showing Usage: "Not available: this graphics card reports only its usage."; CPU ▸ Value disabled, showing Usage: "Not available: no CPU temperature sensor was found." The file was not changed |
| Sanitizers (`NFR-08`) | The unit tests; the system-monitor program above, with a switch of cards and the disk watched; `shelly-settings` on Broadway through the GPU sub-page, every control used once (before the Disk widget was added; the Disk sub-page was seen with the plain build only), built with ASan and UBSan | Pass: no report. The sanitizer tree again needed `-Dwerror=false` with GCC 16.2 (T5) |

**Not checked here** (V15): the widgets on a bar: their glyphs at bar size, the click and what it writes, the tooltips, the tint, the label on a vertical bar; the shell's own start with a GPU widget shown; an AMD card, an Arc card under `xe`, `nouveau`; a discrete card that powers down (the 30-second rule, "asleep", closing the NVML session); a machine with one card or no sensor, other than by hiding this machine's; a kernel that tells no engine time; a root filesystem other than ext4 (btrfs, a network, a read-only image), and a disk full enough to tint; niri and Mango, which the feature does not depend on.

## What was checked for the calendar and Bikram Sambat (2026-12-05)

`CLK-05` to `CLK-07`, D309 to D311, on the owner's laptop (Arch Linux, GCC 16.2). The real `CalendarPopup` was built from the build tree into a small program that opens it in a window of its own on GTK's Broadway backend with the shell's stylesheet; screenshots and clicks went through a headless browser. Today was Saturday 5 December 2026, 19 Mangsir 2083. **No bar was started: the popup was not opened from the clock.**

| Check | How | Result |
|---|---|---|
| Conversion and the table (`CLK-07`, D310) | `tests/test_bikram_sambat.cpp`: fixed points from outside the table (the epoch, medic/bikram-sambat's documented example, 1 Baisakh 2083, the 1st of each month of 2084, 2085 and 2087 from englishtonepali.com's calendars); every day from 14 April 1943 to 13 April 2034 both ways; no date outside; every year 365 or 366 days, every month 29 to 32 | Pass: 102,183 assertions |
| The table against its sources (D310) | A script comparing the table row by row with nepali-datetime, py-nepali and medic/bikram-sambat | The same as D310 says: one row in dispute to 2083 (2062), py-nepali's repeating rows from 2084, 2087 in dispute between the other two |
| The grid (`CLK-07`) | The same file: Mangsir 2083 on a Sunday-first week, consecutive cells in both calendars, the same ISO weeks as the AD grid, the first and last months that can be drawn | Pass |
| Opening in BS (`CLK-05`, `CLK-07`) | `[widget.clock] calendar = "bs"` | "Mangsir 2083" over "November – December 2026"; each day with its AD day under it; 19 Mangsir with 5 under it selected; Kartik 29 and 30 before the 1st, Poush after the 29th |
| Opening in AD (`CLK-05`) | No `[widget.clock]` table | "December 2026" over "Mangsir – Poush 2083"; 5 selected; the switch on AD |
| Selecting and switching (`CLK-06`, D311) | Click on 14 Mangsir, then AD, then Next | 14 Mangsir selected, today tinted; AD shows "November 2026" with 30 November selected; Next shows December 2026 with 5 tinted |
| Week numbers (`CLK-04`) | `show_week_numbers = true`, both calendars | Weeks beside each row, the same for the same rows in AD and BS |
| The setting (`CLK-05`, `SET-21`) | `shelly-settings` on Broadway, search "bikram", then AD | Calendar under Bar › Widgets › Clock, in the Popup group under Week numbers, AD and BS as a segmented control; AD wrote `calendar = 'ad'` under `[widget.clock]` |
| Closing (D110) | Each popup destroyed after its screenshots | No GTK warning from the popup |
| Sanitizers (`NFR-08`) | The calendar and Bikram Sambat unit tests built with ASan and UBSan (`-Dwerror=false` with GCC 16.2, T5) | Pass: no report. The popup itself was not run under them |

**Not checked here** (V16): the popup from a bar, on any compositor; the keyboard and the wheel on a BS page; midnight with the popup open; the stops at Jestha 2000 and Chaitra 2090 on screen (the unit tests cover them); a locale whose week starts on Monday.

## Verifying on a real machine

For a Linux machine running Hyprland, niri or MangoWM. Nothing needs installing system-wide: Shelly runs from its build directory.

### 1. Dependencies

The complete list, per distribution, is in `README.md` ("Dependencies"); it has grown with every milestone since this section was first written. GTK must be 4.16 or newer, wayland-protocols 1.39 or newer. The Ubuntu names are the ones the development machine uses. The M1 Arch names were checked against archlinux.org on 2026-11-17 (gtkmm-4.0 4.24, gtk4 4.24, gtk4-layer-shell 1.3, wayland-protocols 1.50, tomlplusplus 3.4, nlohmann-json 3.12, catch2 3.16); the later ones and the Fedora names were not checked on those systems.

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

### 4b. Status widgets (M3)

Show CPU, RAM and Weather (Settings › Bar › Widgets, the eyes), choose a place on the Weather sub-page, then:

1. **Network** (`NET-01`–`NET-05`): the glyph follows the connection; left click opens the Wi-Fi panel; join a network with a password, type a wrong one once; forget it; right click turns Wi-Fi off and on.
2. **Audio** (`AUD-01`–`AUD-04`): the wheel changes the volume a notch at a time and stops at 100 %; the popup's levels and mute buttons follow `wpctl` and pavucontrol and drive them.
3. **Battery** (`BAT-01`–`BAT-05`): on a laptop the level and time; the wheel changes the brightness of that monitor; the popup's brightness slider, power profiles, refresh rates (on a monitor with several) and health.
4. **Bluetooth** (`BTW-01`, `BTW-02`): switch the adapter, scan, pair a device (any PIN or code prompt shows in the panel), connect, disconnect, forget.
5. Every panel: a second click on its widget, Escape and a click elsewhere close it; only one is open at a time.

### 4c. Panels (M4)

1. **Launcher** (`LCH-01`–`LCH-07`): `shelly msg launcher toggle` from a key binding; type, arrows, Enter; the window gets focus; a terminal application opens in your terminal; `2+2` Enter puts 4 on the clipboard.
2. **Clipboard** (`CLW-01`–`CLW-04`): copy text and a screenshot in other applications; open the panel; Enter on an entry pastes it into the focused window (auto-paste); pin, delete, clear.
3. **Session** (`SES-01`–`SES-07`): open, move with the arrows, Escape. **Suspend, Reboot, Shut down and Log out act at once**; try them only when that is wanted.
4. **Calendar** (`CLK-04`): click the clock; Page Up and Page Down; a click on the month title returns to today.

### 4d. Notifications and OSD (M5)

1. **Daemon** (`NOT-01`): stop any other notification daemon (mako, dunst, swaync), or Shelly waits for it and says so. `notify-send -u critical "Test" "Body"`, `notify-send -A ok=OK --wait "Question"`, then click OK.
2. **Toasts** (`NOT-02`): hover one (its strip stops), right-click one, try `[notification] position` and `layer = "overlay"` over a fullscreen window.
3. **History** (`NTW-02`): click the bell; Clear all; Do Not Disturb.
4. **OSD** (`OSD-02`, `OSD-04`): volume and brightness keys bound in the compositor (`wpctl`, `brightnessctl`), Caps Lock (within a second), `powerprofilesctl set performance`, `bluetoothctl power off`.

### 4e. Wallpaper (M6)

1. **Picker** (`WPW-01`–`WPW-04`): `shelly msg wallpaper toggle`, or the bar's wallpaper glyph; pick a few images, also during a transition; check every monitor changes, with the same effect.
2. **Transitions** (`WALL-02`): try each effect alone (Settings › Wallpaper › Transition), at 3000 ms, and with edge smoothness 0 and 100 %. They should run smoothly on every monitor.
3. **Hot-plug** (`MON-01`): unplug and plug a monitor, also while a transition runs; the wallpaper should come back on it without a restart, and the shell should keep running.
4. **Slideshow**: Auto slideshow on with a short interval; a fullscreen video with "Pause while a window is fullscreen".
5. **niri backdrop**: add `layer-rule { match namespace="^shelly-backdrop"; place-within-backdrop true; }`, turn Backdrop on, open the overview.

### 4f. Lock screen (M7)

Install the PAM service file first (`sudo cp data/pam/shelly /etc/pam.d/shelly`); without it PAM falls back to `/etc/pam.d/other`, which may refuse every password. Keep a second way in (a TTY, or SSH) while trying this.

1. **Lock and unlock** (`LOCK-01`–`LOCK-06`): `shelly msg lock`; any key lifts the cover; a wrong password, then the right one; Caps Lock on shows a warning.
2. **Crash while locked** (`LOCK-22`): `pkill -9 -x shelly` while locked, then start Shelly again from a TTY or a key binding; it must lock again before the bar appears. Hyprland needs `misc { allow_session_lock_restore = true }` for a new client to take over the lock.
3. **Sleep** (`LOCK-07`): close the lid, or `systemctl suspend`; the lock screen must be up when the machine wakes.
4. **Monitors**: plug and unplug a monitor while locked; on two monitors, type on each.
5. **Fingerprint**: with an enrolled finger in fprintd, touch the reader on the Sign-in step.

### 4g. Power and night light (M8)

Install `libudev-dev` and `libevdev-dev` (Arch: `systemd-libs`, `libevdev`) before building. Set short timeouts on the Power page (1 minute) so each check takes a minute.

1. **Screen off and lock** (`PWR-11`, `PWR-17`): leave the machine alone; the screens go off after the timeout and the session locks 2 seconds later; a key brings them back on the lock screen. Touch a key within the 2 seconds: the screens come back and nothing locks. On Hyprland the screens must come back on (Hyprland does not do it by itself).
2. **Suspend** (`PWR-12`): "Suspend after" 2 minutes; the machine locks, then sleeps; on waking the lock screen shows.
3. **Power source** (`PWR-13`, `PWR-14`): on a laptop, give On battery a shorter screen-off than Plugged in, wait past it on mains, then unplug: the screens go off at once. On a desktop the On battery group is disabled.
4. **Video** (`PWR-10`): play a video in a browser for longer than the timeout; the screens stay on. `systemd-inhibit --what=idle sleep 120` does the same.
5. **Controller** (`PWR-20`–`PWR-24`): plug in a game controller (`journalctl --user` or `shelly --verbose` shows "game controller /dev/input/eventN: …"); keep using only the controller past the timeout: the screens stay on; put it down: they go off a timeout later; press a button while they are off: they come back. If the log says "cannot read the game controller", the user lacks access to the node (logind's `uaccess` normally grants it).
6. **Night light** (`NL-01`–`NL-12`): turn it on with Always on; colours warm at once; turn it off: they return at once. With a weather location and "Sunrise and sunset", the page shows today's times. Without gamma control (another program such as wlsunset holding it) the log says so.
7. **Refresh rate and power profile** (`PWR-05`–`PWR-08`, `PWR-30`–`PWR-38`): on a laptop whose panel offers two rates, the Power page lists them under Refresh rate in both groups, and the daemon's profiles under Power profile. Choose 60 Hz and Power Saver for On battery, the highest rate and Performance for Plugged in. Unplug the charger: the panel goes to 60 Hz (`hyprctl monitors`, `niri msg outputs`) and the profile to Power Saver (`powerprofilesctl get`), with the power-profile OSD; plug it in: both go back. Pick another rate in the Battery popup: it stays until the charger is next plugged in or unplugged, and the popup, closed and opened again, has that rate selected (D275). Log out on battery and log in on mains power, and the other way round: each time the values of the source at login apply. Unplug while the screens are off on idle: the profile changes at once, the rate when the screens come back. `shelly --verbose` logs each switch under `power-mode`. On a desktop the Refresh rate rows are disabled with "this machine has no built-in display", and the On battery rows with the reason of `PWR-14`.

### 4h. Finish (M9)

1. **Auto-hide** (`BAR-14`, `BAR-15`): Settings › Bar › Auto-hide **On**: the bar slides away; windows take the whole screen; pushing the pointer against the bar's edge brings it back; leaving hides it; with a popup open from it, it stays. **Smart**: shown on an empty workspace, hidden once a window opens there, shown again in niri's overview and while a panel opened from it is open. Try `position = "left"` too. Report if the bar flickers, takes clicks while hidden (beyond its 3 px strip), or windows jump when it shows.
2. **Tooltips** (`DS-41`): hover the clock on a top, bottom, left and right bar; the tooltip opens towards the screen, never over the bar.
3. **Focus rings** (`DS-22`, `NFR-06`, V12): press Tab in Settings and in the battery popup. A lavender ring must show around the focused control, and Tab in Settings' sidebar must move into the page. This could not be seen in the test session; please report either way.
4. **Fractional scale** (`DS-53`): set the monitor to 1.25 or 1.5 in the compositor; the bar, popups and Settings should stay sharp, aligned and unclipped.
5. **Startup** (`NFR-03`): `shelly --verbose 2>&1 | grep "first bar on screen"` gives the time from launch to the bar on screen; it should be well under 500 ms.
6. **Idle** (`NFR-02`): with nothing happening, `top -H -p $(pgrep -x shelly)` should show Shelly asleep; with the lock-keys OSD on (its default) it wakes once a second to read the keyboard LEDs (Q40).
7. **User CSS** (`ARCH-26`): if you keep a `~/.config/gtk-4.0/gtk.css`, Shelly and Settings must look the same with and without it.
8. **Screen reader** (`NFR-06`): with Orca on, moving through Settings and a popup should read each control's name.
9. **Install** (`BLD-04`): `meson setup build --prefix=/usr --sysconfdir=/etc && sudo meson install -C build`, then start `shelly` from the compositor as `README.md` shows, and lock and unlock once with the real password.

### 4i. Sounds

Settings ▸ Sounds. The play button beside each field plays that row's sound; an empty field is no sound.

1. **Notification** (`SND-05`, `SND-16`): `notify-send Hello` rings once; with Do Not Disturb on it does not; while locked it does not; `notify-send -h boolean:suppress-sound:true Hello` does not.
2. **USB** (`SND-03`, `SND-04`, `SND-15`): plug a stick in and pull it out: one sound each. A hub with several devices: one sound. Switching Bluetooth off and on, or the webcam's privacy switch: none. Suspend and wake with devices attached: none.
3. **Startup** (`SND-01`, `SND-13`): choose a file for Startup, log out and in: it plays once. `./install.sh --restart` does not play it again.
4. **Shutdown** (`SND-02`, `SND-14`): choose a short file for Shutdown, then power off and, another time, restart: the sound plays to its end first. `systemd-inhibit --list` shows Shelly's "Play the shutdown sound" delay only while a file is set.
5. **A file of your own** (`SND-10`, `SND-11`): browse to a WAV file: it is stored and plays; an MP3 or a text file is refused with the reason on the field. `shelly --verbose` logs each sound under `sound` and each plug under `usb`.

### 4j. CPU, RAM, GPU and Disk widgets

Open the eyes of CPU, RAM, GPU and Disk (Settings ▸ Bar ▸ Widgets). In a configuration from before the GPU and Disk widgets, they sit right after RAM.

1. **Glyphs** (`SYS-07`): CPU is a chip, RAM a memory module, GPU a graphics card, Disk a storage drum.
2. **Click** (`SYS-03`): a click on CPU switches between "23 %" and "48 °C", on RAM between "40 %" and "6.2 GiB", on GPU as on CPU, on Disk between "33 %" and "74.1 GiB". The choice is there again after `./install.sh --restart`, and the widget's sub-page shows it under Value. With Show value off a click does nothing.
3. **Tooltips** (`SYS-04`, `GPU-06`): "CPU 23 %, 48 °C"; "RAM 6.2 of 15.5 GiB (40 %)"; "Discrete GPU 12 %, 49 °C" on a machine with two cards, "GPU ..." with one; "Disk 74.1 of 233 GiB (33 %)".
4. **Which card** (`GPU-03`, `GPU-04`): on a machine with both, GPU ▸ Graphics card switches the figures within two seconds; on a machine with one, the row is disabled and says why.
5. **Figures** (`GPU-11`): start something that draws (a game, `glxgears`, a video): the usage follows; compare with `nvidia-smi`, `intel_gpu_top` (as root) or `radeontop`. An idle Intel desktop should read a few percent, not half.
6. **A card that powers down** (`GPU-12`): on a laptop whose discrete card sleeps (`cat /sys/bus/pci/devices/<address>/power/runtime_status` says `suspended` when nothing uses it), show the GPU widget for the discrete card and leave the machine idle: the card must still reach `suspended`, the widget then reads "0 %" and its tooltip "Discrete GPU asleep". `shelly --verbose` logs under `sysmon`.
7. **Disk** (`DISK-10`): compare with `df -h /`: the amount and the size agree, the percentage is `df`'s or one less (`df` rounds up). Write a large file (`fallocate -l 5G ~/big`) and remove it: the widget follows within ten seconds.
8. **Vertical bar** (`BAR-12`): the values read "23", "48°", "6.2" and "74.1".

### 4k. Calendar with Bikram Sambat

1. **Look** (D309): click the clock. The month and year sit at the left over a caption with the BS months; the days are in a card; AD and BS are under it.
2. **Switch** (`CLK-06`): choose BS. Each day shows its AD day under it; today's BS date should agree with a Nepali calendar. Select a day, switch back to AD: the same day is selected. Close and reopen: the popup is in AD again.
3. **Default** (`CLK-05`): Settings ▸ Bar ▸ Widgets ▸ Clock ▸ Calendar = BS; the next popup opens in BS, and one already open switches.
4. **Keys** (`CLK-04`): on a BS page, Page Up and Page Down, the arrows and the wheel move by BS months and days.

### 5. What to send back

`shelly.log`, a screenshot of anything that looks wrong, and the compositor's version. With `--verbose`, every workspace change is logged as `workspaces: [...]` and every focus change as `active window: ...`, which is usually enough to see where the backend and the compositor disagree.

## Hardware not available

Battery, Bluetooth, a game controller, two monitors and a fingerprint reader are not available on the development machine; later milestones list what they could not test here. In M8 virtual controllers made through uinput stood in for a real one; no real controller was connected (V11).
