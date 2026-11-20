# Parity: Active window widget

Parity record for `AW-01` to `AW-07` (`REF-10`). It covers the reference's `active_window` bar widget at version **5.5.0**: its settings, how it finds the focused window, how it resolves an application icon and name from an app id, how the title is laid out and cut, and what it does on vertical bars, on hover and on click. Shelly's Active window widget is `[NEW]`: the requirements specify it in full. This file is therefore mostly a record of what the reference does where the requirements point at it ("the icon comes from the window's desktop entry", "maximum width"), and of where the two differ.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, see `REFERENCE.md`) on 2026-11-17. All numbers are logical pixels at the reference's default bar `scale` of 1.0 unless a multiplier is shown.

## Files read

Paths are relative to the checkout. The first four are cited by the short name in the second column; every other file is cited by its base name.

| File | Cited as | Read | What it holds |
|---|---|---|---|
| `src/shell/bar/widgets/active_window_widget.cpp` | `aw.cpp` | in full (353 lines) | Layout, state, tooltip, icon lookup |
| `src/shell/bar/widgets/active_window_widget.h` | `aw.h` | in full | Option defaults |
| `src/shell/bar/widgets/active_window_widget_definition.cpp`, `.h` | `aw_def.cpp` | in full | Setting keys and ranges |
| `docs/user/bar/widgets/active-window.mdx` | `aw.mdx` | in full | User documentation |
| `src/system/app_identity.cpp`, `.h` | | in full | App id to desktop entry |
| `src/system/desktop_entry.cpp`, `.h` | | in full | Which desktop files are read, and how |
| `src/system/icon_resolver.h` | | in full | Icon lookup interface |
| `src/system/icon_resolver.cpp` | | **in part**: lines 45–46, 172–215, 281–594, 682–728, 1132–1216 | Theme choice, search order, file lookup |
| `src/system/internal_app_metadata.cpp` | | in full | The shell's own window |
| `src/shell/wayland/wayland_toplevels.cpp`, `.h` | | in full | Which toplevel is "active" |
| `src/shell/wayland/foreign_toplevels.cpp` | | in full | Protocol binding, close request |
| `src/compositors/compositor_platform.cpp` | | lines 847–915, 1040–1066, 1146–1168 | `activeToplevel()`, close |
| `src/shell/bar/widget_gesture_defaults.cpp` | | in full | Default click actions |
| `src/shell/bar/widget.h`, `widget.cpp` | | in full | Foreground colour, scales, gesture dispatch |
| `src/shell/bar/widget_factory.cpp` | | lines 140–159, 354–372 | What the widget is constructed with |
| `src/shell/bar/bar.cpp` | | lines 200–255, 288–295, 366–378, 423, 2691–2723, 3028–3064 | Bar hover highlight, where the bar's own gestures apply |
| `src/app/application_services.cpp` | | lines 940–975 | What triggers a refresh |
| `lib/ui/controls/label.h`, `label.cpp` | | searched for ellipsis and marquee only | Truncation, title scrolling |
| `lib/render/scene/text_node.h`, `lib/render/core/renderer.h` | | one line each | Default ellipsis position |
| `lib/util/string_utils.h` | | lines 38–60 | Single-line title |
| `lib/ui/style.h` | | in full | Size constants |
| `src/shell/tooltip/tooltip_manager.cpp` | | constants, lines 28–30 | Tooltip delay and size limits |
| `src/compositors/niri/niri_workspace_backend.cpp` | | lines 302–331 | Close and focus by window id |
| `src/config/config_types.h`, `.cpp` | | `.h` 196–261, 410–462; `.cpp` 560–641 | Bar defaults, shared widget options |
| `src/cli/schema_msg.h` | | searched | IPC commands (none for windows) |
| all of `src/` | | searched for `maximi[sz]e` and `fullscreen` | Whether anything maximises a window (nothing does) |
| `taskbar_widget.cpp`, `launcher_panel.cpp`, `window_switcher_tile.cpp`, `widget_settings_registry.cpp`, `lib/assets/fonts/tabler.json` | | the cited lines only | The glyph used for an application without an icon |
| `docs/user/bar/index.mdx`, `docs/user/bar/actions.mdx` | | shared-setting tables; actions in full | Shared widget settings, gestures |
| `assets/translations/en.json` | | the widget's strings | "No active window" |

**Not read:** the icon theme cache index (`icon_resolver.cpp` 830–1127), the symbolic and status-icon variants of the resolver, the KDE and dwl paths of `activeToplevel()`, the bar's lane layout (so what happens when a lane overflows is not recorded here).

## Settings

### Reference: `[widget.active_window]`

Defaults are the member initialisers in `aw.h:35-42`; keys and ranges are in `aw_def.cpp`.

| Key | Type | Default | Range | Meaning | Where | Shelly |
|---|---|---|---|---|---|---|
| `display` | string | `"icon_and_text"` | `icon_and_text`, `icon_only`, `text_only` | What a horizontal bar shows | `aw.h:39`, `aw_def.cpp:52-76`, `aw.mdx:17` | **Kept** as `AW-01` (`both`, `icon`, `text`), same default |
| `show_empty_label` | bool | `false` | — | Show a text instead of hiding the widget when nothing is focused | `aw.h:40`, `aw_def.cpp:77-79`, `aw.mdx:18` | **Kept** inside `AW-02`: Shelly's single text field, empty = off |
| `empty_label` | string | `""` | any text | That text; empty means the built-in "No active window" | `aw.h:41`, `aw_def.cpp:80-85`, `aw.cpp:176`, `en.json:110-111` | **Kept** as `AW-02`. The built-in text is not used: empty shows nothing |
| `max_length` | int | `260` | 40 to 800 | Greatest length of the **whole widget**, icon included | `aw.h:36`, `aw_def.cpp:19-24`, `aw.mdx:14` | Not a setting. 260 is the value `AW-04` asks for |
| `min_length` | int | `80` | 0 to 800 | Smallest length of the widget while it is shown | `aw.h:35`, `aw_def.cpp:13-18`, `aw.mdx:13` | Not a setting; see Notes, point 4 |
| `icon_size` | int | `16` | 8 to 64 | Icon edge | `aw.h:37`, `aw_def.cpp:25-30`, `aw.mdx:15` | Dropped: not in the `AW` table. Bar icons scale with the bar font size (§4.2) |
| `title_scroll` | string | `"none"` | `none`, `always`, `on_hover` | Scroll (marquee) a title that does not fit | `aw.h:38`, `aw_def.cpp:31-51`, `aw.mdx:16` | Dropped: not in the `AW` table; `AW-04` says ellipsis |
| `colorize_icons` | bool | `false` | — | Tint the icon with `[shell] app_icon_color` | `aw.h:42`, `aw_def.cpp:10-12`, `aw.mdx:12` | Dropped: theme engine (§1.3) |

There is no "bold" setting on this widget. The reference has a per-widget `font_weight` shared by all widgets (`docs/user/bar/index.mdx:251`, `config_types.cpp:631-634`); `AW-03` is Shelly's own.

`max_length` and `min_length` are the keys; the C++ members are named `maxWidth` and `minWidth` (`aw.h:35-36`). The unit is logical pixels, multiplied by the widget's content scale (`aw.cpp:87-88`). There is no limit in characters.

### Shelly's settings against the reference

| ID | Shelly key | Reference counterpart |
|---|---|---|
| `AW-01` Display | `widget.active_window.display`: `icon`, `text`, `both` | `display`: `icon_only`, `text_only`, `icon_and_text`. Same default. |
| `AW-02` Text when no window is active | `widget.active_window.empty_text` | `show_empty_label` plus `empty_label`. Shelly's empty text equals `show_empty_label = false`, the reference default. |
| `AW-03` Bold text | `widget.active_window.bold` | None on this widget. |
| `AW-08` Text | `widget.active_window.text`: `title`, `app_name` | None: the reference always shows the title. The name is the one its tooltip uses ("Application name" below). |

## What is drawn

| Part | Value | Where |
|---|---|---|
| Icon | `icon_size × scale` square = **16**, image fitted inside ("contain") | `aw.cpp:44-49, 86, 89` |
| Gap between icon and title | **4**, not scaled; only when both are shown | `aw.cpp:106`, `style.h:24` |
| Title font | `14 × font scale`, the bar's weight (500 by default) and family | `aw.cpp:55-57`, `style.h:38`, `config_types.h:222` |
| Title colour | The widget's foreground: `[widget] color`, else the capsule foreground, else `on_surface` | `aw.cpp:58, 91, 243`, `widget.cpp:34-45` |
| Title lines | 1 | `aw.cpp:60` |
| Widget length | `clamp(content, min_length × scale, max_length × scale)` = between **80** and **260** | `aw.cpp:87-88, 121-122` |
| Title's own maximum | `max_length × scale − icon − gap` = **240** with the icon, **260** without | `aw.cpp:108-109` |
| Vertical alignment | Icon and title centred on the taller of the two | `aw.cpp:112-119` |
| Order | Icon first, then title; content starts at the widget's leading edge | `aw.cpp:118-119` |

Consequences of the minimum length:

- A short title leaves empty space after it, up to 80.
- With `display = "icon_only"` on a horizontal bar the widget is still **80 wide** with a 16-pixel icon at its start (`aw.cpp:121-122`: the content is 16, the clamp raises it to 80).

## Title

- **Source.** The active toplevel's title, with every run of whitespace, newlines included, collapsed to one space and the ends trimmed (`aw.cpp:182`, `string_utils.h:38-60`). The same is already done when the title arrives from the compositor (`wayland_toplevels.cpp:214`).
- **Empty title.** The app id is shown in its place (`aw.cpp:184-186`). When both are empty the title is hidden (`aw.cpp:244`) and only the icon slot remains.
- **Truncation.** A single line limited to the maximum above; overflow is cut with an ellipsis at the **end** (`aw.cpp:59-60, 108-110`; the default position is `TextEllipsize::End`, `text_node.h:146`, `renderer.h:16`, and the widget never changes it).
- **Scrolling.** With `title_scroll` the label scrolls instead of being cut: always, or only while the pointer is over the widget (`aw.cpp:33-40, 143-153`). Speed 48 px/s, the text repeated after a gap of spaces at most 100 px wide (`label.h:151`, `label.cpp:20-21, 693-699`). Off by default.
- **Changes.** No debounce, no timer and no animation: the widget has none (whole file). On every bar update it reads the active toplevel and returns early when identifier, title, app id, empty state and render scale are unchanged (`aw.cpp:166, 211-219`); otherwise it sets the new text at once (`aw.cpp:242-246`). Updates are triggered by the toplevel change callback (`application_services.cpp:968-975`), which the foreign-toplevel code fires on the protocol's `done` event, its batch boundary (`wayland_toplevels.cpp:186-207, 475-496`).
- **Shrinking under pressure** (`BAR-11`): NOT FOUND in the widget. Its length depends only on its content and the two limits (`aw.cpp:121-122`). The bar's lane layout was not read.

## No active window

| `show_empty_label` | Result | Where |
|---|---|---|
| `false` (default) | The widget is **hidden**: invisible, out of the layout, size 0. Tooltip cleared, icon cleared. | `aw.cpp:128-141, 189-209` |
| `true` | Text only, no icon: `empty_label` trimmed, or "No active window" when that is empty. No tooltip. Same font, colour and limits as a title. | `aw.cpp:26, 173-179, 84, 100-104, 228-234`, `en.json:110-111` |

This is `AW-07` with one difference: the reference has a built-in fallback text; `AW-02` has none.

## Vertical bars

The widget is vertical when its container is taller than wide (`aw.cpp:85`).

- With a focused window: the **title is hidden** and the widget is the **icon alone**, 16 × 16, with no minimum length (`aw.cpp:93-98`). This ignores `display`: even `text_only` shows the icon (`aw.mdx:17`; the Settings GUI says "vertical bars stay icon-only", `en.json:4717`).
- With no window and `show_empty_label` on: the placeholder text is laid out as on a horizontal bar, **unrotated** (`aw.cpp:93, 99-123`: the vertical branch is skipped for the placeholder).
- Nothing is rotated. No bar widget in the reference draws rotated text: a search of `src/shell/bar` for "rotat" finds only the media widget's spinning album art (`media_widget.cpp:223-237`).

`AW-05` rotates the title instead. There is no reference behaviour to copy for direction, length limit or alignment of rotated text.

## Which window

- The widget asks for **the** active toplevel, with no output: `m_platform.activeToplevel()` (`aw.cpp:166`). It is constructed without an output (`aw.h:45`, `widget_factory.cpp:148-153`) and never calls `activeToplevelOutput()`.
- So every bar on every monitor shows the **same, globally focused window**. The user documentation says "for the current output" (`aw.mdx:3, 8`); the code does not filter.
- Hyprland and niri: the toplevel that last reported the `activated` state over `wlr-foreign-toplevel-management`; when it loses that state or closes, the most recently changed toplevel that is still activated, else none (`compositor_platform.cpp:893`, `foreign_toplevels.cpp:57`, `wayland_toplevels.cpp:104-118, 168-207, 498-513`). When a toplevel becomes activated the others are marked not activated at once (`wayland_toplevels.cpp:251-260`).
- Mango: the focused client of the monitor Mango reports as selected, from Mango's IPC; it is matched to a foreign-toplevel handle by title and app id where possible, otherwise it has **no handle** (`compositor_platform.cpp:851-871`). Both empty means no active window (`compositor_platform.cpp:857-859`).
- The identifier used for change detection is `appId + ":" + title` (`wayland_toplevels.cpp:112-117`).

## Icon resolution

From a window's app id to an image file, in this order (`aw.cpp:265-319`). The first step that yields an existing file wins; a step whose icon name is not in the theme falls through to the next.

| # | Step | Where |
|---|---|---|
| 0 | Empty app id, or no active window: no icon. | `aw.cpp:240, 266-268` |
| 1 | The shell's own window: app id exactly `dev.noctalia.Noctalia` uses a bundled asset. | `aw.cpp:270-272`, `internal_app_metadata.cpp:11-29` |
| 2 | **Desktop entry.** Find an entry for the app id (rules below). If it has an `Icon` and the theme lookup finds it, done. | `aw.cpp:278-284` |
| 3 | The widget's own index, by the **exact** app id. | `aw.cpp:293-298` |
| 4 | The same index, by the **lower-cased** app id. | `aw.cpp:300-306` |
| 5 | The same index, by the part of the app id after its last `/`. | `aw.cpp:308-316` |
| 6 | The **app id itself** as an icon name. | `aw.cpp:318` |
| 7 | Nothing found: the image is cleared and **nothing is drawn**. The 16-pixel slot and the gap stay. There is no fallback glyph. | `aw.cpp:249-256, 100-107` |

### Step 2: app id to desktop entry

`app_identity::findDesktopEntry` (`app_identity.cpp:279-318`). The app id is lower-cased first (`:286`).

**2a. Ranked match** over all entries (`:79-101`). Each entry gets the strongest of these (`:15-22, 44-69`), strongest first:

1. app id = desktop id, both lower-cased;
2. app id = `StartupWMClass`, both lower-cased;
3. the same as 1 after removing `.`, `-`, `_` and whitespace from both (`:24-35`);
4. the same as 2 after that removal;
5. app id = the entry's `Name`, lower-cased (the localised name).

The entry with the strongest match wins. If two different entries tie at the strongest level, the result is **no match** and the search goes on to 2b (`:90-99`).

**2b. Id tail** (`:196-231`). The tail of an id is what follows its last `/`, then what follows its last `.` (`:118-127`): `org.gnome.Nautilus` gives `nautilus`. Skipped when the tail equals the whole app id. Entries whose desktop id has the same tail are candidates; one candidate wins; among several, the only one that also matches by rule 2a wins, else none.

**2c. Shared tokens**, not for `steam_app_…` ids (`:298-300, 169-194`). The tail is split into runs of letters and digits, lower-cased; tokens shorter than 4 characters and the words `app`, `application`, `client`, `desktop`, `flatpak`, `gui`, `launcher`, `linux`, `wrapped` are discarded (`:103-116, 129-153`). An entry scores the summed length of the tokens it shares, taken from its id and `StartupWMClass` (`:155-167`). The single highest score wins; a tie is no match.

**2d. Steam**, for `steam_app_<n>` only (`:302-317`): the first entry whose `StartupWMClass` equals the app id (lower-cased), or whose `Exec` contains `rungameid/<n>`.

### Steps 3 to 5: the widget's index

Built from every desktop entry that has an id and an icon (`aw.cpp:321-353`); rebuilt when the entry list changes (`aw.cpp:160-164`). Keys, each pointing at the entry's `Icon` value:

- the desktop id (`aw.cpp:337`);
- the id's last dot-separated component, so `org.gnome.Nautilus` also answers to `Nautilus` (`aw.cpp:338-340`);
- the id without a trailing `-bin` or `-desktop` (`aw.cpp:342-347`);
- the `StartupWMClass` (`aw.cpp:348-350`).

Every key is stored as written and lower-cased (`aw.cpp:327-328`). The first entry to claim a key keeps it; entries are in order of their localised name (`desktop_entry.cpp:587-589`).

### Which desktop files count

- Directories, in order: `$XDG_DATA_HOME` (else `~/.local/share`), each entry of `$XDG_DATA_DIRS`, then `/usr/local/share` and `/usr/share` always; in each, `applications/`, searched recursively (`desktop_entry.cpp:499-542, 554-583`).
- The desktop id is the **file name without `.desktop`**, whatever sub-directory it is in (`desktop_entry.cpp:277`). The first file with a given id wins; a hidden file still claims its id (`desktop_entry.cpp:549-552, 578-580`).
- An entry is kept only when `Type=Application`, it is not `NoDisplay`, not `Hidden`, has a `Name`, and passes `OnlyShowIn` / `NotShowIn` against `$XDG_CURRENT_DESKTOP` (`desktop_entry.cpp:437-443, 177-205`). **A window whose desktop file is `NoDisplay=true` therefore has no desktop entry here** and gets its icon, if any, from step 6.
- `Name` is localised with the shell's language (`desktop_entry.cpp:445-446`).
- The list is cached and refreshed through inotify on the scanned directories (`desktop_entry.cpp:627-645, 725-758`).

### Icon name to file

`IconResolver::resolve(name, size)` (`icon_resolver.cpp:702-728, 1132-1216`):

- A name starting with `/` is a path; used when the file exists (`:1134-1136`).
- Theme: the first of these that exists on disk: GSettings `org.gnome.desktop.interface` `icon-theme`; `gtk-icon-theme-name` in `~/.config/gtk-3.0/settings.ini`; the same in `gtk-4.0` (`:296-318, 335-369, 574-587`). Then its `Inherits` chain, then `hicolor`, always last (`:560-562, 589-590`).
- Within the first theme that has the icon: an SVG wins; among PNGs the smallest that is at least the wanted size, else the largest (`:1150-1193`).
- Then unthemed files: `<name>.svg` or `.png` directly in each icons directory (`<data dir>/icons`, `~/.icons`), then in each `<data dir>/pixmaps` (`:195-215, 1196-1213`).
- Only `.svg` and `.png` are looked for (`:45-46`). A name that already carries an extension is not treated specially.
- Wanted size: `round(icon_size × scale)`, multiplied by the output's render scale when that is above 1 (`aw.cpp:261-263, 275-276`). The icon is looked up again when the render scale changes (`aw.cpp:217, 226`).

## Application name

The reference widget **does not use an application name** anywhere: the tooltip is the title alone (below). `AW`'s tooltip wants one, so this is how the reference names a running application elsewhere (window switcher, taskbar, dock; `app_identity.cpp:238-262, 327-329`):

1. Find the desktop entry for the app id with the rules of step 2.
2. Found: the entry's localised `Name`.
3. Not found: the **app id as it is**.

## Tooltip

- Content: the **title as shown**, in full: the single-line title, or the app id when the title is empty (`aw.cpp:228-237`). No application name, no second line.
- No tooltip in the empty state (`aw.cpp:228, 232-233`).
- Set on the whole widget (`aw.cpp:231-236`). Delay 500 ms; at most 280 wide and 3 lines (`tooltip_manager.cpp:28-30`).

## Hover

The widget has no hover of its own; it takes the bar's `hover_highlight` (`widget.h:78`): a box behind the widget in the widget's foreground colour at alpha **0.1**, fading over 100 ms with an ease-out cubic curve (`bar.cpp:423, 2708-2722, 3045-3064`, `style.h:9`). This is `DS-40`. Pointer enter and leave also drive `title_scroll = "on_hover"` (`aw.cpp:33-40`).

## Click actions

| Gesture | Reference | Where |
|---|---|---|
| Left click | **Nothing.** The widget type has no default actions. | `widget_gesture_defaults.cpp:99-123` (no `active_window` row) |
| Right click | **Nothing.** The bar's own right-click action does not run over a widget. | same; `bar.cpp:288-291, 366-372` |
| Middle click | Opens Settings at this widget (`settings-open-widget`), as on every widget. | `widget_gesture_defaults.cpp:14-18` |
| Scroll | Nothing. | `widget_gesture_defaults.cpp:99-123` |

The widget itself installs no click handler (`aw.cpp:31-71`: enter and leave only). A user can bind actions in `[widget.active_window.actions]`, but the reference has **no command that maximises, fullscreens or closes the active window**: none exists in the IPC command list (`schema_msg.h`, searched), and no code in `src/` sends a maximise or fullscreen request to any compositor (searched all of `src/` for `maximi[sz]e` and `fullscreen`: the hits are state reading, screenshots, overlays and settings text).

What the reference does have, used by its taskbar:

- **Close** through the foreign-toplevel handle: `zwlr_foreign_toplevel_handle_v1_close` (`compositor_platform.cpp:1146-1160`, `wayland_toplevels.cpp:438-443`); on niri, by window id: IPC action `CloseWindow` (`niri_workspace_backend.cpp:321-331`).
- The toplevel states it tracks are `activated`, `minimized` and `fullscreen` (`wayland_toplevels.cpp:242-248`). **`maximized` is not tracked.**

`AW-06` is therefore entirely new: there are no compositor calls to port for it.

## Where the reference and the requirements disagree

| Requirement | Reference | What to do |
|---|---|---|
| `AW-05`: on vertical bars the title is rotated 90° | The title is hidden; the icon alone is shown | Requirement wins (`[NEW]`). No reference values for the rotated layout. |
| `AW-06`, `DS-44`: left click toggles maximise, right click closes | No click actions at all | Requirement wins (`[NEW]`). New compositor code (`ARCH-11`). |
| `AW-04`: "a generic glyph as fallback" | No fallback: an unresolved icon leaves an empty 16-pixel slot | Requirement wins. The reference's glyph for "an application without an icon" elsewhere is **`app-window`** (taskbar `taskbar_widget.cpp:1206-1215`, launcher `launcher_panel.cpp:337`, window switcher `window_switcher_tile.cpp:93-94`); it is also this widget's glyph in the reference's widget list (`widget_settings_registry.cpp:230`). It is an outline glyph in the shared font (`lib/assets/fonts/tabler.json:642`). |
| Tooltip (§6.3): "the full window title and application name" | The title only | Requirement wins. Name rule under "Application name". |
| `AW-02`: empty text shows nothing | Same when `show_empty_label` is off; when on with an empty label it shows "No active window" | Requirement wins: no built-in text. |
| `AW-07`: placeholder text, no icon | Same | Agrees. |
| `AW-04`: "limited to a maximum width" | 260 for the whole widget; a minimum of 80 as well | 260 confirmed. The minimum is not in the requirement; see Notes, point 4. |
| `AW-01`: Icon, Text, Both | Same three modes, but ignored on vertical bars | Shelly applies the mode on vertical bars too, since it rotates the title (`AW-05`). |
| "Shows the focused window" (§6.3) | Global focus, the same on every bar | Agrees. The reference's documentation ("for the current output") does not describe its code. |
| `WGT-03`, `AW-07`: nothing shown takes no space | Same: hidden and out of the layout | Agrees. |

## Edge cases to test

- A title with newlines or tabs: one line, single spaces.
- A window with an empty title: the app id is shown, and is the tooltip.
- A window with neither title nor app id.
- A very long title: ellipsis at the end, widget no longer than the maximum; the tooltip has it in full.
- App id differing from the desktop id only in case, or in `.`, `-`, `_` (`Org.Gnome.Nautilus`, `google-chrome` against `Google_Chrome`).
- App id that matches only by `StartupWMClass`.
- Reverse-domain app id whose desktop file has the short name (`org.kde.dolphin` against `dolphin.desktop`), and the other way round.
- A desktop id with a `-bin` suffix (`vesktop-bin.desktop` for app id `vesktop`).
- Two desktop entries with the same `Name`: no match by name, later rules decide.
- `steam_app_<n>`.
- A `NoDisplay=true` desktop file: no entry; the app id is tried as an icon name.
- `Icon=` holding an absolute path; `Icon=` naming an icon the theme lacks.
- No icon at all: the fallback glyph (Shelly), where the reference leaves a blank.
- No active window, with and without the `AW-02` text.
- Mango: a focused client that cannot be matched to a toplevel handle (close must not crash, `NFR-04`).
- Two monitors: both bars show the same window.
- Icon theme change, and a desktop file installed while running.
- Vertical bar: every display mode, and the placeholder text.

## Dropped, and why

| Reference feature | Why |
|---|---|
| `title_scroll` (marquee) | Not in the `AW` table (`SCOPE-01`); `AW-04` cuts with an ellipsis |
| `icon_size` | Not in the `AW` table; bar icons follow the bar font size (§4.2) |
| `min_length`, `max_length` as settings | Not in the `AW` table; `AW-04` makes the maximum a fixed value |
| `colorize_icons` and `[shell] app_icon_color` | Theme engine (§1.3) |
| Built-in "No active window" text, `show_empty_label` as a separate switch | `AW-02`: one text field, empty shows nothing |
| Icon-only vertical layout | `AW-05` rotates the title |
| Bundled icon for the shell's own window (step 1) | `REF-22`; `shelly-settings` has its own desktop entry and icon |
| Middle click to Settings, `[widget.active_window.actions]` | Custom widget actions are a non-goal (§1.3); `DS-44` is complete |
| Shared widget keys: `scale`, `font_scale`, `font_weight`, `font_family`, `color`, `icon_color`, `custom_label`, `show_glyph`, `capsule_*`, `show_tooltip`, `interactive`, `anchor`, `enabled` | Not in the requirements; capsules and per-widget overrides are non-goals (§1.3) |
| KDE and dwl sources of the active window | Not Shelly's compositors (§1.4) |

## Notes for the port

Points that need a decision are marked **Decide**; they belong in `docs/OPEN_QUESTIONS.md`.

1. **There is nothing to port for the clicks.** The reference never maximises or fullscreens a window and does not track the `maximized` state. For `AW-06` the backends need, per compositor, a way to read whether the active window is maximised and a way to toggle it. `wlr-foreign-toplevel-management` has `maximized` in its state array and `set_maximized` / `unset_maximized` requests, and `set_fullscreen` from version 2 (`protocols/wlr-foreign-toplevel-management-unstable-v1.xml:63-64, 73, 99`); the reference binds version 3 of the manager (`foreign_toplevels.cpp:13`) but uses none of them. Whether Hyprland, niri and Mango honour those requests is not something the reference shows.
2. **Close needs a handle or a window id.** On Mango the active window can come from IPC without a foreign-toplevel handle (`compositor_platform.cpp:863-868`); closing by handle is then impossible. The clicks must do nothing in that case, or use Mango's own command.
3. **The reference has no fallback glyph in this widget.** `app-window` is what it uses for the same idea elsewhere. Check that the name compiles against Shelly's glyph table (`DS-31`).
4. **Decide: the 80-pixel minimum.** The reference pads the widget to at least 80 while it is shown, on horizontal bars, even in icon-only mode. It keeps neighbours from jumping when a short title appears (compare `DS-04`), but it also means an icon-only widget with 64 pixels of nothing beside it. `AW-04` names only the maximum.
5. **260 is the whole widget, not the title.** With the icon and gap the title gets 240. The reference's number assumes a 14-pixel title font; Shelly's bar font is 13 by default and adjustable (`BAR-05`). Whether the limit should follow the font size is not something the reference answers: its limit is a fixed pixel count times the bar scale.
6. **The limit is in pixels, not characters.** Let the text layout do the ellipsis (`PANGO_ELLIPSIZE_END`); do not cut the string.
7. **An empty title shows the app id**, in the bar and in the tooltip. Keep that; otherwise the widget is an icon with a blank beside it.
8. **Collapse whitespace** in the title before showing it. Some applications put newlines in titles.
9. **`NoDisplay` entries are excluded** from the reference's entry list, which is built for the launcher. For icon lookup that is a loss: helper windows with `NoDisplay=true` desktop files resolve only if the app id happens to be an icon name. If Shelly's application index keeps such entries for identity (and hides them from the launcher), more windows get icons; that is a deviation to record if taken.
10. **The desktop id is the bare file name.** The specification's ids for files in sub-directories (`kde-foo.desktop` for `kde/foo.desktop`) are not built. Match the reference, or `GAppInfo`, but know they differ.
11. **Ambiguity means no match, not first match**, at every stage of step 2. Two entries that tie are both rejected and the next rule runs. A port that returns the first hit will pick wrong icons for apps that share a `Name`.
12. **Steps 3 to 5 look redundant but are not.** They catch entries that step 2 rejected as ambiguous, and they try a second icon name when the entry found in step 2 names an icon the theme does not have.
13. **The theme lookup need not be ported.** GTK's icon theme does the same job (theme, inheritance, hicolor, size choice) and Shelly already depends on it (`DS-33`). What must be kept from the reference is steps 1 to 6: which **name** to ask the theme for. Note the two things GTK may do differently: unthemed files in `pixmaps`, and `.xpm` (the reference ignores it).
14. **Global focus.** One active window for the whole shell; with two monitors both bars show it. Do not filter by the bar's output.
15. **No debounce is needed** beyond the protocol's own `done` batching. Compare the new state with the last and return early, as the reference does, so a title that changes many times a second costs one relayout per change and no more.
16. **Rotated title (`AW-05`) is all new.** The reference gives no length limit for the rotated text. On a vertical bar the long axis is the bar's, so the same maximum applies along the bar; that is an inference, not a reference fact.

## Resolved in M1

| Note | Decision |
|---|---|
| 1, 2 (clicks) | D63: per compositor; untried on the real compositors (V2) |
| 3 (fallback glyph) | D80: `app-window` |
| 4, 5, 6 (minimum and maximum) | D80: the title is cut at 34 characters. D116 (owner, 2026-11-17): the reference's 80 px minimum on horizontal bars, while the widget shows something |
| 9, 10 (`NoDisplay`, desktop ids) | D81: applications come from GIO, `NoDisplay` ones included |
| 14 (global focus) | D80 |
| 16 (rotated title) | `AW-05`, with `ui::RotatedBin` |
