# Parity: Workspaces widget

Parity record for `WS-01` to `WS-18` (`REF-10`). It covers the reference's `workspaces` bar widget at version **5.5.0**: its settings, the geometry and colours of each style, state resolution, hover, labels, tooltips, which workspaces are listed, and what click and scroll do. Shelly's Workspaces widget has `[NEW]` settings and `[REF]` behaviour, so the reference's settings are recorded here to fix defaults and behaviour, not to be copied as settings. The compositor backends themselves (IPC parsing, reconnects) belong to the compositor parity file; this file records only what the widget sees through them.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, see `REFERENCE.md`) on 2026-11-17. All numbers are logical pixels at the reference's default bar `scale` of 1.0 unless a multiplier is shown.

## Files read

Paths are relative to the checkout. The first four are cited by the short name in the second column; every other file is cited by its base name.

| File | Cited as | Read | What it holds |
|---|---|---|---|
| `src/shell/bar/widgets/workspaces_widget.cpp` | `ws.cpp` | in full (1633 lines) | Layout, colours, hover, labels, tooltip, click |
| `src/shell/bar/widgets/workspaces_widget.h` | `ws.h` | in full | Option defaults, style enum |
| `src/shell/bar/widgets/workspaces_widget_definition.cpp`, `.h` | `ws_def.cpp` | in full | Setting keys, ranges, Settings GUI groups |
| `docs/user/bar/widgets/workspaces.mdx` | `ws.mdx` | in full | User documentation |
| `src/compositors/workspace_backend.h` | | in full | `Workspace` struct, backend interface |
| `src/compositors/compositor_platform.h` | | in full | What the widget can call |
| `src/compositors/compositor_platform.cpp` | | **in part**: lines 413–419, 609–615, 676–940, 1360–1510 | `workspaces()`, `activateWorkspace()`, focused output |
| `src/compositors/wayland_workspaces.cpp` | | in full | Which backend is active per compositor |
| `src/compositors/hyprland/hyprland_workspace_backend.cpp` | | in full | Listing, order, special workspaces, urgency, activation |
| `src/compositors/ext_workspace/ext_workspace_backend.cpp` | | in full | Same for `ext-workspace-v1` (used on niri) |
| `src/compositors/niri/niri_workspace_backend.cpp` | | in full | Index and occupancy laid over the ext-workspace list |
| `src/compositors/mango/mango_workspace_backend.cpp` | | in full | Tags as workspaces |
| `src/compositors/workspace_alert_service.cpp` | | in full | User-set "alert" marks, drawn as urgent |
| `src/shell/bar/widget_gesture_defaults.cpp` | | in full | Default scroll actions, reserved left click |
| `src/shell/bar/widget_gesture.cpp` | | in full | Scroll direction to gesture, repeat modes |
| `src/shell/bar/widget.h`, `widget.cpp` | | in full | Content scale, foreground colour, radius, gesture dispatch |
| `src/app/application_ipc.cpp` | | lines 376–415 | The `workspace-switch` command that scrolling runs |
| `lib/render/scene/input_area.h`, `.cpp` | | header in full; `.cpp` lines 10–39, 201–205, 279–369 | Scroll step quantisation |
| `lib/ui/style.h`, `lib/ui/palette.h` | | in full | Size, duration and colour-role constants |
| `lib/render/core/color.cpp` | | lines 193–201 | Contrast rule for fixed colours |
| `lib/render/animation/animation.cpp` | | lines 24–27 | Easing curve |
| `src/config/config_types.h`, `.cpp` | | `.h` 196–261, 410–462; `.cpp` 362–385, 560–641 | Bar defaults, shared widget options |
| `src/shell/bar/bar.cpp` | | lines 200–255, 288–295, 366–403, 423, 2589–2634, 2691–2723, 3028–3064 | Widget creation, bar hover highlight, where the bar's own gestures apply |
| `src/shell/tooltip/tooltip_manager.cpp` | | constants, lines 28–30 | Tooltip delay and size limits |
| `docs/user/bar/actions.mdx`, `docs/user/bar/index.mdx` | | actions in full; index: shared-setting tables | Gestures, shared widget settings |
| `tests/workspaces_widget_test.cpp` | | in full | Tooltip rule |

**Not read:** the sway, dwl, KDE, labwc and Umbriel backends (not Shelly's compositors); the Hyprland, niri and Mango runtime classes (socket handling); the Settings GUI code that renders the widget's page.

## Settings

### Reference: `[widget.workspaces]`

Defaults are the member initialisers in `ws.h:38-57`; keys and ranges are in `ws_def.cpp`. The reference's Settings GUI puts them in three groups: `workspaces.list`, `workspaces.pills`, `workspaces.colors` (`ws_def.cpp:48-246`).

| Key | Type | Default | Allowed | Meaning | Where | Shelly |
|---|---|---|---|---|---|---|
| `style` | string | `"regular"` | `regular`, `minimal`, `focus_hint` | Indicator style | `ws.h:38`, `ws_def.cpp:128-154` | **Kept** as `WS-05`, with different values and default; see "Styles" |
| `show_labels` | bool | `true` | — | Master switch for labels | `ws.h:40`, `ws_def.cpp:62-68`, `ws.cpp:92-94` | **Kept** as `WS-03`, same default |
| `focused_color` | colour | `"primary"` | any colour role or hex colour | Colour of the active workspace | `ws.h:43`, `ws_def.cpp:206-212` | **Kept** as `WS-06`, same default |
| `occupied_color` | colour | `"secondary"` | as above | Colour of a workspace with windows | `ws.h:44`, `ws_def.cpp:221-227` | **Kept** as `WS-07`, same default |
| `empty_color` | colour | `"secondary"` | as above | Colour of a workspace without windows; always drawn at 55 % alpha | `ws.h:45`, `ws_def.cpp:228-234`, `ws.cpp:1562-1564` | **Kept** as `WS-08`. The real default is `secondary` |
| `urgent_color` | colour | `"error"` | as above | Colour of an urgent workspace | `ws.h:46`, `ws_def.cpp:235-241` | **Kept** as `WS-09`, same default |
| `change_color_on_hover` | bool | `true` | — | Use the `hover` roles on the hovered indicator | `ws.h:48`, `ws_def.cpp:199-205` | Dropped as a setting; the behaviour is fixed on (`WS-17`) |
| `label_source` | string | `"id"` | `id`, `name` | What a label says | `ws.h:39`, `ws_def.cpp:76-97` | Dropped: not in the `WS` table. Fixed to `id` (`WS-18`) |
| `max_label_chars` | int | `1` | 1 to 20 | Longest non-numeric label, in code points | `ws.h:49`, `ws_def.cpp:108-119`, `ws.cpp:1489-1493` | Dropped. Fixed to 1 (`WS-18`) |
| `labels_only_when_occupied` | bool | `false` | — | Unlabel empty, inactive workspaces | `ws.h:50`, `ws_def.cpp:98-107`, `ws.cpp:101-103` | Dropped: not in the `WS` table |
| `hide_when_empty` | bool | `false` | — | Hide indicators of empty workspaces; hide the whole widget when all are empty | `ws.h:51`, `ws_def.cpp:43-50`, `ws.cpp:32-34, 107-109, 240-243` | Dropped: not in the `WS` table |
| `monitors` | array of string | `[]` | connector names, monitor selectors, `"*"` | Whose workspaces to show; empty means this bar's output | `ws.h:52`, `ws_def.cpp:51-61`, `ws.cpp:208-232` | Dropped: `MON-02` fixes it to the bar's own output, which is the reference default |
| `separator` | string | `""` | any text | Text drawn between indicators | `ws.h:53`, `ws_def.cpp:69-75`, `ws.cpp:566-583` | Dropped: not in the `WS` table |
| `separator_color` | colour | `"on_surface"` | role or hex | Separator colour | `ws.h:47`, `ws_def.cpp:242-248` | Dropped with `separator` |
| `pill_scale` | float | `1.0` | 0.1 to 1.0, step 0.05 | Multiplies indicator thickness | `ws.h:54`, `ws_def.cpp:155-166`, `ws.cpp:460` | Dropped: not in the `WS` table. Fixed to 1.0 |
| `active_pill_size` | float | `2.2` | 0.25 to 8.0, step 0.05 | Minimum length of the active indicator, in thicknesses | `ws.h:55`, `ws_def.cpp:167-178`, `ws.cpp:79, 1304-1306` | Dropped as a setting. 2.2 is the fixed value for Pills |
| `inactive_pill_size` | float | `1.0` | 0.25 to 8.0, step 0.05 | Minimum length of the other indicators, in thicknesses | `ws.h:56`, `ws_def.cpp:179-190`, `ws.cpp:80` | Dropped as a setting. Fixed to 1.0 |
| `focused_output_only` | bool | `false` | — | Only the focused monitor draws its active workspace in the focused colour; others use the occupied colour | `ws.h:57`, `ws_def.cpp:191-198`, `ws.cpp:1548-1550` | Dropped: not in the `WS` table |
| `show_icons` | bool | `true` | — | Focus Hint only: focused app's icon in the active pill | `ws.h:41`, `ws_def.cpp:120-127` | Dropped with the Focus Hint style |
| `colorize_icons` | bool | `false` | — | Focus Hint only: tint that icon | `ws.h:42`, `ws_def.cpp:213-220` | Dropped: Focus Hint, and the theme engine (§1.3) |

A setting for a fixed number of workspaces and a setting for scroll wraparound: **NOT FOUND**. Looked in the whole of `ws.h`, `ws.cpp` and `ws_def.cpp`, in `ws.mdx`, and in the `workspace-switch` handler (`application_ipc.cpp:376-415`). `WS-01`, `WS-02` and `WS-04` have no counterpart.

**`WS-08`, the empty colour.** The default is `secondary` (`ws.h:45`; the settings table at `ws.mdx:33` agrees). The example block lower in the same page shows `empty_color = "surface_container"` (`ws.mdx:64`); that block is a sample configuration with several non-default values (`max_label_chars = 2`, `hide_when_empty = true`), not the defaults. Shelly's schema already uses `secondary`; that is correct.

### Shared widget settings that change this widget

These belong to every reference widget (`docs/user/bar/index.mdx:231, 247-264`), not to `workspaces`. Shelly has none of them as settings; the defaults are what matters.

| Key | Default | Effect here | Where |
|---|---|---|---|
| `capsule_radius` (widget or bar) | unset: automatic pill radius | Corner radius of indicators; the Settings GUI shows it for `regular` only | `ws_def.cpp:250-257`, `widget.cpp:76-82` |
| `scale` (bar × widget) | 1.0 | Multiplies thickness, gap and padding | `config_types.cpp:562-585`, `ws.cpp:458-460` |
| `font_scale` (bar × widget) | 1.0 | Multiplies label font size, together with `scale` | `widget.h:112`, `ws.cpp:459` |
| `font_weight` (bar, or per widget) | 500 | Label weight; active and inactive labels use the same weight | `config_types.h:222`, `ws.cpp:461-463` |
| `color` (widget or bar) | unset: `on_surface` | Colour of the Minimal hover overlay only | `ws.cpp:661, 765` |
| `hover_highlight` (bar) | `true` | Must be on for the Minimal hover overlay to exist | `config_types.h:254`, `config_types.cpp:385`, `ws.cpp:764` |
| `show_tooltip` (bar, or per widget) | `true` | Turns the name tooltip off | `config_types.cpp:617, 628` |
| `scroll_repeat` | `"auto"` | One workspace per scroll gesture; see "Scroll" | `config_types.h:460`, `widget.cpp:359-364` |

### Shelly's settings against the reference

| ID | Shelly key | Reference counterpart |
|---|---|---|
| `WS-01` Type | `widget.workspaces.type` | None. The reference always lists what the compositor reports, which is Shelly's **Dynamic**. Fixed is new behaviour. |
| `WS-02` Number | `widget.workspaces.count` | None. |
| `WS-03` Show labels | `widget.workspaces.show_labels` | `show_labels`, default `true`. |
| `WS-04` Scroll wraparound | `widget.workspaces.scroll_wrap` | None. The reference stops at both ends (`application_ipc.cpp:401-411`). Shelly's default Off matches. |
| `WS-05` Style | `widget.workspaces.style` | `style`. Different value sets and a different default (`regular` there, Minimal in Shelly). |
| `WS-06` Focused colour | `widget.workspaces.focused_color` | `focused_color`, `primary`. |
| `WS-07` Occupied colour | `widget.workspaces.occupied_color` | `occupied_color`, `secondary`. |
| `WS-08` Empty colour | `widget.workspaces.empty_color` | `empty_color`, `secondary`, at 55 % alpha. |
| `WS-09` Urgent colour | `widget.workspaces.urgent_color` | `urgent_color`, `error`. |

### Styles

The reference has three styles; Shelly has four. Only Minimal has the same name; Pills is the reference's `regular`; Circle and Rectangular are not reference styles.

| Shelly (`WS-13`) | Reference | How it is obtained |
|---|---|---|
| **Pills** | `regular` with its defaults | Inactive length 1.0 × thickness, active 2.2 × thickness, automatic radius, animated. A direct match, except that the reference's inactive indicators are full-thickness circles, not small dots (see Notes, point 2). |
| **Minimal** | `minimal` | A direct match. The reference does not force labels on: with `show_labels = false` its workspaces become blank slots (`ws.mdx:10, 22`, `ws.cpp:601-603`). `WS-13` forces labels on instead. |
| **Circle** | no such style | Equals `regular` with `active_pill_size = 1.0`: every indicator 1.0 × thickness long, automatic radius. Nothing else changes. |
| **Rectangular** | no such style | Equals `regular` with `active_pill_size = 1.0` and a numeric `capsule_radius`. A radius value for rectangles: **NOT FOUND**; the only default is "unset", which means a full pill (`widget.cpp:76-80`, `docs/user/bar/index.mdx:231`). The radius is Shelly's to choose from its tokens. |
| — | `focus_hint` | Dropped; see "Dropped". |

## Geometry

### Constants

| Quantity | Value | Where |
|---|---|---|
| Indicator thickness (cross axis) | `round(16 × scale × pill_scale)` = **16** | `ws.cpp:37, 460`, `style.h:34` (`baseGlyphSize`) |
| Gap between indicators | `4 × scale` = **4** | `ws.cpp:36, 458`, `style.h:24` (`spaceXs`) |
| Label font size, filled styles | `11 × font scale` | `ws.cpp:40, 459`, `style.h:36` (`fontSizeMini`) |
| Label font size, Minimal | `14 × font scale` | `ws.cpp:40`, `style.h:38` (`fontSizeBody`) |
| Label padding, filled styles | `0.6 × thickness` = **9.6** in total (4.8 each side) | `ws.cpp:489, 542` |
| Label padding, Minimal | `4 × scale` on each side | `ws.cpp:489, 508` |
| Width animation | **200 ms**, ease-out cubic `1 − (1 − t)³` | `ws.cpp:38, 1041-1042`, `style.h:10`, `animation.cpp:24-27` |
| Hover overlay animation (Minimal) | **100 ms**, ease-out cubic | `ws.cpp:680-682, 712-714`, `style.h:9` |

The thickness is tied to the bar's glyph size and `scale`, **not to the bar's thickness** (34 by default, `style.h:7`) and not to the font size. A thicker bar does not make the indicators bigger.

### `regular` (Shelly: Pills, and the base for Circle and Rectangular)

- Each indicator is a filled box with no border (`ws.cpp:606-614`).
- Thickness 16. Length along the bar (`ws.cpp:535-545, 1304-1306`), condensed:

```cpp
minWidth       = thickness * inactive_pill_size;   // 16
minActiveWidth = thickness * active_pill_size;     // 35.2
// without a label
inactive = minWidth;            active = minActiveWidth;
// with a label
textBased = textWidth + 0.6 * thickness;
inactive = max(minWidth, textBased);
active   = max(minActiveWidth, textBased);
```

- So an indicator **grows to fit its label**, never shrinks below its minimum, and the focused one is 2.2 times as long as an unlabelled one. `textWidth` is the wider of the logical and ink widths (`ws.cpp:483`).
- Corner radius: half of the shorter side, so a 16 × 16 indicator is a circle and the active one a stadium. With `capsule_radius` set it is `clamp(radius × scale, 0, half the shorter side)` (`ws.cpp:609, 1300-1302`, `widget.cpp:76-82`).
- The label is centred in the indicator on both axes (`ws.cpp:1237-1247`). It is hidden while an indicator is narrower than its inactive length, which happens only mid-animation (`ws.cpp:1197-1201`). The indicator clips its children (`ws.cpp:558`).

### `minimal` (Shelly: Minimal)

- No box is created at all (`ws.cpp:601-603`). Each slot is a hit area with a label.
- Slot length: `max(16, textWidth + 2 × 4)`; the same for active and inactive, so nothing changes size when focus moves (`ws.cpp:502-511`).
- Slot thickness: `round(tallest label + 4)`, at least the font size plus 4 (`ws.cpp:490, 512-517, 549`).
- No animation: a change of focus applies at once (`ws.cpp:998-1014`), and a rebuild does not animate either (`ws.cpp:351`).

### `focus_hint` (dropped)

For the record: inactive workspaces are dots of `max(4 × scale, round(0.28 × thickness))` = 4 (`ws.cpp:1331-1334`), centred in a slot of the same length (`ws.cpp:524-526, 1175-1181`); the active one is a pill of at least 2.2 × thickness holding the label and a 12-pixel icon of the focused application (`ws.cpp:1327-1329, 1336-1347`). Only the active workspace is ever labelled (`ws.cpp:95-97`).

### Animation of the focused pill

- When the active workspace changes, every indicator animates from its current length to its new target (`ws.cpp:1016-1022`): one animation, 0 to 1, 200 ms, ease-out cubic; each frame sets `length = lerp(from, target, t)` and re-flows the positions (`ws.cpp:1041-1056`). The old pill shrinks while the new one grows; the widget's total length is constant when the labels are equally wide.
- When workspaces are added or removed, new indicators grow from length 0 and opacity 0, and removed ones shrink to 0 and fade out before they are deleted (`ws.cpp:392-440, 594-599, 786-799, 1073-1091`). The gap before an indicator scales with its opacity, so gaps open and close with the indicators (`ws.cpp:801-814`).
- While animating, the widget reserves the larger of its current and target length so nothing is clipped (`ws.cpp:827-838`).
- With no animation manager, changes are instant (`ws.cpp:1026-1036`).

### Vertical bars

- The widget decides it is vertical when its container is taller than wide (`ws.cpp:126`); a change of orientation forces a rebuild (`ws.cpp:127-130`).
- Indicators stack top to bottom. The length computed above becomes the **height**; the thickness becomes the width (`ws.cpp:604-605, 1168-1173`). The focused pill is therefore a tall pill, 16 wide and 35.2 high.
- Labels are **not rotated**. They stay upright and centred (`ws.cpp:1217-1235`).
- In `regular`, the label-fit rule still uses the label's *width* for the length along the bar (`ws.cpp:542-544`), although that axis is now vertical. A one- or two-digit label fits inside the 16-pixel width.
- The widget's cross size is the thickness; its length is the sum of indicators and gaps (`ws.cpp:757-760, 839-842`).

## Colours

### State resolution

A workspace carries three flags: `active`, `urgent`, `occupied` (`workspace_backend.h:24-26`). "Empty" is none of the three (`ws.cpp:32-34`). `active` means "shown on its output", not "has keyboard focus"; with the default `focused_output_only = false` every output's active workspace counts as focused (`ws.cpp:1548-1550`).

Fill, in the filled styles (`ws.cpp:1552-1565`), resolved in this order:

1. `active` → focused colour
2. `urgent` → urgent colour
3. `occupied` → occupied colour
4. otherwise → empty colour with its alpha multiplied by **0.55**

This is the order of `WS-14`.

### Per state

| State | Filled styles: fill | Filled styles: label | Minimal: label |
|---|---|---|---|
| Focused | focused colour, alpha 1 | "on" colour of the focused colour | focused colour |
| Urgent, not active | urgent colour, alpha 1 | "on" colour of the urgent colour | urgent colour |
| Occupied | occupied colour, alpha 1 | "on" colour of the occupied colour | occupied colour |
| Empty | empty colour, **alpha × 0.55** | "on" colour of the empty colour, alpha 1 | empty colour, **alpha × 0.55** |
| Active **and** urgent | focused colour | "on" colour of the **urgent** colour | **urgent** colour |

Where: fill `ws.cpp:1552-1565`; label `ws.cpp:1567-1583`. The label function tests `urgent` before anything else (`ws.cpp:1568-1570`), which gives the last row: in Minimal, urgent outranks focused; in the filled styles the fill is the focused colour but the label takes the urgent colour's contrast colour. With the default roles that is `on_error` text on a `primary` fill.

Indicators have no border in any state (`ws.cpp:160, 612`).

### Label colour on a fill

It is a fixed "on" role where the fill is a role, and a contrast rule only for a fixed colour (`ws.cpp:1628-1633`):

| Fill | Label | Where |
|---|---|---|
| `primary` | `on_primary` | `ws.cpp:1587-1588` |
| `secondary` | `on_secondary` | `ws.cpp:1589-1590` |
| `tertiary` | `on_tertiary` | `ws.cpp:1591-1592` |
| `error` | `on_error` | `ws.cpp:1593-1594` |
| the four `*_container` roles | the matching `on_*_container` | `ws.cpp:1595-1602` |
| every other role, including `on_surface`, `on_surface_variant`, `surface_container`, `outline_variant` | `on_surface` | `ws.cpp:1603-1623` |
| a fixed colour (hex) | black if relative luminance > 0.179, else white | `ws.cpp:1632`, `color.cpp:193-201` |

The label is always at full alpha, including on the 55 % empty fill.

## Hover

`change_color_on_hover`, default on (`ws.h:48`). The widget opts out of the bar's whole-widget hover tint (`ws.h:64`), so only the indicator under the pointer changes.

| Style | On hover | Where |
|---|---|---|
| Filled styles | Fill becomes the `hover` role; label becomes the `on_hover` role. The change is **immediate**, with no fade. | `ws.cpp:1268-1275` |
| Minimal | Label becomes the `hover` role, immediately. In addition a rounded box appears behind the label: the widget's foreground colour (`on_surface` unless overridden) at alpha **0.1**, fading in over 100 ms and out over 100 ms, same size as the slot, radius as for an indicator. | `ws.cpp:1274, 661-683, 694-715, 763-777, 1282-1297` |

- It applies to every state, the focused workspace included (`ws.cpp:1268-1279` has no exception).
- On leave, the indicator returns to its state colours (`ws.cpp:686-692, 1258-1263`).
- An indicator that is animating out does not react (`ws.cpp:653-656`).
- With the setting off, nothing changes on hover in any style (`ws.cpp:649-651, 764`).
- `hover` and `on_hover` in the default dark palette are `#a0ddc0` and `#1d3029` (`REFERENCE.md`, "Values copied so far").

## Labels

What a label says (`ws.cpp:1472-1496`), with `label_source = "id"`, the default:

1. the workspace's `index` when it is above 0;
2. else the leading digits of its `id`, when they form a number above 0;
3. else the leading digits of its `name`, same rule (`ws.cpp:1524-1546`);
4. else its `name`;
5. else its position in the widget, counted from 1.

Then a label that is not all digits is cut to `max_label_chars` code points, default **1** (`ws.cpp:1489-1493`, `lib/util/string_utils.h:393-413`). All-digit labels are never cut, so "10" stays "10" (`ws.cpp:43-46`).

With `label_source = "name"`: the name, else the id (`ws.cpp:1486`), then the same cut.

What that gives per compositor:

| Compositor | Label of workspace 3 | Label of a workspace named "web" | Why |
|---|---|---|---|
| Hyprland | "3" | "w" | `index` is not set (`hyprland_workspace_backend.cpp:1311-1322`); the id is the number, or a non-numeric key for a named workspace, so rule 4 applies and the name is cut to one character |
| Hyprland, named "2:web" | — | "2" | Rule 3: leading digits of the name |
| niri | its position on that output, counted from 1 | **its position**, not "w" | The niri layer sets `index` to niri's `idx` for every workspace it can match to niri's own list (`niri_workspace_backend.cpp:133-203`), so rule 1 applies |
| Mango | "3" | — (tags have no names) | `index`, `id` and `name` are all the tag number (`mango_workspace_backend.cpp:566-576`) |

When a label is shown (`ws.cpp:91-105`): the master switch `show_labels` must be on; the label must not be empty; and, with `labels_only_when_occupied`, the workspace must be occupied or active. There are no other label modes: the reference's "show labels" options are exactly `show_labels`, `label_source`, `max_label_chars` and `labels_only_when_occupied`.

The label's weight is the bar's font weight, the same for active and inactive (`ws.cpp:461-463`).

## Tooltip

Per indicator (`ws.cpp:1498-1522`, `tests/workspaces_widget_test.cpp:15-25`):

- The tooltip is the workspace's **full name**, and only when the indicator does not already show it in full: the name was cut short, or the label is a number, or labels are off.
- A workspace without a name has **no tooltip**. So does one whose visible label equals its name; on Hyprland a numbered workspace's name is normally its number, so it has none while labels are on.
- There is never a tooltip showing the number.
- Shown after 500 ms (`tooltip_manager.cpp:28`).

## Which workspaces are listed

### In the widget

- Source: `CompositorPlatform::workspaces(output)` for the bar's own output (`ws.cpp:199-210`, `compositor_platform.cpp:1454-1467`). The list is used in the order given; the widget does not sort.
- **Empty workspaces are listed** when the compositor reports them (`hide_when_empty` is off by default).
- When the list is empty, the widget hides itself and takes no space (`ws.cpp:240-269`).
- When a new list has no active workspace at all, the update is **ignored** and the previous picture stays (`ws.cpp:234-238`). This covers the moment between two compositor events.
- There is **no fixed-count mode**. Nothing in the widget invents a workspace that the compositor did not report.

### Per compositor

| | Hyprland | niri | Mango |
|---|---|---|---|
| Backend | Hyprland socket (`wayland_workspaces.cpp:135-140`) | `ext-workspace-v1`, with niri's IPC laid over it for index and occupancy (`wayland_workspaces.cpp:177-184, 111-114`; `compositor_platform.cpp:415-416`) | Mango socket (`wayland_workspaces.cpp:141-145`) |
| Per output | Workspaces whose `monitor` is this output (`hyprland_workspace_backend.cpp:88-99`) | Workspaces of the groups that contain this output (`ext_workspace_backend.cpp:272-279`) | The tags of this output (`mango_workspace_backend.cpp:158-170`) |
| Special, scratchpad | **Excluded**: any workspace of kind Special. Old IPC: named `special` or `special:…`; new IPC: type `special` (`hyprland_workspace_backend.cpp:96, 1052-1054, 1095-1101, 1278-1280`) | Workspaces with an empty name are skipped (`ext_workspace_backend.cpp:284`). The protocol's `hidden` state is not read (`ext_workspace_backend.cpp:390-391`) | Nothing filtered |
| Empty ones | Only those Hyprland reports, plus **persistent** workspaces from `workspacerules`, which are listed even before they exist (`hyprland_workspace_backend.cpp:376-454`) | Whatever niri reports | All tags, always |
| Order | Old IPC: by id, ascending, so named workspaces (negative ids) come first. New IPC: named first, newest first, then numbered ascending (`hyprland_workspace_backend.cpp:1282-1309`) | By the protocol's coordinates (`ext_workspace_backend.cpp:289`) | As Mango sends them (`mango_workspace_backend.cpp:164-168`) |
| Occupied | A window is on it (`hyprland_workspace_backend.cpp:610-624`) | A window is on it, from niri's IPC (`niri_workspace_backend.cpp:197, 752-760`) | `client_count > 0` (`mango_workspace_backend.cpp:609`) |
| Urgent | A window on it is urgent; cleared when the workspace is activated (`hyprland_workspace_backend.cpp:925-974`) | The protocol's `urgent` state (`ext_workspace_backend.cpp:391`) | `is_urgent` (`mango_workspace_backend.cpp:608`) |
| Active | The monitor's active workspace (`hyprland_workspace_backend.cpp:625-630`) | The protocol's `active` state (`ext_workspace_backend.cpp:390`) | `is_active` or `active_tags`; several tags can be active at once (`mango_workspace_backend.cpp:607, 614-619`) |

### Switching to a workspace that does not exist yet

The widget never asks for one, because it only lists what exists. What each backend would do if asked:

| Backend | Result | Where |
|---|---|---|
| Hyprland | The request is **sent anyway** for a positive number: `dispatch workspace <n>`, or `dispatch hl.dsp.focus({workspace = "<n>"})` when Hyprland runs a Lua config. An unknown negative id is dropped. What Hyprland then does is Hyprland's behaviour, not in the reference source. | `hyprland_workspace_backend.cpp:43-61` |
| `ext-workspace-v1` (niri) | **Nothing.** Activation needs a protocol handle; with no matching workspace no request is made. | `ext_workspace_backend.cpp:114-128, 157-220` |
| Mango | `viewcrossmon,<tag>,<output>` (or `view,<tag>` without an output name) is sent. Tags always exist. | `mango_workspace_backend.cpp:128-151` |

## Click

- **Left click** on an indicator calls `activateWorkspace(output, workspace)` (`ws.cpp:149-155`). It is the only gesture the indicator handles, and it is reserved: it cannot be rebound (`widget_gesture_defaults.cpp:130-132`).
- There is no check for "already active": clicking the focused workspace sends the request again.
- Right click does nothing: the widget has no binding for it (`widget_gesture_defaults.cpp:77-79`), and the bar's own right-click action does not run over a widget (`bar.cpp:288-291, 366-372`). Middle click opens Settings at this widget (`widget_gesture_defaults.cpp:14-18`); Shelly has no such gesture (`DS-44`).
- An indicator that is animating out takes no clicks (`ws.cpp:645-647`).
- Activation: Hyprland `dispatch workspace <selector>` (`hyprland_workspace_backend.cpp:43-67`); ext-workspace `activate` then `commit`, matching by id, name and coordinates, then id, then first coordinate (`ext_workspace_backend.cpp:157-220`); Mango `viewcrossmon,<tag>,<output>` (`mango_workspace_backend.cpp:136-151`).

## Scroll

| | Reference | Where |
|---|---|---|
| Wheel up | `workspace-switch prev` | `widget_gesture_defaults.cpp:77-79`, `widget_gesture.cpp:105-112` |
| Wheel down | `workspace-switch next` | same |
| Horizontal scroll | unbound | `widget_gesture_defaults.cpp:77-79` |
| Target output | The bar's own output | `bar.cpp:2618-2625`, `application_ipc.cpp:381-388` |
| List stepped through | `workspaces(output)` as the compositor reports it: **empty workspaces are not skipped**, and `hide_when_empty` does not change it | `application_ipc.cpp:389` |
| Wraparound | **None.** At the last workspace "next" does nothing; at the first "prev" does nothing | `application_ipc.cpp:401-411`, `src/cli/schema_msg.h:923-925` |
| No active workspace | "next" goes to the first, "prev" to the last | `application_ipc.cpp:396-398` |
| No workspaces | Nothing | `application_ipc.cpp:390-392` |

The handler's logic (`application_ipc.cpp:394-413`), condensed:

```cpp
const auto active = std::ranges::find(workspaces, true, &Workspace::active);
if (active == workspaces.end()) {
  target = forward ? 0 : workspaces.size() - 1;
} else {
  const auto current = distance(workspaces.begin(), active);
  if (forward) { if (current + 1 >= workspaces.size()) return "ok\n"; target = current + 1; }
  else         { if (current == 0)                     return "ok\n"; target = current - 1; }
}
m_compositorPlatform.activateWorkspace(output, workspaces[target]);
```

**How many steps one scroll makes.** `workspace-switch` is registered as a "cycle" command (`application_ipc.cpp:376`, `src/ipc/ipc_service.cpp:127-134`). With the default `scroll_repeat = "auto"` a cycle command runs **once per scroll gesture**, however many notches the gesture has (`widget_gesture.cpp:74-84`, `widget.cpp:456-475`, `docs/user/bar/actions.mdx:48-54`). A gesture ends after **100 ms** without scroll events, or when the direction reverses (`input_area.cpp:24, 311-314, 336-338`).

Quantisation of the raw events, before that rule (`input_area.cpp:305-354`):

- A wheel that reports detents gives exactly one step per notch (`input_area.h:47-50`, `input_area.cpp:339-343`).
- A touchpad, or a wheel without detents, accumulates: **20 axis units** make one step (`input_area.cpp:18, 327`), and steps are at least **80 ms** apart, the surplus being thrown away (`input_area.cpp:28, 343-347`).
- A reversal clears the accumulator (`input_area.cpp:328-330`).

## Urgent

A flash, blink or pulse: **NOT FOUND**, in the whole of `ws.cpp`. This confirms `WS-16`. The widget has exactly two animations, the length-and-opacity transition (`ws.cpp:1041-1056`) and the Minimal hover fade (`ws.cpp:680-682`); neither depends on `urgent`. The flag is read in four places only: the empty test (`ws.cpp:33`), change detection (`ws.cpp:302`), the fill (`ws.cpp:1556-1558`) and the label colour (`ws.cpp:1568-1570`).

What is drawn: the indicator's fill is the urgent colour (Minimal: the label is), from the moment the compositor sets the flag until it clears it. A change of the flag restyles the indicators without rebuilding them (`ws.cpp:302-304, 344-346`).

A second source of the flag is the reference's "workspace alerts", set by the user through IPC (`workspace-alert-add`); they mark inactive workspaces as urgent and clear when the workspace becomes active (`workspace_alert_service.cpp:54-63`, `compositor_platform.cpp:1463-1465`, `src/app/application_services.cpp:945-953`). Shelly has no such commands.

## Where the reference and the requirements disagree

| Requirement | Reference | What to do |
|---|---|---|
| `WS-05`: styles Pills, Minimal, Circle, Rectangular; default Minimal | Styles `regular`, `minimal`, `focus_hint`; default `regular` | Requirement wins (`[NEW]`). Circle and Rectangular are built from the `regular` rules as shown under "Styles". |
| `WS-13`: Pills are "small dots" with a wider focused pill | `regular` draws full-thickness 16-pixel circles; small 4-pixel dots exist only in `focus_hint`, which cannot label them | See Notes, point 2. |
| `WS-13`: labels "in a contrasting colour" | A fixed "on" role per fill role; `on_surface` text for every role without one | See Notes, point 1. Unreadable for two of the roles `WS-15` offers. |
| `WS-14`: focused, urgent, occupied, empty | Same for the fill. For the label, urgent is tested first | Follow `WS-14` for both fill and label. |
| `WS-12`, `WS-04`: wraparound exists as a setting | No wraparound anywhere | Requirement wins (`[NEW]`). Off, the default, is the reference's behaviour. |
| `WS-10`, `WS-11`: Fixed mode shows and switches to workspaces that do not exist | No such mode; on `ext-workspace-v1` a missing workspace cannot be activated at all | New code in the compositor backends (`ARCH-11`), not a port. |
| `DS-43`: "One wheel notch is one step" | One step per scroll **gesture**: several notches within 100 ms move one workspace | See Notes, point 3. |
| `WS-18`: a named workspace with no number shows the first character of its name | True on Hyprland. On niri every workspace has an index, so a named workspace shows its position | Follows from the label rules above; nothing to change. |
| Tooltip (§6.3): "the workspace's number or full name" | Full name only, and only when the indicator does not already show it; unnamed workspaces have no tooltip | Requirement wins: `WGT-04` wants a tooltip on every widget. |
| `WS-17`: the reference's hover colours | Confirmed: `hover` fill and `on_hover` label; in Minimal, `hover` label plus a 10 % overlay | As the reference. Shelly's state-layer token is 8 % (`DESIGN.md`); use the token (`DS-10`). |
| `WS-08`: "`secondary` in the v5.5 docs" | `secondary`, in source and docs table | Confirmed. |
| `WS-16`: no flash | None | Confirmed. |

## Edge cases to test

- A workspace that is active and urgent at once (possible on Hyprland: an `urgent` event for a window on the active workspace sets the flag, `hyprland_workspace_backend.cpp:925-948`).
- Two-digit labels: "10" is not cut and widens its indicator.
- A named workspace on Hyprland: first character; one named "2:web": "2".
- Workspaces appearing and disappearing while a length animation runs.
- Scroll at the first and last workspace, with and without wraparound; scroll with no active workspace.
- A compositor update with no active workspace: the picture must not flicker.
- No workspaces reported, or the compositor socket lost: the widget takes no space.
- Mango with several tags active: several indicators in the focused colour; "next" steps from the first active one (`application_ipc.cpp:395`).
- Hyprland special workspace open: the regular workspace stays active, the special one is not listed.
- Orientation change between a horizontal and a vertical bar.
- Hover over the focused indicator; hover while an animation runs.
- A fill colour without an "on" role, and a GNOME accent as fill: label must stay readable.

## Dropped, and why

| Reference feature | Why |
|---|---|
| `focus_hint` style, `show_icons`, `colorize_icons` | Not one of the four styles in `WS-05`; `colorize_icons` also needs the theme engine (§1.3) |
| `label_source`, `max_label_chars`, `labels_only_when_occupied` | Not in the `WS` table (`SCOPE-01`); `WS-18` fixes the reference defaults |
| `hide_when_empty` | Not in the `WS` table |
| `monitors`, and the migrated `show_all_outputs` | `MON-02`: each bar shows its own output's workspaces |
| `separator`, `separator_color` | Not in the `WS` table |
| `pill_scale`, `active_pill_size`, `inactive_pill_size` | Not in the `WS` table; fixed to the defaults |
| `focused_output_only` | Not in the `WS` table |
| `change_color_on_hover` as a switch | `WS-17`: always on |
| `capsule_radius` and every other `capsule_*` key | Widget capsules are a non-goal (§1.3) |
| Hex colours and the 20 roles outside `WS-15` | `WS-15` lists the colours offered |
| Rebinding scroll (`[widget.workspaces.actions]`), `scroll_repeat`, middle click to Settings | Custom widget actions are a non-goal (§1.3); `DS-44` is complete |
| IPC `workspace-switch`, `workspace-alert-*`, and workspace alerts | Not in Shelly's IPC list (`SCOPE-01`) |
| labwc occupancy inference, sway, dwl, KDE, Umbriel | Not Shelly's compositors (§1.4) |

## Notes for the port

Points that need a decision are marked **Decide**; they belong in `docs/OPEN_QUESTIONS.md`.

1. **Decide: label colour on fills without an "on" role.** The reference gives `on_surface` text to every fill role that has no "on" partner (`ws.cpp:1603-1623`). `WS-15` offers four such roles. On `surface_container` and `outline_variant` that works. On **`on_surface` the label is the same colour as the fill**, and on `on_surface_variant` it is light text on a light-grey fill. The GNOME accents are fixed colours and get black or white by luminance (`color.cpp:199-201`), which is always readable. `WS-13` says "contrasting"; the simplest rule that keeps the reference's result where it is good is: "on" role for Primary, Secondary, Tertiary and Error; the luminance rule for everything else.
2. **Decide: what "small dots" means in Pills.** The reference's `regular` style, which Pills otherwise matches, draws inactive workspaces as full-thickness circles (16 px) that can hold a label. Its 4 px dots belong to `focus_hint`, where inactive workspaces never have labels. `WS-13` wants both "small dots" and labels inside that make indicators grow. The numbers in "Geometry" are the `regular` ones; if the dots are to be smaller than the focused pill's thickness, that is a design choice with no reference value.
3. **Decide: scroll steps.** The reference moves one workspace per scroll gesture; three fast notches move one workspace. `DS-43` says one notch is one step, and §4.5 also says "Scroll directions and step sizes follow the reference". The two cannot both hold for a mouse wheel. For a touchpad the reference is stricter than `DS-43` needs: steps are quantised (20 units per step, at most one per 80 ms), and then only the first step of a continuous swipe switches workspace.
4. **The empty colour is drawn at 55 % alpha**, whatever colour is chosen (`ws.cpp:1562-1564`). With the default, empty and occupied are the same colour and differ only by that alpha. In Minimal the label carries it. This is a hard-coded value in the reference; in Shelly it needs a token (`DS-10`).
5. **Sizes do not follow the bar's thickness.** Thickness is the bar's glyph size (16 at scale 1), the label is 11 px in the filled styles and 14 px in Minimal. Shelly has a bar font size (`BAR-05`) instead of a scale. The reference's proportions are: thickness = glyph size; filled-style label = 11/14 of the bar's text size; Minimal label = the bar's text size; gap = 4; padding = 0.6 × thickness in total. Those ratios are arithmetic on the cited constants, not something the reference states.
6. **Rectangular has no reference radius.** Pick a radius token; the reference clamps any radius to half the shorter side.
7. **Circle grows too.** With the reference's fit rule a circle holding "10" becomes a short pill. `WS-13` says indicators grow to fit, so this is intended, but "equal circles" holds only for single-digit labels.
8. **Hover is not animated in the filled styles**, and it also replaces the focused colour. Shelly's motion token (120 ms hover) may be applied; the reference value is "instant".
9. **The widget must not take the bar's generic hover tint** (`DS-40`): the reference opts out (`ws.h:64`) because each indicator has its own hover.
10. **Fixed mode needs care per compositor.** Hyprland accepts a request for a missing numbered workspace; `ext-workspace-v1` cannot express one; Mango's tags always exist. Hyprland lists its persistent workspaces even when empty, which is the nearest thing the reference has to a fixed set. In Fixed mode, a workspace the compositor does not report is by definition empty and not urgent.
11. **Fixed mode and labels.** The label rules above need a compositor workspace. For slots 1 to N in Fixed mode the label is the slot number; match a slot to a compositor workspace by the same numeric identity the reference uses (index, else leading digits of id, else of name).
12. **`active` is per output.** Each bar draws its own output's active workspace as focused, even when keyboard focus is on another monitor. That is the reference default (`focused_output_only = false`) and what `MON-02` implies.
13. **Ignore an update with no active workspace** (`ws.cpp:234-238`). Without this guard the focused pill collapses and re-grows on every workspace switch on compositors that send "deactivate" and "activate" separately.
14. **Hyprland with a Lua config** needs the other dispatcher syntax (`hyprland_workspace_backend.cpp:56-60`).
15. **Labels on vertical bars stay upright.** Do not use `RotatedBin` here; rotation is for the active-window title only (`AW-05`).

## Resolved in M1

| Note | Decision |
|---|---|
| 1 (label colour) | D77: the "on" partner for the four accents, otherwise the more readable of light and dark |
| 2 (small dots) | D76: dots when labels are off, one-glyph circles when on; to confirm (Q11) |
| 3 (scroll steps) | D73: one workspace per notch; to confirm (Q9) |
| 4, 5, 6, 7, 8 (sizes, radius, hover) | D76, D77: sizes follow the bar's text size; Rectangular radius 4 px; empty colour at 55 %; hover fades over the hover duration |
| 10, 11 (Fixed mode) | D64, and `compositor::build_indicators` |
| 12 (`active` per output) | D65 |
| 13 (update without an active workspace) | D79 |
| Tooltip | D78: always one |
