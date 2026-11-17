# Decisions

Decisions taken while building Shelly, each with its reason (`SCOPE-03`). Newest at the bottom. A decision that fills a gap in the requirements is cheap to reverse; say so in `docs/OPEN_QUESTIONS.md` if the owner should confirm it.

## M0 — Foundations

| # | Decision | Why | IDs |
|---|---|---|---|
| D1 | **Tests use Catch2 3.** | The requirements allow Catch2, doctest or GoogleTest. Catch2 3 is packaged on every target distribution, needs no boilerplate `main`, and its `SECTION`s fit the store tests, which share a long setup. The reference offers no precedent: it uses a header of its own. | §3.1, `TEST-01` |
| D2 | **HTTP will use libsoup 3**, not libcurl. | Only weather and geocoding need HTTP (M3). libsoup runs on the GLib main loop, so requests are asynchronous without a worker thread (`NFR-01`), and it is already present wherever GTK 4 is. The reference uses libcurl with its own poll loop, which would not carry over anyway. Not yet a build dependency. | §3.1, `NFR-01` |
| D3 | **Sanitizers are enabled with Meson's built-in `b_sanitize`**: `meson setup build-asan -Db_sanitize=address,undefined -Db_lundef=false`. No project option of our own. | It is the option Meson users already know, and adding `-fsanitize` by hand makes Meson warn. | `BLD-03` |
| D4 | **The data directory is overridden with `SHELLY_DATA_DIR`.** The build stages `<build>/data` in the installed layout, and `meson devenv -C build` sets the variable. | Both executables run uninstalled without root. | `BLD-02` |
| D5 | **"libshelly-core" is two static libraries**: `shelly-core` (`src/core/`, no GTK widgets) and `shelly-components` (`src/ui/components/`). Both executables link both. | `ARCH-03` puts the shared components in the core library, while §3.3 keeps GTK widgets out of `core/` so it can be unit-tested without a display. Two libraries satisfy both; the unit tests link only the first. | `ARCH-03`, §3.3 |
| D6 | **The owner's assets stay in `assets/`.** The build reads `assets/tabler.ttf` and `assets/settings.svg` there and stages or installs them as `fonts/tabler-icons.ttf` and `icons/hicolor/scalable/apps/io.shelly.Settings.svg`. | The owner placed them; `DS-30` names the installed path, not the source path. | `DS-30` |
| D7 | **The glyph table is generated from the font file itself**, by `tools/gen_glyphs.py` (standard-library Python, no fontTools). Glyph names in code go through `glyphs::glyph("name")`, which is `consteval`: an unknown name, or a `-filled` one, is a compile error. Filled glyphs are left out of the table altogether. | `DS-31` wants unknown names to fail the build. Reading the font means no metadata file that can drift from it; the reference's `tabler.json` names 26 outline icons this font has no glyph name for. | `DS-30`–`DS-32` |
| D8 | **Click outside closes a panel through a "click shield"**, as in the reference: while a panel is open, one transparent layer surface per output sits under it, anchored to all four edges, with an input region that leaves out the bars and the panel. A press on a shield closes the panel; a press on a bar widget goes to the bar as usual. On Hyprland the reference prefers its `hyprland-focus-grab-v1` protocol and otherwise gives shields exclusive keyboard interactivity so they receive pointer events; Shelly starts with the shield everywhere and adds the focus grab only if the shield proves unreliable there. Implemented with the panel manager in M3. | Layer surfaces do not see clicks that land elsewhere. Losing keyboard focus cannot be the signal, because most panels never take focus (`DS-42`). The reference's approach is known to work on all three compositors. | `DS-42`, task 0.16 |
| D9 | **The stylesheet is installed above the user's CSS** (provider priority `USER + 1`; runtime values `USER + 2`), GTK is switched to its built-in `Default` theme in the dark variant, and `GTK_THEME` is cleared at start-up. Every component rule begins with `all: unset`. | `ARCH-26`: the look must not depend on the user's theme or on `~/.config/gtk-4.0/gtk.css`. | `ARCH-26`, `DS-21` |
| D10 | **`tokens.css` is the single source of the tokens; the C++ mirror is generated from it** by `tools/gen_tokens.py`. | `DS-10` asks for the tokens once in CSS and mirrored in `core/`. Generating the mirror means they cannot drift. `components.css` contains no literal colour, size or duration. | `DS-10` |
| D11 | **Config writes go through a worker thread; reads after start-up do too.** `Store::set()` changes the in-memory snapshot at once and queues the file write. Reloads that return while writes are still queued are discarded and repeated afterwards. | `NFR-01` (no I/O on the main loop: the write takes a lock and calls `fsync`) and `CFG-06` (visible at once). Discarding early reloads stops a dragged slider from flicking back to an older value. | `CFG-04`–`CFG-06`, `NFR-01` |
| D12 | **The advisory lock is on the config directory**, not on `config.toml`. | The write replaces the file by rename, which gives it a new inode. A lock on the file would not exclude the next writer. | `CFG-04` |
| D13 | **Several keys can be written as one replacement** (`Store::set_all`, `write_changes`). | Moving a widget between lanes changes two lists. Written one after the other, the file would briefly hold the widget in both lanes or in neither, and the other process would act on that. Each change is still applied to a freshly re-read file under the lock, which is what `CFG-04` is for. | `CFG-04`, `SET-32`, `WGT-01` |
| D14 | **A config file with a syntax error is never overwritten.** A write attempted meanwhile fails and is reported (`signal_write_failed`). | Replacing a half-edited file with a normalised one would destroy the user's work. The alternative, writing the last good configuration over it, was rejected for that reason. | `CFG-03`, `CFG-04` |
| D15 | **Writes keep keys the schema does not know.** Comments and formatting are lost, as `CFG-05` says. | Settings of features not yet built, or of a newer Shelly, must survive a change made in an older Settings app. | `CFG-05` |
| D16 | **Unknown keys are warnings, not errors**; a file with only unknown keys loads. | A file written for a newer version must still work. Until each `[REF]` feature lands, its sections (`[wallpaper]`, `[notification]`, …) are reported as unknown by `--check-config`; that is accurate, since they do nothing yet. | `CFG-03`, `CFG-07` |
| D17 | **"Reset to default" removes the key from the file** rather than writing the default. | A later change to a default then reaches users who never chose a value. | `SET-12` |
| D18 | **A config file that is a symlink is written through the link and watched at its target.** | Dotfile managers link `config.toml` into a repository; renaming a new file over the link would silently detach it. | `CFG-04`, `CFG-05` |
| D19 | **`shelly --check-config` exits 1 when it reports anything**, 0 for a clean or missing file. Problems go to standard output as `path:line:column: warning: key: message`. | Usable from scripts, and editors can jump to the position. | `CFG-07` |
| D20 | **A new `config.toml` is created with mode 0600 and its directory with 0700**; an existing file keeps its mode. | The file holds the user's location. The XDG base directory specification asks for 0700 on directories an application creates. | `CFG-01`, `NFR-05` |
| D21 | **Values that must be one of a list are replaced by the default when they are not**, including the power timeouts, where 240 seconds is invalid because the Settings dropdown could not show it. Numbers with a range are clamped. | `CFG-03` offers both treatments; clamping only makes sense for a range. | `CFG-03`, `PWR-01`–`04` |
| D22 | **Widgets missing from every lane are put back in their default lane; a widget listed twice stays in the first lane.** Session actions missing from the order are appended. Each is reported. | `WGT-01`: widgets cannot be removed, only hidden. | `WGT-01`, `SES-01` |
| D23 | **Stubbed IPC commands answer with an error and exit status 1** ("not available yet, arrives with milestone M4") instead of succeeding silently. `shelly msg settings` already works. | A key binding that does nothing should say why. | `IPC-01` |
| D24 | **`shelly msg` uses GApplication's launcher mode**, so it never becomes a shell itself. With no shell running, or no session bus, it prints "Shelly is not running" and exits 1. | `ARCH-01`: forwarding through GApplication, no socket of our own. | `ARCH-01`, `IPC-01` |
| D25 | **Dropdown is built from a toggle button, a popover and a list box**, not on `GtkDropDown`; Stepper from two icon buttons and a label, not on `GtkSpinButton`. | The stock widgets draw their arrows and plus/minus from the icon theme, which `DS-30` rules out, and their internals cannot be restyled completely (`DS-21`). | `DS-20`, `DS-21`, `DS-30` |
| D26 | **Controls for settings whose control the requirements do not name:** a choice of up to four short options is a Segmented control, anything longer a Dropdown. Workspace style is a Dropdown ("Rectangular" is too long for a segment). | Consistency across pages. | `SET-04` |
| D27 | **Formatting follows the reference's `.clang-format`** (LLVM base, 2 spaces, 120 columns). | `NFR-08` asks for one enforced style and for the reference's conventions where they fit; ported code keeps its shape. | `NFR-08` |
| D28 | **Application IDs live in one place** (`meson.build`): `io.shelly.Shell`, `io.shelly.Settings`, and `io.shelly.Gallery` for the dev-only gallery. | They are placeholders (§3.4, P5). Renaming them is a one-line change. | §3.4 |
| D29 | **The Settings group names for `[NEW]` pages** are: Appearance › Fonts; Bar › Layout (position, height, auto-hide), Style (colour, opacity, font size, boldness), Widgets; Power › On battery, Plugged in; Night Light › Schedule. Widget sub-pages use Display, General, Appearance, Colours, Actions, Layout, Popup as needed. | `SET-04` requires titled groups; the requirements name them only for Power. Part of the design to be agreed (`DS-51`). | `SET-04` |
| D30 | **The first group of workspace colours is headed "Palette"**, not "Noctalia" as `WS-15` words it. | `REF-22` forbids Noctalia names in the UI. Open question Q6. | `WS-15`, `REF-22` |

## Owner's answers, 2026-11-16

The owner answered the open questions of M0 and the seven ★ rows of §11. Where an answer differed from `docs/requirements.md`, the requirement named under "Amends" was edited to match on the same day.

| # | Decision | Why | IDs / Amends |
|---|---|---|---|
| D31 | **The reference is the Noctalia v5.5.0 release.** | Owner's answer to Q1; the archive has no `.git`, and its `VERSION` file says 5.5.0. | `REF-01` |
| D32 | **`assets/tabler.ttf` is kept as supplied**, including its internal family name `noctalia-tabler-icons`. This is an accepted exception to `REF-22`. | Owner's answer to Q2. MIT allows it, the name is never shown to a user, and nothing in the code depends on it. | `REF-22`, `DS-30` |
| D33 | **`assets/settings.svg` is the GNOME Settings icon and is kept** as the application icon of `shelly-settings`, with attribution in `THIRD_PARTY_NOTICES.md`. | Owner's answer to Q3. | `REF-21` |
| D34 | **No urgent flash.** An urgent workspace is drawn in the urgent colour and nothing more. | Owner's answer to Q4: this is what the reference really does. | Amends `WS-16` |
| D35 | **PAM runs in a separate helper executable** that the shell forks, as in the reference, not on a worker thread. Shelly therefore installs three executables. | Owner's answer to Q5: PAM modules stay out of the shell process and a hung module can be killed. | Amends `LOCK-06`, §3.2, `BLD-04` |
| D36 | **"Palette" is confirmed** as the heading of the first workspace colour group (D30). | Owner's answer to Q6. | Amends `WS-15` |
| D37 | **Row descriptions wrap to two lines**, then end in an ellipsis with the full text as tooltip. | Owner's answer to Q7. | Amends `SET-04` |
| D38 | **The design document is agreed as written**, and the unfinished study of other shells is waived. | Owner's answer to Q8. This meets the `DS-51` exit criterion of M0. | `DS-50`, `DS-51` |
| D39 | **The application IDs `io.shelly.Shell` and `io.shelly.Settings` are final** (D28). | Owner's answer to P5. | D28 |
| D40 | **System font: GSettings `font-name` only.** No `settings.ini`, no Qt configuration. | Owner confirmed §11 row 2. | `APP-03` |
| D41 | **Shelly gets a Wi-Fi panel like the reference's**, not only an indicator and tooltip. `[REF]`: needs a parity file and requirement text before it is built. | Owner chose the alternative of §11 row 10. | Amends `NET-03`, §11 row 10 |
| D42 | **The Battery widget stays visible on machines without a battery**, showing brightness, power profile and refresh rate without the battery rows. | Owner chose the alternative of §11 row 13. | Amends `BAT-05` |
| D43 | **Calendar: month view only.** | Owner confirmed §11 row 14. | `CLK-04` |
| D44 | **Clipboard and notification history stay unencrypted** in user-only files. No keyring dependency. | Owner confirmed §11 row 17. | `CLW-04`, `NOT-05` |
| D45 | **The session locks 2 seconds after an idle timeout turns the screens off.** No separate lock timeout and no new setting: "Turn screen off after" is also the time to lock. | Owner's answer to §11 row 19 and its follow-up: otherwise an unattended session with the screen off stays unlocked until suspend. | New `PWR-17`; amends `LOCK-09` |
| D46 | **System tray, media controls, polkit agent and keyboard-layout indicator stay excluded.** Polkit prompts are left to an external agent; the owner uses the GNOME one (polkit-gnome). | Owner's answer to §11 row 22: "use gnome polkit". | §1.3, §11 row 22 |
| D47 | **Activity within the 2 seconds between screen-off and lock cancels the lock** and turns the screens back on. | Not in the owner's answer; chosen so that moving the mouse as the screen goes dark does not cost a password. Cheap to reverse (`[ASSUMED]` in `PWR-17`). | `PWR-17` |
| D48 | **Without a battery the Battery widget shows a mains-plug glyph, no percentage, and the tooltip "Mains power".** It hides (`WGT-03`) only when brightness, power profile and refresh rate are all unavailable too. | D42 keeps the widget but the owner's answer does not say what it looks like; a battery glyph would be wrong on a desktop. | `BAT-05` |
| D49 | **The PAM helper is called `shelly-pam-helper` and is installed in libexec.** | D35 needs a name and a place; it is not a user command, so it stays out of `bin`. | `ARCH-04`, `BLD-04` |
| D50 | **The Wi-Fi panel is written into the requirements the way the Bluetooth panel is**: a short `[REF]` requirement (`NET-03` to `NET-05`) whose detail is fixed by `docs/parity/network.md` before any code. Non-Wi-Fi parts of the reference's panel are dropped by default. | D41 asks for "a Wi-Fi panel like Noctalia's"; the parity file is where `REF-10` puts that detail. | `NET-03`–`05`, `REF-10` |
| D51 | **`assets/settings.svg` is recorded as GPL-2.0-or-later**, the licence gnome-control-center declares in its `meson.build` (`GPL2+`); upstream states no separate licence for the icon. | Checked upstream on 2026-11-16. The file itself stays under that licence inside an otherwise MIT project. | D33, `REF-21` |
| D52 | **The Wi-Fi panel keeps the reference's 802.1X sign-in form**: PEAP and TTLS with a password. | Owner accepted the proposal in `docs/parity/network.md` (2026-11-16). It is part of the reference's Wi-Fi panel. | `NET-03` |
| D53 | **Shelly registers a NetworkManager secret agent for Wi-Fi secrets only**, with no keyring storage. | Owner accepted the proposal. Without an agent a saved network cannot ask again after its password changed; keyring storage would add libsecret (D44). | `NET-03`, `NET-05` |
| D54 | **A failed Wi-Fi connection is reported in the panel's error line**, and also as a toast once notifications exist (M5). | Owner accepted the proposal. The reference uses a notification, which Shelly does not have when the panel is built (M3). | `NET-03`, `NOT-04` |
| D55 | **The Wi-Fi OSD kind stays dropped.** | Owner accepted the proposal. | `OSD-03` |
| D56 | **The wired label is "Ethernet"**, not the interface name the reference shows. | Owner accepted the proposal; it is what `NET-01` says. | `NET-01` |
| D57 | **Right click on the Network widget does what the reference's `network-toggle` does**: Wi-Fi off, or a wired link disconnected, or the reverse. No IPC command is added for it. | Owner accepted the proposal. | `DS-44`, `SCOPE-01` |
| D58 | **The GPL-licensed GNOME Settings icon is accepted** as `shelly-settings`' icon; that file stays GPL-2.0-or-later inside the MIT project. | Owner's answer after seeing the licence (D51). | D33, `REF-21` |

## M1 — Bar core

Taken while building M1, mostly where the parity files (`docs/parity/bar.md`, `clock.md`, `workspaces.md`, `active-window.md`, `compositor-*.md`) found the reference and the requirements apart. Each is cheap to reverse; the ones worth the owner's look are listed in `docs/OPEN_QUESTIONS.md`.

### Compositor layer

| # | Decision | Why | IDs |
|---|---|---|---|
| D59 | **JSON is parsed with nlohmann/json** (header-only), for the Hyprland, niri and Mango IPC. | The reference uses it for the same replies; the IPC speaks JSON. Not in the §8 list: recorded here as §8 asks. | §8 |
| D60 | **All compositor IPC is asynchronous on the GLib main loop**: one long-lived connection per compositor for its events, and a short connection per request with one 500 ms deadline over connect, write and read. A lost event connection is retried after 1 s, doubling to 30 s, and back to 1 s once a line arrives. | `NFR-01`: the reference blocks its main loop on every request, niri's with no timeout. The retry numbers are the only ones in the reference (its plugin stream); its Hyprland path has no reconnect at all (`ARCH-13`). | `NFR-01`, `ARCH-13` |
| D61 | **niri is read from its IPC alone.** Workspaces, which one is shown per output, urgency, occupancy, the focused window and the overview all come from niri's event stream; switching is `FocusWorkspace` by id. | The reference joins three sources (ext-workspace-v1, wlr-foreign-toplevel and niri's IPC) because its niri layer was added later. niri's stream already carries everything, in one consistent order. | `ARCH-11`, `ARCH-12` |
| D62 | **Hyprland: workspaces from its IPC, the window from wlr-foreign-toplevel**, as in the reference. A burst of events (a switch sends three or four) is answered by one refresh of the whole picture, 16 ms after the first, instead of the reference's request per event. The reference's workaround is kept: a change seen through ext-workspace-v1 also triggers a refresh, because Hyprland sends no IPC event when a workspace's id changes. | Same result with fewer requests, and no ordering problems between overlapping refreshes. | `ARCH-11` |
| D63 | **Maximize and close (`AW-06`) per compositor**: Hyprland and the generic backend use the foreign-toplevel requests `set_maximized`/`unset_maximized` and `close`; niri `MaximizeColumn` (niri's maximize is per column and toggles) and `CloseWindow` with a null id; Mango `dispatch togglemaximizescreen` and `dispatch killclient`. The fullscreen fallback of `AW-06` is not built: every backend has a maximize. | The reference has no such actions anywhere, so there is nothing to port. **None of these has been tried on the real compositor.** | `AW-06` |
| D64 | **Fixed workspaces (`WS-10`) per compositor.** Hyprland numbers workspaces across all monitors, and `workspace N` creates N: every slot is reachable. niri counts per output and makes workspaces as they fill: a slot past the last existing one leads to niri's trailing empty workspace, which is where a new one starts. Mango's tags always exist. The generic backend switches by number where a workspace has one, and asks for a new one only where the compositor allows clients to create workspaces. | `WS-10` and `WS-11` are new; the reference lists only what exists. | `WS-10`, `WS-11` |
| D65 | **"Focused" on a bar means the workspace shown on that bar's output**, whichever output has keyboard focus. In Fixed mode with one numbering across outputs (Hyprland), a workspace shown on the other monitor counts as occupied or empty here, not focused. | The reference's default (`focused_output_only = false`), and what `MON-02` implies. | `WS-14`, `MON-02` |
| D66 | **The generic backend skips workspaces the compositor marks hidden**, and treats every workspace it reports as occupied, since ext-workspace-v1 does not say. | Hidden means "do not show in a switcher". Occupancy: an empty workspace that exists is rarer on compositors that create them on demand. | `ARCH-12` |
| D67 | **Hyprland's persistent-workspace rules each get their own key** (`name:<x>`), and a persistent rule without a monitor is not listed on any bar. | The reference gives every named rule the key `-1` in the legacy schema, so they collide. | `WS-10` |
| D68 | **Mango's workspace ids are `<monitor>:<tag>`.** | Every Mango monitor has its own tag 1. | `MON-02` |
| D69 | **The wlr-foreign-toplevel protocol XML is copied from the reference into `protocols/`.** The ext-* protocols come from the system's wayland-protocols (≥ 1.39 for ext-workspace-v1). | The wlr protocols are not part of wayland-protocols. | `ARCH-21` |

### Bar and widgets

| # | Decision | Why | IDs |
|---|---|---|---|
| D70 | **The three lanes are Shelly's own container**, not GtkCenterBox. | GtkCenterBox moves the centre aside as soon as an outer lane's natural size does not fit, before anything shrinks; `BAR-11` wants the title to shrink first and the centre to stay on the midpoint. | `BAR-11` |
| D71 | **Thickness, colour, opacity, font size and weight change the existing bars in place**; only the position builds new ones. | As `BAR-17` requires. The reference recreates its surfaces on thickness and several other changes. | `BAR-17` |
| D72 | **The hover tint is a pill**: across the bar 0.76 of its thickness (26 px on 34), along it 6 px past the widget's content, fully rounded. Its strength and speed are Shelly's tokens (8 %, 120 ms) rather than the reference's 10 % and 100 ms. A widget can keep the tint while its popup is open (`.open`); that is Shelly's addition and is set by the panel manager from M3. | The shape and size are the reference's; the values follow `DS-10` and the agreed design. | `DS-40` |
| D73 | **Scrolling over any widget moves one step per wheel notch, workspaces included.** A touchpad needs 20 units for a step, steps come at most every 80 ms, one event never gives more than one, and a 100 ms pause starts afresh: all as in the reference. | `DS-43` says one notch is one step. The reference instead moves workspaces once per scroll *gesture*, so fast notches count once. The requirement wins; this is listed for confirmation. | `DS-43`, `WS-12` |
| D74 | **Tooltips are GTK's, styled by the shared stylesheet**, with GTK's delay (about 500 ms) and placement. Hiding bar tooltips while a panel is open comes with the panel manager (M3). | `DS-41`; the reference's own tooltip engine is not ported (§2.2). | `DS-41` |
| D75 | **Bar glyphs are 1.25 × the bar's text size**, as the agreed design says; the reference uses 16 px glyphs to 14 px text. The bar text default stays 13 px (reference 14). | `DESIGN.md`, `BAR-05`. | `BAR-05` |

### Workspaces

| # | Decision | Why | IDs |
|---|---|---|---|
| D76 | **Styles.** With labels, Pills are the reference's `regular` style: one-glyph circles, the focused one 2.2 times as long, the change of length animated. Without labels, Pills are the "small dots" of `WS-13`: half a glyph, the focused one three dots long. Circle and Rectangular are `regular` with an equal length for the focused one; Rectangular's corners are 4 px (a new token; the reference has none). Indicator sizes follow the bar's text size; labels in a fill are 11/14 of it. | `WS-13` names four styles; the reference has three, and its small dots cannot hold labels. | `WS-05`, `WS-13` |
| D77 | **Colours.** The empty colour is drawn at 55 % (the reference's value, now a token). A label on a fill takes the fill's "on" partner for Primary, Secondary, Tertiary and Error, and otherwise whichever of the light and dark text reads better on it. State is resolved focused, urgent, occupied, empty for the label as well as the fill. Hover uses the `hover` and `on_hover` roles on every indicator, the focused one included, fading in over the hover duration. | The reference gives `on_surface` text to every other fill, which is invisible on the `On surface` fill that `WS-15` offers; and it tests urgency first for the label only. | `WS-13`–`WS-15`, `WS-17` |
| D78 | **Every indicator has a tooltip**: the workspace's full name where it has one the label does not show, else "Workspace N". | `WGT-04`; the reference has none for an unnamed workspace. | `WGT-04` |
| D79 | **In Dynamic mode, a workspace list with no active workspace on this output is ignored**, as in the reference. | Some compositors report "left 2" and "entered 3" separately; without this the focused pill collapses and grows again on every switch. | `WS-10` |

### Active window and clock

| # | Decision | Why | IDs |
|---|---|---|---|
| D80 | **The active window is the one with keyboard focus, the same on every bar.** Its title is cut at 34 characters (about the reference's 240 px at its text size, and following the bar's font size); there is no minimum width (the reference pads to 80 px). A window without a title shows its app id. The fallback glyph is `app-window`, the reference's glyph for the same idea elsewhere. The tooltip is the title and the application's name. | `AW-04`, `AW-07`; the reference shows the title only and leaves an empty slot without an icon. | `AW-01`–`AW-07` |
| D81 | **Window icons**: the reference's rules for choosing an icon *name* are ported (desktop id, `StartupWMClass`, ignoring case and punctuation, `Name`, the last part of a reverse-domain id, shared words, Steam; a tie is no match). The installed applications come from GIO, which also gives windows of `NoDisplay` applications their icon; the reference leaves those out. GTK's icon theme turns the name into a picture. | `AW-04`, `DS-33`. | `AW-04` |
| D82 | **Clock tooltip defaults to `{:%A, %B %d, %Y}`** ("Tuesday, November 17, 2026"), the example the reference documents. An emptied tooltip format means no tooltip, as in the reference. | §6.3 asks for "a full date by default"; the reference's own default is no tooltip. | `CLK-01`, `WGT-04` |
| D83 | **Clock formats work as in the reference**: strftime tokens, bare or in `{:...}` fields; a format that cannot be used is shown as it is. An unknown time zone is reported by `--check-config` and replaced by the system's zone; the clock's other settings are kept. Time zones come from GLib's database. | `CLK-01`, `CFG-03`. The reference discards the whole `[widget.clock]` table on a bad zone. | `CLK-01`, `CFG-03` |
| D84 | **The clock wakes on the minute, or on the second only while a visible format shows seconds**; the tick is shared by every clock. It reserves no width beyond tabular figures yet. | `NFR-02`. Reserving the widest value of an arbitrary format (`DS-04`) is open: day and month names vary in width. | `NFR-02`, `DS-04` |

### Testing

| # | Decision | Why | IDs |
|---|---|---|---|
| D85 | **The compositor backends are tested against fake compositors** on real Unix sockets, which answer as the parity files say the compositors do. Screens are checked in a headless sway session with a virtual pointer, and the workspaces widget against a scripted niri socket. | No Hyprland, niri or Mango can run on this machine. The fakes test framing, the asynchronous I/O and reconnecting, but not the compositors' real behaviour. | `TEST-01`, `TEST-02` |

## M2 — Settings app

Taken while building the Settings window, its pages, search and the widget editor. M2 was started with M1's exit criterion still unverified on the three compositors (`docs/OPEN_QUESTIONS.md`, V1), at the owner's request. The ones worth the owner's look are listed in `docs/OPEN_QUESTIONS.md`.

### What Settings shows

| # | Decision | Why | IDs |
|---|---|---|---|
| D86 | **Settings shows a setting only once its feature is built.** Each schema entry and each widget names the milestone that builds it (`Setting::milestone`, `WidgetInfo::milestone`; one prefix table in `schema.cpp`), and `kBuiltMilestone` says how far the build is. Search covers the same set. A page with nothing built yet shows an empty state naming its milestone. | The plan adds each feature's rows "in the same change" as the feature and says pages for later milestones "show only what exists". A Power timeout or a launcher option that does nothing yet would mislead. Raising `kBuiltMilestone` at the end of each milestone is the only change needed. | `SET-02`, `SET-21`, `SET-25` |
| D87 | **The widget editor lists all fifteen widgets from M2**, with their eyes. A widget that is not built yet says "Not available yet" under its name, with the milestone in a tooltip, and has no gear. | `SET-30` wants all fifteen; `WGT-03` gives the hint. Its eye already writes `widget.<id>.visible`, which the widget will honour when it lands. | `SET-30`, `SET-31`, `WGT-03` |
| D88 | **Auto-hide is not shown until M9.** Only Off works before then. | D86; a segmented control whose On and Smart do nothing would mislead. | `BAR-07`, `BAR-14`, `BAR-15` |
| D89 | **The three lanes are stacked, Start over Center over End**, not side by side as `DESIGN.md` sketched. Alt+Left and Alt+Right still move a widget to the previous and next lane. | Pages are at most 720 px wide; three columns of 216 px cut widget names and the "Not available yet" hint short. | `SET-30`, `SET-32` |
| D90 | **Settings glyphs follow the reference's own Settings**: Appearance `adjustments-horizontal`, Bar `crop-3-2`, Wallpaper `paint`, Launcher `rocket`, Lock Screen `lock`, Notifications `bell`, OSD `message-circle`, Power `bolt`, Night Light `moon` (the reference's night-light glyph; it has no such section). Widgets use the glyph of the reference's widget editor, resolved through its glyph aliases; Network uses `wifi`, where the reference's `wifi-off` would read as "Wi-Fi is off". | `DS-32`. | `SET-03`, `SET-31`, `DS-32` |

### Rows and controls

| # | Decision | Why | IDs |
|---|---|---|---|
| D91 | **A slider writes at most once every 100 ms while it is dragged**, and its last value always lands, also when the window closes mid-drag. | `SET-10` asks for a debounce; a trailing debounce alone would keep the bar still until the pointer stops, against `CFG-06`. | `SET-10`, `CFG-06` |
| D92 | **Single-line text fields show a line break as `\n` and a backslash as `\\`.** | The clock's two-line format holds a real line break, which a one-line field cannot show or take. | `CLK-01`, `SET-10` |
| D93 | **A value a field cannot take is not written.** An unknown time zone or a malformed colour marks the field in the error colour with the reason as a tooltip, until it is fixed or reset. | Writing it would only have it replaced by the default on the next read (`CFG-03`), losing what was typed. | `SET-10`, `CFG-03` |
| D94 | **A disabled row keeps itself sensitive and disables only its control**, dimming its text (`Row::set_enabled`); the reason is the row's note (`Row::set_note`), shown over the whole row. | GTK hands the pointer over an insensitive label to the nearest sensitive parent, which had no tooltip, so `SET-11`'s reason only showed over the control. | `SET-11`, `SET-15` |
| D95 | **Forced values are declared in the schema** (`Condition::forced`): Show labels shows "on" while Minimal disables it. | `WS-13` forces it on; the schema is where a setting's behaviour lives (`CFG-02`). | `WS-13`, `CFG-02` |
| D96 | **The bar colour is a hex field whose swatch opens a palette of the design's own colours** (the surface ramp, the two text colours, Primary, Tertiary and the nine GNOME accents). GTK's colour chooser is not used. | `BAR-04` asks for a colour button with a hex field; GTK's chooser is a stock-themed dialog (`DS-21`). The hex field takes any colour. | `BAR-04`, `DS-21` |
| D97 | **The font family list is virtual (`GtkListView`), searchable, and leaves out the bundled icon font.** | A system can have hundreds of families, each drawn in its own face (`APP-01`); only the rows on screen are drawn. The icon font is registered for Shelly's own process and is not a text face. | `APP-01`, `DS-30` |

### Appearance

| # | Decision | Why | IDs |
|---|---|---|---|
| D98 | **The shell applies Appearance › Font family and Font size to GSettings `font-name`**, at start-up and whenever either changes, and only when the result differs from the system's current value. Settings only reads `font-name`. An empty family or a size of 0 leaves that part of the system font alone. | One writer; a hand edit of `config.toml` applies too (`CFG-05`); with the shell stopped, the `SET-14` banner already says changes apply when it starts. | `APP-01`–`APP-04`, `CFG-05` |
| D99 | **While Font family and Font size are left alone, Settings shows the system's current family and size** (`APP-04`); "Reset to default" goes back to leaving them alone and does not restore the font the system had before. | `APP-04`; the setting's default is "leave as it is", not a particular font. | `APP-04`, `SET-12` |
| D100 | **`font-name` is written as `<family> <size>`**, as `APP-03` puts it. A style word in the old value ("Noto Sans Bold 11") is not kept. | `APP-03`. | `APP-03` |

### Window, search and navigation

| # | Decision | Why | IDs |
|---|---|---|---|
| D101 | **Search matches when every word of the query occurs in the setting** (label, description, keywords, group, page or sub-page name), case-folded, inside words too. Ranking: the whole label first, then hits in the label, keywords, places and description, a hit at the start of a word above one inside a word; ties keep schema order. The index is built from the schema in `core/` and unit-tested. | `SET-21`. | `SET-21`, `CFG-02` |
| D102 | **Search keyboard:** Enter in the field opens the first result, Down moves into the results, Up from the first result returns to the field, Escape clears the query. Opening a result moves keyboard focus into its row. A result whose row is hidden by "shown only when" highlights the row that would show it (Number of workspaces → Type). | `SET-13`, `SET-23`, `SET-24`, `NFR-06`. | `SET-13`, `SET-23`, `SET-24` |
| D103 | **Result locations are the page, or the page and sub-page** (`Bar`, `Bar › Widgets › Workspaces`), as `Setting::location()` gives them; the group is not added. Settings edited in the widget editor (the lanes, the eyes) open the Bar page and highlight the lane or the widget's row. | `SET-22`'s example; the widget editor is where those settings live. | `SET-22`, `SET-34` |
| D104 | **Alt+Left on a sub-page goes back to the Bar page**; Ctrl+F works anywhere in the window. | `SET-13`; Alt+Left is "back" elsewhere. | `SET-13`, `SET-20` |
| D105 | **The window size is kept in `$XDG_STATE_HOME/shelly/settings-window.ini`** (width, height, maximized; mode 0600), written when the window closes and read when it opens. | `SET-06`, `CFG-01`. What is saved is GTK's default size, which follows the window as it is resized but not when it is maximized, so a maximized window comes back maximized over its last ordinary size. Checked floating in sway; untried on the three target compositors and when tiled. | `SET-06`, `CFG-01` |
| D106 | **Settings knows the shell runs when the shell's application ID is owned on the session bus.** | The shell is a unique GApplication; settles the proposal in `docs/ARCHITECTURE.md` §2. | `SET-14` |
| D107 | **When `config.toml` cannot be parsed, an error banner names the line and the pages are read-only until it is fixed. A failed write shows a banner that can be dismissed.** | D14: such a file is never overwritten, so edits made meanwhile would be lost silently. | `CFG-03`, `CFG-04` |

### Components and fixes

| # | Decision | Why | IDs |
|---|---|---|---|
| D108 | **Drag auto-scroll lives in `ScrollArea` (`enable_drag_autoscroll`)**: within 40 px of the top or bottom edge a drag scrolls, up to 16 px a frame at the edge. | `SET-32`; listed as unfinished in `DESIGN.md` (M0). The scroll area, not the list, knows its edges. | `SET-32` |
| D109 | **`ReorderableList` shows its own placeholder** and takes drops on the whole component. | GtkListBox did not bring its placeholder back once the last row was dragged away, leaving an empty lane that nothing could be dropped onto. | `SET-32` |
| D110 | **Custom containers let go of their children when GTK disposes them** (`Clamp`, `RotatedBin`), and `Dropdown` drops its header function before its members go. | Found under AddressSanitizer when the Settings window closed: GTK finalizes a managed widget before gtkmm runs its destructor, and `Dropdown`'s list called back into an item vector already freed (a use-after-free in M0 code that nothing had destroyed before). | `NFR-08` |
| D111 | **`shelly-settings` links the services library** for the system font. It has no layer surfaces, so `ARCH-20` does not concern it. | `APP-04`; `docs/ARCHITECTURE.md` §3 proposed that Settings instantiate the few services it needs. | `ARCH-03` |
| D112 | **`config.toml` gets floats with six significant digits** (toml++'s `relaxed_float_precision`): a slider's 90 % is written as `0.9`, not `0.90000000000000002`. | toml++ as Ubuntu packages it is a library built without `std::to_chars` for floats, so by default it prints 17 digits. Six digits hold every float Shelly has: opacities, and coordinates to about 10 m (100 m for longitudes past 100°). Changes the M0 writer. | `CFG-05` |

## Owner's answers, 2026-11-17

The owner answered the open questions of M1 (Q9 to Q13) and M2 (Q14 to Q17). Two change what was built: the Active window keeps the reference's minimum width (D116), and the system font is written only when its setting changes (D120).

| # | Decision | Why | IDs / Amends |
|---|---|---|---|
| D113 | **Scrolling over the workspaces moves one workspace per wheel notch** (D73 confirmed). | Owner's answer to Q9: `DS-43` wins over the reference's one step per gesture. | `DS-43`, `WS-12` |
| D114 | **The clock's tooltip shows the full date by default** (D82 confirmed). | Owner's answer to Q10. | `CLK-01`, `WGT-04` |
| D115 | **Pills without labels are small dots** (D76 confirmed). | Owner's answer to Q11. | `WS-13` |
| D116 | **The Active window widget is at least 80 px wide on a horizontal bar while it shows something**, as the reference's `min_length`: a short title or the icon alone leaves room after it, and neighbours do not move when a short title appears. On a vertical bar there is no minimum, as in the reference. With nothing to show (no window, no `empty_text`) it is still hidden and takes no space (`AW-07`, `WGT-03`). The width is a token, `--shelly-active-window-min-width`, fixed in pixels like the reference's (it does not follow the bar's font size). | Owner's answer to Q12. The question said an empty slot would stay with no window; the reference hides the widget then, and so do `AW-07` and `WGT-03`, so that part follows them. | Amends D80; `AW-04` |
| D117 | **Maximize on niri is `MaximizeColumn`** (D63 confirmed). | Owner's answer to Q13: it works on every niri release. | `AW-06` |
| D118 | **Settings shows only the settings of features that exist** (D86 confirmed). | Owner's answer to Q14. | `SET-02` |
| D119 | **The widget editor's lanes are stacked** (D89 confirmed). | Owner's answer to Q15. | `SET-30`, `DESIGN.md` |
| D120 | **The shell writes the system font only when Appearance › Font family or Font size changes.** It keeps the configured values it last applied in `$XDG_STATE_HOME/shelly/system-font.ini` (mode 0600, written off the main loop). At start-up it applies them only when `config.toml` differs from that record, so a change made while the shell was stopped still takes effect (as the `SET-14` banner promises) and a font chosen in another tool since is left alone. Without the GSettings schema nothing is applied or recorded. | Owner's answer to Q16. | Amends D98; `APP-01`–`APP-04`, `SET-14` |
| D121 | **The bar colour keeps its palette and hex field**, no full picker (D96 confirmed). | Owner's answer to Q17. | `BAR-04` |

## Dependencies

The list in §8 of the requirements, adjusted to what is actually used. Update with every addition.

| Dependency | Since | Used for |
|---|---|---|
| gtkmm-4.0 ≥ 4.16 (GTK ≥ 4.16), giomm-2.68 | M0 | UI, main loop, file monitoring |
| gtk4-layer-shell ≥ 1.1 | M0 | Linked first (`ARCH-20`); used from M1 |
| toml++ ≥ 3.4 | M0 | Config file |
| fontconfig | M0 | Private registration of the icon font |
| Catch2 ≥ 3 (tests only) | M0 | Unit tests (D1) |
| Python 3 (build only) | M0 | `tools/gen_glyphs.py`, `tools/gen_tokens.py`, `tools/stage_data.py`; Meson already needs it |
| gtk4-wayland, wayland-client, wayland-scanner, wayland-protocols ≥ 1.39 | M1 | Extra protocols on GDK's connection (`ARCH-21`) |
| nlohmann/json ≥ 3.9 (header-only) | M1 | Compositor IPC (D59) |
