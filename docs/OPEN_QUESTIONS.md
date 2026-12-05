# Open questions

Points that need the owner's answer (`SCOPE-03`). Each says what Shelly does until then. Answered questions move to `docs/DECISIONS.md`.

Everything raised during M0 was answered on 2026-11-16 (D31 to D58).
Everything raised during M1 and M2 (Q9 to Q17) was answered on 2026-11-17 (D113 to D121).
Q22 (low-battery notifications) still stands now that toasts exist: none are sent.
Q18 to Q63 (M3 to M9), Q64 to Q67 (the power source values, 2026-11-29), Q68 to Q72 (the sounds, 2026-11-30) Q73 to Q80 (the CPU, RAM, GPU and Disk widgets, 2026-12-04) and Q81 to Q83 (Bikram Sambat in the calendar, 2026-12-05) are still open. M9 is the last milestone: what is still unverified (V1 to V16) is handed over to the owner's tests on a real machine (`docs/TESTING.md`, "Verifying on a real machine"; `docs/STATUS.md`).

## Questions raised in M3

Each was built as the parity file proposed; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q18 | Keep the reference's colour tint on CPU and RAM (towards the error colour from 50 % CPU and 60 % RAM, full at 90 %), or drop it for a calmer bar? | Kept, no settings (D126) |
| Q19 | Battery and brightness values the reference makes settings (`[battery] warning_threshold`, `[brightness] minimum_brightness`): constants, or keys on the Battery sub-page? Note that a minimum of 0 lets the slider and scroll turn some panels fully dark. | Constants: low at 10 %, minimum 0 (D128) |
| Q20 | Brightness of external monitors through DDC/CI (ddcutil, not in §8; off by default in the reference)? | Dropped: no brightness row for external monitors (D128) |
| Q21 | On a laptop with an external monitor, the external bar's Battery popup has no brightness row and its scroll does nothing. Fall back to the internal panel instead? | Each bar acts on its own output only (D128) |
| Q22 | Low-battery notifications (the reference warns at 10, 5 and 2 %)? No requirement asks for them; they would come with toasts in M5. | None (D128) |
| Q23 | More than five refresh rates do not fit the popup as a segmented control. A dropdown then? | Dropdown above five (D130) |
| Q24 | With no Wi-Fi device and nothing connected, show `ethernet-off` rather than the reference's `wifi-question`? | `ethernet-off` (D131) |
| Q25 | A password or pairing request from NetworkManager or BlueZ: open the panel at the widget on the focused output, and refuse the request when no Network or Bluetooth widget is shown? | As asked (D133) |
| Q26 | Bluetooth tooltip wording: "Bluetooth on, 2 devices connected", then one line per device with its battery? | As asked (D135) |
| Q27 | Drop Bluetooth's `glyph_position`, `peek`, `peek_delay_ms`, `hide_when_adapter_off` and `hide_when_no_connected_device`? `REF-11` keeps reference options, but Shelly has no peek, and a hidden Bluetooth widget leaves no way back to the panel. | Dropped (D136) |
| Q28 | Keep the reference panel's Discoverable switch, per-device Auto-reconnect, address and signal level, which `BTW-01` does not name? | Kept (D136) |
| Q29 | Weather details: the cloud glyph alone before the first data; plain tooltip lines rather than the reference's two-column table; mph with Fahrenheit; the reference's descriptions verbatim ("Drizzle" for rain, "Cloudy" for partly cloudy)? | As asked (D137) |
| Q30 | Open-Meteo's licence (CC BY 4.0) asks for a credit where its data is shown. A caption on the Weather sub-page ("Weather data by Open-Meteo.com, places by GeoNames") and the notices file: enough? | As asked (D139) |

## Questions raised in M4

Each was built as the parity file proposed; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q31 | The calculator evaluates any query with a digit, as the reference does, so application names with one (`python3`, `7zip`, `gimp 2`) put a nonsense calculation above the application they name. Keep the reference's rule, or show no calculation when the query also matches an application by name? | The reference's rule (D150) |
| Q32 | Which SVGs should the launcher widget offer in `data/icons/launcher/` (`LW-02`)? The reference bundles none. Distribution logos (Arch, NixOS, Fedora, Debian, …) are what users usually want, but each is a trademark with its own rules. | Three original marks drawn for Shelly (D151) |
| Q33 | Clipboard auto-paste: the reference's default `auto` types Ctrl+Shift+V or Ctrl+V into the focused window after an entry is chosen. Keep that default, or default to `off`? | `auto`, as the reference (D156) |
| Q34 | Shut down drawn in the error colour (the reference's destructive style), or five equal tiles as `DESIGN.md` sketched? | Destructive (D153) |
| Q35 | Two departures in the session actions: they go through logind over D-Bus and are disabled when logind says "na" or "no" (the reference runs `systemctl` and never checks); and a failed compositor log out falls through to logind's session commands (the reference then does nothing). Keep both? | Both (D152) |
| Q37 | libqalculate, which the requirements name for the calculator (§3.1, §8) and the reference links, is GPL-2.0-or-later. Shelly's source stays MIT, but a distributed `shelly` binary falls under the GPL's terms. Acceptable? | Linked, as the requirements say (D161; `THIRD_PARTY_NOTICES.md`) |
| Q36 | The calendar follows the system's time zone even when the clock shows another (`widget.clock.timezone`), as in the reference; its right click opens the default calendar application. Keep both? | Both (D159) |

## Questions raised in M5

Each was built as the parity files proposed; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q38 | Notification sounds? The reference plays a sound-theme event for new notifications (`[audio] enable_notification_sounds`, and each filter's `play_sound`). No requirement asks for sound and `[audio]` is not a Shelly section. | No sound; `play_sound` dropped (D168) |
| Q39 | Critical notifications expire on their timeout like any other (−1 is 6 s), as in the reference. The specification suggests they stay until dismissed. Keep the reference's? | As the reference (D168) |
| Q40 | The lock-keys OSD reads the keyboard LEDs once a second (`NFR-02`), so it can trail Caps Lock by up to a second; the reference polls every 200 ms. Accept the lag, or allow 200 ms while the lock-keys kind is on? **Measured in M9:** this poll is nearly all of an idle shell's wake-ups (3.3 a second with it, 0.24 without), and it is on by default; `NFR-02` allows no wake-ups beyond the clock and the system monitor. Turn the kind off by default, keep it, or poll faster? Nothing tells a client without keyboard focus when an LED changes. | Once a second, on by default (D175) |
| Q41 | `OSD-04` shows an OSD "whoever changed it", so turning Bluetooth, the power profile or Do Not Disturb on in Shelly's own panels shows one too; the reference stays silent for its own panels. Keep? | Shown (D175) |
| Q42 | Do Not Disturb is forgotten when the shell restarts (off at start), as in the reference. Remember it instead? | Forgotten (D165) |

## Questions raised in M6

Each was built as `docs/parity/wallpaper.md` proposed; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q43 | The chosen wallpaper is kept in `$XDG_STATE_HOME/shelly/wallpaper.json`, not in `config.toml`, so the slideshow never rewrites (and strips the comments of) your config. The reference also reads a hand-written `[wallpaper.default] path`; Shelly does not. Keep it that way, or also read such a key? | State file only (D182) |
| Q44 | `WALL-02` lists "per-monitor folders"; the reference's `[wallpaper.monitor.<name>]` also has `enabled` (no wallpaper on that monitor) and `fill_color`. Add them? | Left out (D184) |
| Q45 | Fill colour default: the reference has none (transparent), but `WALL-07` makes the fill what shows without a wallpaper. `surface` (`#0B0B0E`, the bar's colour) is the default. Another colour? | `surface` (D183) |
| Q46 | With GTK's animations off (reduced motion, §4.2) wallpaper changes are instant; the reference keeps playing its transitions then. Keep the requirement's rule? | Instant (D189) |
| Q47 | The popup lists the folder's images, and with the slideshow's "Include sub-folders" on also those of its sub-folders, so it offers what the slideshow can pick. The reference's picker has its own Flatten switch and folder navigation, which `WPW-02` does not name. Acceptable? | As described (D195) |
| Q48 | With the slideshow on, the reference picks a new wallpaper at every start, so the remembered one (`WALL-08`) only survives a restart while the slideshow is off. Keep that? | The reference's start-up pick (D194) |

## Questions raised in M7

Each was built as `docs/parity/lockscreen.md` proposed; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q49 | `LOCK-21` says the session unlocks only through PAM or the grace period, while `LOCK-07` keeps the reference's fingerprint unlock (fprintd) and logind's Unlock signal (`loginctl unlock-session`), which unlock without PAM. Keep both? | Both kept; signals only from the name's owner (D207) |
| Q50 | The reference unlocks at once when `[lockscreen] enabled` is turned off while locked. Shelly waits for the password and applies the change to the next lock (a config edit is not authentication). Keep? | Waits for the password (D207) |
| Q51 | The Cover's clock uses the bar clock's format and zone; the date reads "Thursday, November 19". Another format? | Answered 2026-11-21: the clock has its own format, `%H:%M`, and only the zone is the bar clock's (D267) |
| Q52 | The Sign-in step's session buttons show a glyph and a label, as the reference's do; `DESIGN.md` sketched icon buttons, which would need tooltips the lock screen may not have (`LOCK-25`). Keep labels? | Labels (D211) |
| Q53 | The PAM helper is killed after 15 s without an answer (the reference waits for ever), and the PAM service file is `auth include login` / `account include login`, installed into `sysconfdir/pam.d` (packagers must configure with `--sysconfdir=/etc`; under `/usr/local/etc` PAM does not look). Acceptable? | As described (D205) |
| Q54 | When Sign-in returns to the Cover after 30 s without input, the typed part of a password is cleared. Keep it? | Cleared (D209) |

## Questions raised in M8

Each was built as `docs/parity/idle.md` and `docs/parity/nightlight.md` proposed; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q55 | The reference dims the screen for 2 s before an idle action (`pre_action_fade_seconds`), and activity during the dim cancels it. §6.9 does not ask for it; Shelly turns the screens straight off, and the 2 s before the lock (`PWR-17`) are where activity cancels. Add a dim before screen-off? | No dim (D225) |
| Q56 | Screens that went off on battery stay off when the charger is plugged in, even if the Plugged in timeout has not been reached yet; the next activity brings them back. Turn them back on instead? | They stay off (D220) |
| Q57 | A controller's stick or trigger counts as input once it moves more than 10 % of its range from where it last counted (or the driver's own dead zone, if larger); buttons and the d-pad always count. Another threshold? | 10 % (D226) |
| Q58 | On a compositor that cannot turn screens off (not Hyprland, niri or Mango, and without wlr-output-power-management), "Turn screen off after" does nothing, so nothing locks on idle either. Lock at that time anyway? | Nothing happens; the rows say why (D221) |
| Q59 | After waking from sleep the screens come on and every countdown starts again, so a machine woken without input (an alarm, the lid without a key) suspends again after its timeout. Keep? | As described (D223) |
| Q60 | Night-light temperatures range from 1000 to 10000 K; the reference accepts up to 25000 in the file but never uses more than 10000. Keep the narrower range? | 1000 to 10000 (D229) |
| Q61 | The night-light OSD shows when night light or Always on is switched in Settings (or in the file): Shelly has no other night-light toggle, while the reference shows it only for its IPC and control-centre toggles. Keep? | Shown (D231) |
| Q62 | The Night Light page's Schedule group starts with a line saying today's sunrise and sunset at the weather location, or that no location is set (with a button to choose one). The requirements ask only for the no-location message (`NL-11`). Keep the times? | Shown (D230) |

## Questions raised in M9

| # | Question | What Shelly does now |
|---|---|---|
| Q63 | In the Minimal workspace style, an empty workspace's number is drawn at 0.68 of its colour instead of the reference's 0.55, which read at 3.7:1 against the bar with the default colours (`NFR-06` asks for 4.5:1). The difference between an empty and an occupied workspace is a little smaller. Keep 0.68, or keep the reference's look? | 0.68 (D242) |

## Questions raised by the power source values (2026-11-29)

Built as §6.9 now says (`PWR-05` to `PWR-08`, `PWR-30` to `PWR-38`); the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q64 | The refresh rate and power profile of a power source are applied when the charger is plugged in or unplugged, at startup, and when the setting is changed; in between, a rate or profile picked by hand (the Battery popup) stays. Enforce the configured values all the time instead? | Applied at those moments only (D269) |
| Q65 | Only the built-in display's rate follows the power source; external monitors keep theirs. Switch them too? | Built-in display only (D270) |
| Q66 | Plugging in or unplugging shows the power-profile OSD when the profile changes, as any profile change does. Keep it silent for Shelly's own switch? | Shown (D274) |
| Q67 | A refresh rate that is due while an idle timeout has the screens off is set when the screens come back on, not while they are dark. Keep? | It waits (D272) |

## Questions raised by the sounds (2026-11-30)

Built as §6.11 says (`SND-01` to `SND-17`); the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q68 | Where do `assets/notification.wav`, `usb_insert.wav` and `usb_remove.wav` come from, and under which licence? The repository is public and the files are installed with Shelly; `THIRD_PARTY_NOTICES.md` records them as supplied by the owner with origin and licence unknown. | Bundled as given |
| Q69 | No notification sound while the session is locked, as no toast is shown then (`LOCK-24`). Play it anyway, like a phone? | Silent while locked (D279) |
| Q70 | The startup sound plays once for each login session, not when the shell is restarted. And the shutdown sound also plays before a restart, but not on logging out. Keep both? | As described (D280, D281) |
| Q71 | USB devices the kernel calls fixed (a built-in webcam, the Bluetooth adapter being switched) make no sound, and a hub with several devices makes one. Keep? | As described (D282) |
| Q72 | Sounds are WAV files only, with no volume of their own (the system volume applies), no sound theme and no master switch. Add any of those? | None (D277, D278) |

## Questions raised by the CPU, RAM, GPU and Disk widgets (2026-12-04)

Built as §6.3 now says (`CPU-02`, `RAM-02`, `GPU-01` to `GPU-13`, `DISK-01` to `DISK-10`, `SYS-03` to `SYS-07`); the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q73 | The switch is now labelled "Show value", but its key in `config.toml` is still `show_percentage`, so that existing files stay valid. Rename the key to `show_value`? A file that sets the old key would then report it as unknown once, and the switch would be on again. | Key kept (D289) |
| Q74 | A click on the CPU, RAM or GPU widget writes the choice to `config.toml`: it lasts over a restart, every bar shows the same, and Settings shows it. Should a click instead last only until the shell restarts? | Stored (D286) |
| Q75 | The GPU widget never wakes a card that is powered down, and reads an idle discrete card that may power down only every 30 seconds, so that the widget itself does not cost battery. Such a card shows "0 %" (for the temperature "–") while asleep, and its idle figures can be up to 30 seconds old. Keep, or read every 2 seconds whatever it costs? | As described (D295) |
| Q76 | Intel's integrated graphics have no temperature sensor of their own; the widget shows the CPU's, which is the same chip. Keep, or show no temperature for them? | The CPU's (D296) |
| Q77 | An Intel card's usage is that of its busiest kind of engine (rendering, video decoding, ...), counted over the programs of the logged-in user. Tools such as `intel_gpu_top` show each engine apart and need root. Is one figure, the busiest, the right one? | The busiest (D293) |
| Q78 | Temperatures are in degrees Celsius only. Add Fahrenheit (a setting, or the Weather widget's unit)? | Celsius only (D287) |
| Q79 | The Disk widget counts as `df` does but rounds its percentage to the nearest whole, like every other percentage on the bar; `df` always rounds up, so it can show one more (34 % where the widget says 33 %). Round up for the disk, to agree with `df`? | To the nearest (D299) |
| Q80 | The Disk widget's glyph is `database`, the stacked drum: Tabler has no hard-drive glyph. Others in the font: `server` (two rack units), `device-sd-card`, `device-floppy`, `disc`. Is the drum the right one? | `database` (D300) |

## Questions raised by Bikram Sambat in the calendar (2026-12-05)

Built as `CLK-05` to `CLK-07` say; the decision named says what Shelly does until the owner answers.

| # | Question | What Shelly does now |
|---|---|---|
| Q81 | BS months and days are written in Latin letters and digits ("Mangsir 2083", "19"), like the rest of the shell. Nepali calendars print them in Devanagari (मंसिर २०८३, १९). Use Devanagari for BS, always or as a setting? It needs a font with Devanagari, which not every system has. | Latin (D311) |
| Q82 | The month lengths are a table, 2000 to 2090 BS (D310). Years from about 2085 are forecasts: the Nepal Panchanga Nirnayak Samiti has not published them, and the open tables disagree on 2062 and 2087. When it publishes a year that differs, the table has to be changed by hand and Shelly rebuilt. Is that acceptable, or should the table be read from a file the owner can update? And should the table be extended past 2090 BS (April 2034) on forecasts alone? | Built in, to 2090 (D310) |
| Q83 | Under the month and year a caption names the other calendar's months the page covers, in AD too ("Kartik – Mangsir 2083" under "December 2026"). Someone who never uses BS may not want it. Show the caption only on BS pages, or only when the switch is offered? | Always (D311) |

## Not yet verified

| # | Topic | State |
|---|---|---|
| V1 | **M1's exit criterion: "a usable bar on Hyprland, niri and Mango".** | Not met on real compositors: none of the three can run on this machine. What was verified, and how, is in `docs/TESTING.md`. The backends were built from the parity files and tested against fake compositors; the first run on each real compositor is the remaining check. |
| V2 | **`AW-06` commands** | Hyprland's response to the foreign-toplevel `set_maximized`, niri's `MaximizeColumn` and `CloseWindow`, and Mango's `togglemaximizescreen` and `killclient` are taken from the protocols and upstream documentation, not from the reference, and are untried (D63). |
| V3 | **`DS-04` for the clock** | Tabular figures only. A format with day or month names still changes width (D84). |
| V4 | **M2's exit criterion: "every setting that exists so far is editable live and searchable".** | Met in a headless sway session with the shell running on the generic backend (`docs/TESTING.md`, M2): every control type was used from Settings and the bar followed within a second (height, colour, lanes by drag and by keyboard, font family and size through to GSettings). Not every key was changed from Settings one by one; the bar's response to each key was checked in M1 by editing the file, and Settings writes the same file. A unit test checks that every built setting is searchable. Not tried on Hyprland, niri or Mango; Settings itself does not depend on the compositor, but the bar's live response does (V1). |
| V5 | **The remembered window size when tiled or maximized** (D105) | Checked with a floating window in sway only. |
| V7 | **M4's exit criterion: "all panels keyboard-complete; IPC toggles work".** | Met in a headless sway session (`docs/TESTING.md`, M4): launcher, calculator, clipboard, session and calendar by keyboard and pointer; the three IPC toggles open and close; Suspend reached a fake logind; Log out went through fake `uwsm` and `systemctl`. Not tried: Hyprland's `dispatch exit` and `focusmonitor`, niri's `Quit`, Mango's `dispatch quit`, the activation token giving the launched window focus, and which data-control version and virtual keyboard each target compositor offers. Auto-paste typed its chord in sway; that the chord pasted into a real application was not checked. |
| V8 | **M5's exit criterion: "`notify-send` cases pass: urgency levels, actions, replacement, timeouts, images".** | Met in a headless sway session (`docs/TESTING.md`, M5) with a D-Bus client that sends what `notify-send` sends (D181); `notify-send` itself is not installed there. Urgency levels, actions (by pointer, with activation token), `default` by click, inline reply, replacement, timeouts and close reasons 1, 2 and 3, hover pause, image data, `image-path`, theme icons, markup, history across a restart, Do Not Disturb, two outputs, and the volume, mute, power-profile, Bluetooth and DND OSDs (PipeWire with a null sink, python-dbusmock) were checked. Not checked: the three target compositors, the brightness OSD on a real backlight, the lock-keys OSD (WSL has no keyboard LEDs), `follow_focused_output` on a compositor that reports focus, and real applications (Firefox, chat clients) as senders. |
| V9 | **M6's exit criterion: "smooth transitions on every output; safe under monitor hot-plug".** | Partly met, in a headless sway on llvmpipe (`docs/TESTING.md`, M6): transitions ran on one and two outputs, `span` across two, a second output plugged in got its wallpaper at once, the shell survived unplugging an output mid-transition, and the shell ran clean under ASan and UBSan. **Not met:** headless sway's own `output unplug` hangs in a sizable share of runs with any Shelly session (also with the wallpaper off), so hot-plug *out* could not be repeated reliably; whether a real compositor (Hyprland, niri, Mango) handles it cleanly is the remaining check. "Smooth" was judged from screenshots in a software renderer, not on a GPU. The backdrop was seen only with a fake niri backend on sway, never in niri's overview. The Settings page's "Open picker" button was not clicked (no working pointer or AT-SPI in the test session); the IPC it sends was checked. |
| V10 | **M7's exit criterion: "`TEST-04` passes; `LOCK-20`–`LOCK-25` verified".** | Met in a headless sway session for most of `TEST-04` (`docs/TESTING.md`, M7): wrong password (with the real `shelly-pam-helper` against PAM, and with a fake helper), empty password, a monitor plugged in while locked, suspend and resume while locked (python-dbusmock's logind), killing the shell while locked and the relock at its restart. **Not met:** Caps Lock could not be produced (the virtual keyboards available here press Caps_Lock without locking the modifier; the status rule is unit-tested and the shell reads GDK's keyboard state); a monitor unplugged while locked (headless sway hangs in unplug, V9); the right password with real PAM (the account's password is not known to the tests; the fake helper stood in); a real fingerprint reader; Hyprland (which needs `misc:allow_session_lock_restore` for the relock), niri and Mango; a GPU; a compositor without ext-session-lock-v1 (the disabled path was seen only in Settings' code). `LOCK-25` was checked by code review: no pointer was available to right-click the field. |
| V6 | **M3's exit criterion: "each widget behaves per §6.3 and degrades cleanly when its service is missing".** | Met against fake daemons in a headless sway (`docs/TESTING.md`, M3): every widget, popup and panel, NetworkManager restarting, services absent. Not met on real hardware and daemons: connecting to a real network (password, wrong password, the secret agent, 802.1X), pairing a real Bluetooth device, a real battery and backlight, power-profile switching against power-profiles-daemon, refresh rates on a monitor with several modes, and the `wlr-output-management` path on Hyprland, niri and Mango (D129). |
| V11 | **M8's exit criterion: "idle tests pass with a fake clock and on real hardware with a controller connected".** | Half met. The idle state machine's tests pass with a fake clock, also under ASan and UBSan, and in a headless sway (`docs/TESTING.md`, M8) screen-off, the lock 2 s later, the cancel window, idle suspend, waking, ScreenSaver and logind inhibits, the power source, and controller deferral, wake, drift, hot-plug and the permission fallback all behaved as specified, with dbusmock's logind and UPower and **virtual uinput pads**. **Not met:** no real controller was connected (none here; the virtual pads go through the same udev and evdev path). Also untried: colours changing for real (headless sway refuses every gamma ramp), Hyprland's `dpms`, niri's `PowerOffMonitors` and Mango's `sleep_monitor` (each taken from the reference), a real suspend, a real battery, and a browser's own ScreenSaver inhibit. |
| V12 | **M9's exit criterion: "the definition of done holds for every ID".** | Walked ID by ID in `docs/STATUS.md`. Built: auto-hide On and Smart, bar tooltips on the inward side, accessible names, the theme and user-CSS shield, faster startup, no polling while PipeWire is away, README and install rules. Checked in a headless sway with a scripted niri socket and fake daemons (`docs/TESTING.md`, M9). **Not met here:** condition 1 for anything that touches the compositor (V1); **focus rings by keyboard (`DS-22`)**: GTK reports the focus and `:focus-visible` on the right control and the stylesheet has a ring for it, but none was seen on screen after Tab, in panels or in Settings, and Tab in Settings' sidebar stepped through the pages instead of entering the page (unlike M2); whether that is the test session (wtype, headless sway, the cairo renderer) or Shelly is open; a screen reader; a real display at fractional scale. |
| V13 | **The refresh rate and power profile of each power source** (`PWR-30` to `PWR-38`) | The rules are unit-tested, and on the owner's laptop (Hyprland, `eDP-1` at 60 and 144 Hz, power-profiles-daemon) the Settings rows and what the machine would switch were read without switching anything (`docs/TESTING.md`, "Power source values"). The mode change itself was made once on that Hyprland (0.57.2), to 60 Hz and back through `OutputManagement`, and the list followed (D275). **Not done anywhere:** an actual switch when the charger is plugged in or unplugged, at startup on each source, or after the screens come back; the Battery popup reopened after a change, in the running shell; the mode change on niri and Mango; a lid that turns the built-in display off and on; whether a mode change would light a screen that idle turned off (the reason for `PWR-38`). The Refresh rate list was seen filled only through the probe, not on screen. |
| V14 | **The sounds** (`SND-01` to `SND-17`) | Checked without a sound being heard: the player, the service and the Settings page ran against a private PipeWire with a null sink, and what reached the sink was recorded and compared with the files, sample for sample (`docs/TESTING.md`, "Sounds"). **Not done:** anything through real speakers; a real USB device plugged in or pulled out (the watcher only listed what is plugged in); a real shutdown or restart (a stand-in for logind announced one); a real login, where PipeWire may start after the shell; the file dialog of the browse button; niri and Mango, which the feature does not depend on. |
| V15 | **The CPU, RAM, GPU and Disk widgets' new behaviour** (`CPU-02`, `RAM-02`, `GPU-01` to `GPU-13`, `DISK-01` to `DISK-10`, `SYS-03` to `SYS-07`) | The rules are unit-tested, against made-up `/sys` and `/proc` trees too. On the owner's laptop (Intel UHD Graphics with `i915`, NVIDIA GTX 1650 Ti with NVIDIA's driver 620.73, Linux 7.3, root on ext4) the system monitor itself was run outside the shell and gave CPU usage and temperature, the amount of memory, the NVIDIA card's figures through NVML, the Intel card's usage, which agreed with a second reading of the kernel's counters by a script, and the root partition's figures, which agreed with `df`. The Settings rows, the new glyphs in the widget editor and the three disabled states were seen offscreen (`docs/TESTING.md`, "CPU, RAM, GPU and Disk widgets"). **Not done anywhere:** the widgets on a bar, on any compositor: the glyphs at bar size, the click, the tooltip, the tint, a vertical bar; an AMD card, an Intel Arc card (`xe`), `nouveau`; a discrete card that powers down (this NVIDIA card reports runtime D3 as not supported, so the 30-second rule and "asleep" never applied); a kernel that counts no engine time; a machine with one card or without a CPU sensor, other than by hiding this machine's from Settings; a root on btrfs, on a network or on a read-only image; a disk above 80 %. |
| V16 | **The calendar popup's new layout and Bikram Sambat** (`CLK-05` to `CLK-07`, D309 to D311) | The conversion is unit-tested over every day of the table, both ways, against fixed points from outside the table: the 1st of each month of 2084, 2085 and 2087 from published calendars, medic/bikram-sambat's documented example and the start of 2083. The popup itself was seen only offscreen, through GTK's Broadway backend with the shell's stylesheet: AD and BS pages, a selected day, the switch both ways, the previous and next buttons, week numbers, and the setting found by searching "bikram" in Settings (`docs/TESTING.md`, "What was checked for the calendar and Bikram Sambat"). **Not done:** the popup from a bar on any compositor; the keyboard and the wheel on a BS page; the switch turning at midnight with the popup open; the stops at Jestha 2000 and Chaitra 2090 by hand (only by the unit tests); a locale whose week starts on Monday with a BS page. |

## Work left over (not questions)

| # | Topic | State |
|---|---|---|
| T1 | Row descriptions on two lines (D37) | Two-line wrapping is seen on the Settings pages (Bar › Colour; most rows at the 720 px minimum width). No description has been long enough to reach the ellipsis and its tooltip at any width tried. |
| T2 | Check `docs/parity/network.md` against the local checkout | Done (2026-11-17). |
| T3 | Bluetooth device batteries reported only through UPower | Not ported yet: the panel shows BlueZ's `Battery1` only (D136). |
| T4 | Volume, brightness and power-profile OSD on scroll (`AUD-02`, `BAT-02`) | Done in M5 (D175). |
| P1 | Linux environment | WSL (Ubuntu 26.04), headless sway. Hyprland, niri and MangoWM are not installed; see V1. |
| T5 | The sanitizer build with GCC 16.2 | `meson setup build-asan -Db_sanitize=address,undefined` stops in `core/notifications.cpp` on `-Werror=maybe-uninitialized` raised inside libstdc++'s `<regex>` (seen on Arch, GCC 16.2.1, 2026-11-29); the normal build is clean. With `-Dwerror=false` on that tree it builds and the tests pass. Not fixed: it is outside the change that found it. |
