# Parity: Bar

Parity record for the bar (`REF-10`): every `[bar.*]` setting of the reference, the layout of the three lanes, vertical bars, how font size and weight reach the widgets, the hover highlight (`DS-40`), bar tooltips (`DS-41`), the conversion of wheel and touchpad scrolling into steps (`DS-43`), and auto-hide with smart auto-hide (`BAR-14`, `BAR-15`). It serves `BAR-01` to `BAR-17`. Reference version: Noctalia **5.5.0**. Individual widgets have their own parity files; this file holds only what the bar does for all of them.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `schema` | `src/config/schema/config_schema_bar.cpp` |
| `types.h` | `src/config/config_types.h` |
| `bar.cpp` | `src/shell/bar/bar.cpp` |
| `widget.cpp`, `widget.h` | `src/shell/bar/widget.cpp`, `widget.h` |
| `tooltip.cpp` | `src/shell/tooltip/tooltip_manager.cpp` |
| `input_area.cpp` | `lib/render/scene/input_area.cpp` |
| `style.h` | `lib/ui/style.h` |
| `index.mdx` | `docs/user/bar/index.mdx` |
| `gui` | `src/shell/settings/settings_registry_bar.cpp` |

| File | Read | What it holds |
|---|---|---|
| `src/config/schema/config_schema_bar.cpp`, `ranges.h` | in full | Keys, clamp ranges |
| `src/config/config_types.h` | lines 1 to 262, 410 to 495 | `BarConfig` defaults, `WidgetBarCapsuleSpec`, `CommonWidgetOptions` |
| `src/config/config_types.cpp` | lines 341 to 400, 562 to 641 | Capsule spec, per-widget scale, common widget options |
| `src/config/config_service.cpp` | lines 222 to 264, 1800 to 1866 | Parsing of `[bar.*]`, `position`, `monitor`, `order` |
| `src/config/config_validate.cpp` | lines 764 to 823 | Validation of `[bar.*]` |
| `lib/ui/style.h` | in full | Sizes, durations |
| `docs/user/bar/index.mdx` | in full | User documentation |
| `example.toml` | lines 409 to 458 | `[bar.main]`. Its values are an example, not the defaults (`margin_ends = 180`, `margin_edge = 10`). |
| `src/shell/bar/bar.cpp` (4428 lines) | lines 40 to 2102, 2265 to 2406, 2486 to 3945 | Geometry, lane layout, hover, auto-hide, scene, pointer events |
| `src/shell/bar/bar.h`, `bar_instance.h`, `bar_reserved_zone.h` | in full (`bar.h` from line 60) | State per bar, exclusive zone |
| `src/shell/bar/widget.h`, `widget.cpp` | in full | Widget base: hover box, gestures, scroll, glyph and value layout |
| `src/shell/bar/widget_gesture.h`, `.cpp`, `widget_gesture_defaults.cpp`, `widget_action_dispatcher.h` | in full | Gestures, default actions, scroll repeat |
| `src/shell/tooltip/tooltip_manager.cpp`, `tooltip_placement.h` | in full | Tooltips |
| `lib/render/scene/input_area.cpp` | in full | Scroll accumulator |
| `lib/render/scene/input_area.h`, `input_dispatcher.cpp`, `lib/wayland/wayland_seat.cpp` | scroll and hover parts | Axis events, gesture target |
| `lib/render/animation/animation_manager.cpp`, `animation.cpp` | first 55 lines; easing functions | Duration scaling, curves |
| `src/shell/settings/settings_registry_bar.cpp` | in full | Groups and slider ranges of the reference's Settings GUI |
| `src/app/application_ui.cpp`, `application_services.cpp` | the callbacks that drive the bar | Auto-hide suppression, re-evaluation triggers |
| `src/shell/bar/widgets/volume_widget.cpp` | lines 30 to 150 | Taken as the model of a glyph plus value widget |

**Not read:** `bar.cpp` lines 2104 to 2264 (popup parents, surface rectangles), 2408 to 2485 (`syncInstances`) and 3945 to 4428 (IPC commands); `bar_corner_shape.h`; `widget_action.*`; `lib/ui/controls/flex.cpp` (the layout engine); `InputDispatcher::findInputAreaAt`; `ui/surface_shadow.h`; the layer-surface wrapper.

## Settings

Bars are named: `[bar.<name>]` (`src/config/config_service.cpp:1808-1823`). Shelly has one `[bar]`. The parser clamps a number to its range (`src/config/schema/ranges.h:6-9`). In the Source column, `S:` is a line of `schema` and `T:` a line of `types.h`.

| Key | Type | Default | Range or values | Meaning | Source | Shelly |
|---|---|---|---|---|---|---|
| `position` | string | `"top"` | `top`, `bottom`, `left`, `right`. No check of the value was found (validation only asks for a string); any other string behaves as top. | Screen edge | `src/config/config_service.cpp:1820`; `src/config/config_validate.cpp:784-786`; T:183; `bar.cpp:407-419` | **Kept**, `BAR-02` |
| `enabled` | bool | `true` | | Create this bar | S:164; T:184 | Dropped: not in §6.2; the bar always exists |
| `auto_hide` | bool | `false` | | Slide out when the pointer leaves, reveal from the edge | S:165; T:185 | **Kept** as `autohide = "on"`, `BAR-07`, `BAR-14` |
| `auto_hide_delay_ms` | int | `0` | 0 to 600000 (GUI step 1000) | Wait after the pointer leaves before hiding | S:166; `ranges.h:38`; T:186 | Not a setting; fixed at 0 (`BAR-14`) |
| `smart_auto_hide` | bool | `false` | | Hide while the active workspace has windows | S:167; T:187 | **Kept** as `autohide = "smart"`, `BAR-07`, `BAR-15` |
| `show_on_workspace_switch` | bool | `true` | | With either auto-hide mode: reveal briefly when the active workspace changes | S:168; T:189 | Not a setting; fixed on (`BAR-14`) |
| `reserve_space` | bool | `true` | | Keep a layer-shell exclusive zone | S:169; T:192 | Not a setting; `BAR-13`, `BAR-14`; see point 1 |
| `auto_hide_reserve_space` | bool | `false` | | With auto-hide: keep the zone only while the bar is shown | S:170; T:188 | Not a setting; see point 1 |
| `layer` | string | `"top"` | `top`, `overlay`; anything else warns and keeps the default | Layer-shell layer | S:105-121, 171; T:193 | Dropped: `BAR-10` fixes `top` |
| `thickness` | int | `34` | 10 to 300 (GUI slider 10 to 120) | Size across the bar, px | S:22, 172; T:194; `style.h:7`; `gui:101-104` | **Kept**, `BAR-01`; range narrowed to 24 to 64 |
| `background_opacity` | float | `1.0` | 0.0 to 1.0 | Alpha of the bar background | S:26, 173; T:195 | **Kept**, `BAR-03` |
| `compositor_blur` | bool | `true` | | Publish a blur region (`ext-background-effect-v1`) | S:174; T:196 | Dropped: not in §6.2 |
| `border` | colour | `outline_variant` | role name or hex | Colour of the inside outline | S:175; T:198 | Dropped: not in §6.2 |
| `border_width` | float | `0.0` | 0 to 20 | Outline width; 0 draws none | S:27, 176; T:199 | Dropped: not in §6.2 (the default draws none) |
| `radius` | int | `12` | 0 to 500 | Sets all four corners | S:23, 124-143, 177; T:200; `style.h:16` | Dropped: `BAR-10` square corners |
| `radius_top_left`, `radius_top_right`, `radius_bottom_left`, `radius_bottom_right` | int | `12` | 0 to 500 | One corner each | S:178-181; T:201-204 | Dropped: `BAR-10` |
| `concave_edge_corners` | bool | `true` | | Carve the corners at the screen edge inwards | S:182; T:205 | Dropped: `BAR-10` |
| `margin_ends` | int px, or string `"N%"` | `100` | percentage 0 to 49; pixel range NOT FOUND (the `LengthSpec` field helper is in `config_schema_fields.h`, not read) | Inset from each end of the bar | S:183; `ranges.h:43`; T:208 | Dropped: `BAR-10` full length, so 0 |
| `margin_edge` | int | `0` | none | Gap to the screen edge; above 0 the bar floats | S:184; T:209 | Dropped: `BAR-10` flush |
| `margin_opposite_edge` | int | `0` | none | Extra reserved space on the inner side | S:185; T:210 | Dropped: not in §6.2 |
| `padding` | int | `14` | none in the parser (GUI 0 to 80) | From each end of the bar to the start and end lanes | S:186; T:211; `gui:130-134` | Not a setting; Shelly takes it from its tokens (`DS-10`) |
| `widget_spacing` | int | `6` | none in the parser (GUI 0 to 32) | Gap between widgets in a lane | S:187; T:212; `gui:244-248` | Not a setting; token |
| `shadow` | bool | `true` | | Cast the global shell shadow | S:188; T:213 | Dropped: not in §6.2 |
| `contact_shadow` | bool | `false` | | Gradient between an attached panel and the bar | S:189; T:214 | Dropped: Shelly has no attached panels |
| `panel_overlap` | int | `1` | -2 to 3 | Overlap of an attached panel | S:24, 190; T:218 | Dropped: same |
| `capsule_thickness` | float | `0.76` | 0.1 to 1.0 | Capsule size across the bar, as a fraction of `thickness` | S:25, 191; T:219 | Dropped (capsules are a non-goal). **Its default sizes the hover pill**, see Hover highlight. |
| `scale` | float | `1.0` | 0.5 to 4.0 | Scale of glyphs and base text size | S:28, 192; T:220 | Dropped: replaced by `BAR-05` |
| `font_scale` | float | `1.0` | 0.2 to 2.5 | Text only | S:193; `ranges.h:39`; T:221 | Dropped: replaced by `BAR-05` |
| `font_weight` | int | `500` | none in the parser; the documentation says 100 to 1000; the GUI offers twelve named weights | Weight of widget label text | S:194; T:222; `index.mdx:50`; `src/shell/settings/font_weight_i18n.h:15-28` | **Kept**, `BAR-06`; limited to 400, 500, 600, 700 |
| `font_family` | string, optional | unset | | Typeface; unset inherits `[shell] font_family` | S:195; T:224 | Dropped: one family for all surfaces (`APP-01`, `DS-12`) |
| `start` | list of strings | `["launcher", "wallpaper", "workspaces"]` | widget names, `group:<id>` | Start lane | S:196; T:225 | **Kept**, `BAR-08`; default from Appendix B |
| `center` | list of strings | `["clock"]` | | Centre lane | S:197; T:226 | **Kept**, `BAR-08` |
| `end` | list of strings | `["media", "tray", "notifications", "clipboard", "network", "bluetooth", "volume", "brightness", "battery", "control-center", "session"]` | | End lane | S:198; T:227-229 | **Kept**, `BAR-08`; default from Appendix B |
| `capsule` | bool | `false` | | Give every widget a capsule | S:199; T:231 | Dropped: non-goal |
| `capsule_fill` | colour | `surface_container` | | | S:200; T:232 | Dropped: non-goal |
| `capsule_foreground` | colour, optional | unset | | | S:201; T:234 | Dropped: non-goal |
| `color` | colour, optional | unset | | Default label and icon colour of the widgets. **Not the bar background.** | S:202; T:237 | Dropped: not in §6.2; see point 7 |
| `icon_color` | colour, optional | unset | | Default icon colour | S:203; T:240 | Dropped: not in §6.2 |
| `capsule_group` | array of tables | none | keys `id`, `enabled`, `members`, `fill`, `border`, `border_width`, `foreground`, `padding`, `radius`, `opacity`, `accordion`, `accordion_direction`, `accordion_duration`, `accordion_delay_ms`, `widget_spacing` | Several widgets in one capsule | S:70-102, 204-207; T:36-61 | Dropped: non-goal |
| `capsule_padding` | float | `6` | 0 to 48 | Padding inside a capsule | S:29, 208; T:243; `style.h:33` | Dropped. **Its default is the hover pill's padding.** |
| `capsule_radius` | float, optional | unset: a full pill | 0 to 80 | | S:32, 209; T:245 | Dropped. Unset is what the hover pill uses. |
| `capsule_opacity` | float | `1.0` | 0 to 1 | | S:210; T:247 | Dropped: non-goal |
| `capsule_border` | colour, optional | unset | `""` means none | | S:35-68, 211; T:249-250 | Dropped: non-goal |
| `capsule_border_width` | float | `1.0` | 0 to 8 | | S:212; `ranges.h:40`; T:252 | Dropped: non-goal |
| `hover_highlight` | bool | `true` | | Tint the widget under the pointer | S:213; T:254 | Not a setting; always on (`DS-40`, `BAR-16`) |
| `show_tooltip` | bool | `true` | | Default of each widget's `show_tooltip` | S:214; T:256 | Not a setting; always on (`DS-41`, `WGT-04`) |
| `dead_zone.actions` | table, gesture to action | empty; built in: right click opens the control center | | Actions for the parts of the bar no widget covers | S:145-151, 215; T:167-176; `src/shell/bar/widget_gesture_defaults.cpp:20-23` | Dropped: custom actions and the control center are non-goals |
| `dead_zone.click_through` | bool | `false` | | Let clicks outside widgets reach the window below | S:148; T:173 | Dropped: not in §6.2 |
| `actions` | table | empty | | Bindings for every widget on the bar | S:216; T:181 | Dropped: non-goal |
| `[bar.<name>.monitor.<match>]` | table | none | most keys above | Overrides per monitor | S:221-327; `src/config/config_service.cpp:1826-1840` | Dropped: non-goal |
| `[bar] order` | list of strings | none | | Order in which the bars are created | `src/config/config_service.cpp:1845-1865` | Dropped: multiple bars are a non-goal |

Shelly's own bar settings have no counterpart in the reference: `BAR-04` Colour (the reference always paints the palette's `surface` role, `bar.cpp:3626`) and `BAR-05` Font size (the reference has the two scales instead).

## The bar surface

| Aspect | Reference | Source |
|---|---|---|
| Surfaces | One layer surface per bar and output | `bar.cpp:2486-2548`; `index.mdx:8` |
| Namespace | `noctalia-bar-<name>`. Shelly must use its own (`REF-22`). | `bar.cpp:2508` |
| Anchors | top: top, left, right. bottom: bottom, left, right. left: top, bottom, left. right: top, bottom, right. | `bar.cpp:407-419` |
| Size | `thickness` across the bar, stretched along the edge by the anchors. Shadow bleed, the concave bulge and the auto-hide gutter are added where they apply; all are 0 in Shelly's configuration. | `bar.cpp:657-724` |
| Exclusive zone | `thickness + min(margin_edge, shadow bleed) + margin_opposite_edge`; 0 without `reserve_space`. For Shelly: `thickness`. | `src/shell/bar/bar_reserved_zone.h:11-35`; `bar.cpp:722` |
| Keyboard | The bar never takes keyboard focus | `src/shell/bar/widget_gesture.h:12-14` (comment) |
| Background | Role `surface` with alpha `background_opacity`. Widgets are separate nodes and stay opaque (`BAR-03`). The same opacity also scales the shadow. | `bar.cpp:3624-3643`, `3289-3298`, `939-946` |
| Input region | The bar's visual rectangle | `bar.cpp:3320-3330` |

## Lane layout

All of it is `layoutBarSections`, `bar.cpp:993-1473`. "Main axis" is along the bar.

**Structure.** Three clipping slots, each holding one flex container ("section") that runs along the bar, centres its children across it and separates them by `widget_spacing` (`bar.cpp:3551-3575`). The slots sit inside a clip node the size of the bar (`bar.cpp:3542-3544`, `3651-3654`).

**Padding at the ends.** The content area is the bar length minus `padding` (14) at each end (`bar.cpp:1181-1184`). When `margin_ends` is 0 and `padding` is above 0, which is Shelly's case (`BAR-10`), the reference moves that padding **inside** the start and end sections and extends the hit target of the first and the last widget over it, so that a click in the very corner of the screen still reaches the widget (`bar.cpp:1177-1180`, `1221-1232`, `1441-1472`).

**Centre lane.** It takes its natural width, capped at the content area, and is centred on the content area: `start = contentStart + round((contentSpan - width) / 2)` (`bar.cpp:1269-1273`). The padding is the same at both ends, so this is the bar's midpoint, independent of the other lanes (`BAR-11`). A widget with `anchor = true` in the centre lane is pinned to the midpoint instead of the lane as a whole (`bar.cpp:1238-1268`); Shelly does not have it.

**Start and end lanes.** The start slot runs from the content start to the centre slot; the end slot from the centre slot (rounded up to a whole pixel) to the content end (`bar.cpp:1275-1283`). The start section is justified to the start, the end section to the end (`bar.cpp:1234-1236`, `1320-1327`). The three slots tile the bar, so lanes never overlap.

**Centre lane empty.** The end lane is given its natural width first, the start lane what is left (`bar.cpp:1284-1305`). The comment gives the reason: the end lane holds the way into the settings.

**Overflow.** The bar does not shrink or ellipsise anything. Each slot clips its lane (`bar.cpp:1186-1195`):

| Lane too long | What is cut |
|---|---|
| Start | Its inner end; the first widgets stay |
| End | Its inner end; the section is placed at `floor(slot - width)`, so the last widgets stay reachable (`bar.cpp:1206-1208`, `1324-1326`) |
| Centre wider than the whole content area | Both sides equally (`bar.cpp:1270-1272`); the start and end slots then have no width |

A widget limits its own length where it needs to (the active-window widget has a maximum width, `src/shell/bar/widgets/active_window_widget.cpp:87`; that belongs in its parity file).

**Across the bar.** Each section is centred on the thickness, on whole pixels (`bar.cpp:1310-1328`). Every input area in a lane has its hit target extended to the full thickness of the bar, so the pointer can rest on the screen edge and still be on the widget (`bar.cpp:171-212`, `1330-1333`).

**Hidden widgets.** A widget that hides itself also leaves the layout (for example `src/shell/bar/widgets/volume_widget.cpp:83-90`). How the flex container then treats the gap was not read (`lib/ui/controls/flex.cpp`).

**Not scaled.** `padding` and `widget_spacing` are used as written; the bar's `scale` does not touch them (`bar.cpp:3487-3488`).

## Vertical bars

`position` `left` or `right` (`bar.cpp:2692`, `3498`).

- The sections run top to bottom; everything in "Lane layout" holds with the axes swapped (`bar.cpp:3563`).
- A widget is not told the orientation. It receives the bar's width and height and concludes `vertical = height > width` (`src/shell/bar/widgets/volume_widget.cpp:64`).
- Glyph and value are stacked, glyph first, each centred across the bar. The gap between them is 4 px on a horizontal bar and **0** on a vertical one unless the widget sets one (`widget.cpp:259-300`; `widget.h:194-201`; `src/shell/bar/widgets/volume_widget.cpp:72-78`).
- Text changes, widget by widget: the label uses 13 px instead of 14 (`style.h:37-38`; `volume_widget.cpp:146`); a percentage loses its sign, "42" for "42%" (`volume_widget.cpp:147`); the network label is cut to three characters (`src/shell/bar/widgets/network_widget.cpp:324-325`; Shelly hides it, `NET-02`); the clock uses `vertical_format` (see `clock.md`).
- Tooltips open beside the bar (see Tooltips).
- Nothing in `bar.cpp` rotates text. The rotated active-window title of `BAR-12` is that widget's business.

## Font, weight and glyph size

| What | Value | Source |
|---|---|---|
| Label text | 14 px × content scale × font scale | `style.h:38`; `widget.h:112`; `src/shell/bar/widgets/volume_widget.cpp:49` |
| Label text on a vertical bar | 13 px × the same | `style.h:37`; `volume_widget.cpp:146` |
| Glyph | 16 px × content scale. `font_scale` does **not** touch it. | `style.h:34`; `volume_widget.cpp:40` |
| Ratio of glyph to text | 16 : 14 (about 1.14) at `font_scale = 1` | the two rows above |
| Content scale | bar `scale` × widget `scale` (the latter clamped to 0.2 to 2.5) | `src/config/config_types.cpp:562-585` |
| Font scale | bar `font_scale` × widget `font_scale` (clamped to 0.2 to 2.5) | `src/config/config_types.cpp:587-610` |
| Weight | bar `font_weight`, cast to the renderer's weight; a widget's own integer `font_weight` replaces it | `bar.cpp:2590`, `2617`; `src/config/config_types.cpp:631-634`; `widget.cpp:346-347` |
| Family | bar `font_family`, else `[shell] font_family`; a widget's own `font_family` replaces it | `bar.cpp:2591-2593`; `widget.cpp:348-353` |
| Colour | Label: widget `color`, else bar `color`, else `on_surface`. Glyph: widget `icon_color`, else the same chain. | `bar.cpp:2631-2644`; `widget.cpp:34-54` |

Glyphs come from the icon font and have no weight. For Shelly, `BAR-05` gives the text size directly; to keep the reference's proportion the glyph is `font_size × 16 / 14`.

## Hover highlight (`hover_highlight`, `DS-40`)

Shelly has no capsules, so only the reference's path for widgets without a capsule matters. It draws a "ghost pill".

| Aspect | Reference | Source |
|---|---|---|
| Colour | The widget's own foreground: widget `color`, else bar `color`, else `on_surface`. Shelly has neither key, so: the widget's text colour. | `bar.cpp:2716`, `3050`, `2631-2637`; `widget.cpp:34-45` |
| Alpha | 0.10 at full strength, multiplied by the animation progress and by the colour's own alpha | `bar.cpp:423`, `3057`; `lib/ui/palette.h:99-103` |
| Shape | A rounded rectangle with radius `min(width, height) / 2`: a full pill | `bar.cpp:1371`; `widget.cpp:76-82` |
| Size across the bar | `max(1, round(thickness × 0.76))`: 26 px on a 34 px bar, so 4 px clear of each edge | `bar.cpp:1000`, `1364-1365`; T:219 |
| Size along the bar | The widget's extent plus 6 px × content scale on each side; no padding when the widget has no extent | `bar.cpp:1362-1365`; `src/config/config_types.cpp:353`; `style.h:33` |
| Position | Centred on the widget across the bar | `bar.cpp:1366-1369` |
| Layer | A node above the bar background and below the widgets, outside the lanes: it is not clipped by a lane and takes no part in layout | `bar.cpp:3546-3549`; `src/shell/bar/bar_instance.h:98-100` |
| Layout | Unchanged. The pill of a widget reaches 6 px into the 6 px gap on either side, so neighbouring pills would overlap; only one is ever lit. | `index.mdx:238`; the rows above |
| Animation | Progress from its current value to 1 or 0 in 100 ms, ease-out cubic (`1 - (1 - t)^3`), the same in both directions. Hidden below 0.001. | `bar.cpp:3052-3058`; `style.h:9`; `lib/render/animation/animation.cpp:24-27` |
| Global motion | The duration is divided by the shell's animation speed, and is instant with motion disabled | `lib/render/animation/animation_manager.cpp:15-47` |
| Trigger | The pointer enters any input area of the widget. The area counts across the full thickness of the bar and, along it, 6 px beyond the widget on each side (the pill's extent). | `bar.cpp:1490-1497`, `3028-3043`, `1372-1382`, `171-212` |
| What keeps it on | Only the pointer. It fades out when the pointer moves to another widget, to empty bar or off the bar. | `bar.cpp:3584-3594`, `3861-3865` |
| Widgets without it | Not interactive (`interactive = false`), spacers, and widgets that light their own items: workspaces, taskbar, tray | `bar.cpp:2708-2723`, `2804-2813`; `widget.h:78`; `src/shell/bar/widgets/workspaces_widget.h:64` |
| Cursor | A pointing hand over a widget with a button action | `widget.cpp:423-426` |

**NOT FOUND:** anything that keeps the tint while the widget's panel is open. `updateWidgetHoverHighlight` (`bar.cpp:3028-3043`) is called only from the hover-change callback, and a search of `src/shell/bar` for panel-open checks found only an unrelated one in `notification_widget.cpp:88`. The second sentence of `DS-40` is Shelly's own (point 2).

## Tooltips (`DS-41`)

| Aspect | Reference | Source |
|---|---|---|
| Delay | 500 ms after the pointer settles on a widget; restarted when it moves to another widget meanwhile | `tooltip.cpp:28`, `279-287` |
| Moving on while one shows | The tooltip moves to the new widget at once, with no new delay | `tooltip.cpp:288-298`, `316-340` |
| Side | Into the screen: below a top bar, above a bottom bar, right of a left bar, left of a right bar | `src/shell/tooltip/tooltip_placement.h:9-20`; `bar.cpp:3584-3587`; `index.mdx:10` |
| Anchor | The hovered widget's **own box**, not the bar: a 1 px strip on the side that faces the screen | `tooltip.cpp:98-112`, `127-174` |
| Offset | 8 px from that box (`+8` below, `-8` above, `-8` left, `+8` right). On a 34 px bar an 18 px tall widget ends 8 px short of the bar's edge, so the tooltip touches the bar. | `tooltip.cpp:114`, `135`, `145`, `155`, `165`; `style.h:25` |
| Alignment | Centred on the widget along the bar (a consequence of the positioner's anchor and gravity; the reference computes no x itself) | `tooltip.cpp:133-146` |
| At the screen end | Slides along the bar to stay on screen; never flips to the other side | `tooltip.cpp:136`, `146`, `156`, `166` |
| Surface | A popup of the bar's layer surface, without a grab and with an empty input region. A layer surface can have only one popup at a time. | `tooltip.cpp:405-413`, `430`, `360-361` |
| Text | 13 px, `on_surface`, at most 280 px wide and three lines | `tooltip.cpp:29-30`, `40-48`, `643`; `style.h:37` |
| Box | Fill `surface`, 1 px border `outline_variant`, radius 6; padding 12 px left and right, 8 px above and below | `tooltip.cpp:32-35`, `694-702`; `style.h:14`, `18`, `25-26` |
| Table form | A tooltip can also be rows of key and value: key in `secondary`, value right-aligned in a monospace face, 12 px between columns | `tooltip.cpp:656-676`, `719-780` |
| Animation | Fade in 0 to 1 in 100 ms, ease-out quadratic; fade out the same, then the popup is destroyed. No movement. | `tooltip.cpp:473-490`, `803-815` |
| Live update | When a widget changes its tooltip while it shows, the content is replaced in place | `tooltip.cpp:277`, `542-576`; `input_area.cpp:125-130`, `176-181` |

Suppressed when:

- the bar's or the widget's `show_tooltip` is false, or the widget is not interactive (`bar.cpp:1511-1514`; `src/config/config_types.cpp:617`, `628`; `widget.cpp:103-107`);
- **a panel opened from a bar widget is open**: opening one dismisses the tooltip and blocks all bar tooltips until the panel is gone (`bar.cpp:2788-2790`; `tooltip.cpp:255-272`; `src/shell/panel/panel_manager.cpp:1656`). After it closes, a pointer still resting on a widget gets its tooltip only after the normal delay (`bar.cpp:1943-1957`; `src/app/application_ui.cpp:726-729`);
- the widget has no tooltip, or its text is empty (`tooltip.cpp:229-240`, `396-400`);
- the pointer leaves (`tooltip.cpp:239`).

Shelly's Tooltip component (`docs/design/DESIGN.md`) has its own fill and padding; those tokens stand (`DS-10`). What is copied is delay, side, offset rule and suppression.

## Scroll on bar widgets (`DS-43`)

Three stages.

**1. The seat turns an axis event into "lines"** (`lib/wayland/wayland_seat.cpp`): `axis_value120 / 120` (`:59`, `414-425`); else `axis_discrete` (`:399-412`); else, for a wheel source that sent neither, `value / 15` (`:61`, `439-447`). A touchpad has no lines. `axis_stop` increments a counter that marks the end of a gesture (`:390-397`).

**2. The dispatcher picks the target.** The area under the pointer at the first event keeps the whole gesture, until the pointer moves or no axis event arrives for 1000 ms (`lib/render/scene/input_dispatcher.cpp:18-21`, `128-130`, `330-379`).

**3. The area turns lines and values into steps** (`input_area.cpp:279-369`; constants at `:15-28`):

```
if 100 ms have passed since the last axis event, or the pointer entered or left,
   or axis_stop was seen:      reset accumulator, last direction, last step time
delta = lines != 0 ? lines : value / 20
if delta and accumulator have opposite signs:  accumulator = 0
accumulator += delta;  n = trunc(accumulator);  accumulator -= n
if n == 0:  no step
first   = no step yet in this gesture, or the direction changed
counted = wheel source and (value120 != 0 or discrete != 0)
if not counted and not first and less than 80 ms since the last step:
    accumulator = 0;  no step
else:
    one step in the direction of n
```

- A wheel notch is one step however the compositor scales the value. A high-resolution wheel adds fractions until a whole notch has turned.
- A touchpad needs 20 axis units for a step (a wheel notch is 15: "a bit more so touchpad swipes step deliberately", `input_area.cpp:15-18`) and gives at most one step per 80 ms. Surplus distance is thrown away, not saved.
- One event never yields more than one step (`input_area.cpp:305`, `349`).
- Negative is up or left (`src/shell/bar/widget_gesture.cpp:105-117`).

**What a widget does with a step** (`widget.cpp:456-468`):

- With less than a whole step the event is still reported as consumed when the widget has a scroll action, so that a half-finished flick does not leak to the bar.
- `scroll_repeat` (per widget, default `auto`; `src/config/config_types.cpp:638`; `src/shell/bar/widget_gesture.cpp:61-84`): with `auto`, an action that steps through an ordered set runs **once per gesture**, on the first step only; any other action runs on **every step**. `gesture` and `steps` force one or the other.
- "Steps through an ordered set" are the commands registered with `bindCycle` (`src/ipc/ipc_service.cpp:127-134`): `workspace-switch` and `keyboard-layout-cycle` (`src/app/application_ipc.cpp:376`, `417`), `taskbar-cycle` (`bar.cpp:4390`), `power-cycle` (`src/dbus/power/power_profiles_service.cpp:339`), `media` (`src/dbus/mpris/mpris_service.cpp:742`). A search of `src` for `bindCycle` found no others; volume and brightness are not among them.

So in the reference: volume and brightness move one step per notch, and at most 12.5 steps a second on a touchpad. Workspaces move one step per gesture: wheel notches less than 100 ms apart count as one, a touchpad swipe counts as one however long it is.

Default scroll directions (`src/shell/bar/widget_gesture_defaults.cpp:35-39`, `77-79`, `84-89`): up is `volume-up` and `brightness-up`; on workspaces up is `workspace-switch prev`, down is `next`.

The same accumulator serves scrolling over empty bar (`bar.cpp:380-405`); Shelly has no action there.

## Auto-hide and smart auto-hide (`BAR-14`, `BAR-15`; a later milestone)

### Modes

`auto_hide` and `smart_auto_hide` are two booleans. Either makes the bar an auto-hide bar (T:191). With both set, smart wins (`bar.cpp:70-75`; `index.mdx:198`). The reference's Settings GUI shows them as one control with three values (`gui:37-42`), which is what `BAR-07` has.

### Mechanism

- The layer surface stays mapped at full size. The bar's content is moved inside it: offset = hidden offset × (1 - visibility), visibility running from 0 to 1 (`bar.cpp:3380-3393`). The hidden offset is the content's extent towards the edge plus 4 px (`bar.cpp:49`, `907-922`). It is a slide; nothing fades.
- **Hidden:** the input region is a strip 3 px deep along the screen edge (`bar.cpp:48`, `138-157`). **Shown:** the whole surface, as soon as the pointer is inside, a popup of the bar is open, visibility is above 0.5, or smart mode pins the bar (`bar.cpp:3311-3318`).
- A bar starts hidden in On mode, and in Smart mode unless it is pinned (`bar.cpp:3596-3607`).

### Reveal and hide

| Event | Behaviour | Source |
|---|---|---|
| Pointer enters the surface (the strip) | Reveal at once: visibility to 1 in 200 ms, ease-out cubic. A pending hide is cancelled. There is no reveal delay. | `bar.cpp:3840-3859`, `3333-3378`; `style.h:10` |
| Pointer leaves | Hide: visibility to 0 in 200 ms, ease-in quadratic (`t²`). Afterwards the input region shrinks to the strip. | `bar.cpp:3861-3875`, `3453-3476` |
| `auto_hide_delay_ms` above 0 | On mode only: a single timer of that length runs first; when it fires the bar hides unless the pointer is back, a popup is open or hiding is suppressed. Default 0: no wait. | `bar.cpp:3433-3452`; `index.mdx:180` |
| Hiding is suppressed while | the pointer is inside; a popup of the bar surface is open; the tray menu is open; an **attached** panel that came from this bar is open | `bar.cpp:2299-2345`, `3867-3871`; `src/app/application_ui.cpp:947-952` |
| A panel closes | Every auto-hide bar without the pointer is hidden again | `bar.cpp:1926-1941`; `src/app/application_ui.cpp:726-729` |
| An attached panel opens | Its bar is revealed | `src/app/application_ui.cpp:718-725` |

### Reveal on workspace switch

`show_on_workspace_switch`, default on, both modes. When the active workspace of an output changes: wait 80 ms (a debounce), reveal, and unless the pointer is inside or hiding is suppressed, hide again after 450 ms. That hide ignores `auto_hide_delay_ms`, and skips a bar that smart mode has pinned (`bar.cpp:46-47`, `1753-1777`, `1840-1893`).

### Reserved zone

`barShouldReserveExclusiveZone`, `src/shell/bar/bar_reserved_zone.h:73-82`:

| `reserve_space` | `auto_hide_reserve_space` | Zone of an auto-hide bar |
|---|---|---|
| `true` (default) | `false` (default) | **Always reserved, also while the bar is hidden** (`index.mdx:186`) |
| `true` | `true` | Reserved only while the bar is at least partly visible (visibility above 0.02, `bar.cpp:2075-2081`); windows are resized on every reveal and hide |
| `false` | either | Never reserved; the revealed bar lies over the windows |

The zone is updated on every frame of the slide (`bar.cpp:3363-3369`, `3455-3461`).

### Smart auto-hide

- The bar is **pinned visible** when the compositor reports its overview open, or the active workspace of that output has no windows (`bar.cpp:124-129`).
- "Has windows" (`bar.cpp:93-122`): no active workspace: no. Otherwise look at the compositor's list of windows per workspace, leaving out minimised ones; a window on the active workspace (matched by id, name or index): yes. The list exists but nothing matches: no. No list at all: no if the output has no unminimised window, otherwise the workspace's `occupied` flag.
- Re-evaluated on workspace change, window change and overview change, coalesced into one deferred call (`src/app/application_services.cpp:945-975`; `src/app/application_ui.cpp:713-717`; `bar.cpp:1779-1788`).
- On re-evaluation (`bar.cpp:1790-1834`): pinned: reveal. Not pinned: hide, unless the pointer is inside, a popup is open, hiding is suppressed, or a workspace-switch reveal is in progress.
- While not pinned it behaves as On: the strip reveals it, leaving hides it (`bar.cpp:70-75`). `auto_hide_delay_ms` does not apply (`bar.cpp:3433-3436`).

## Config changes: what is rebuilt

The bar reacts only when the bar or widget configuration changed (`bar.cpp:1561-1573`). The layer surface is **recreated** when any of these differ: `position`, `enabled`, `auto_hide`, `smart_auto_hide`, `reserve_space`, `layer`, `thickness`, a corner radius, `concave_edge_corners`, `margin_ends`, `margin_edge`, `shadow`, the monitor overrides (`bar.cpp:740-764`), and then every bar on that output with it (`bar.cpp:1660-1688`). Anything else keeps the surface and rebuilds its contents: all widgets of the bar are destroyed and created again (`bar.cpp:3187-3259`).

## Groups in the reference's Settings GUI (`REF-12`)

For the settings Shelly keeps (`gui`): **General**: position (`:33-36`), auto-hide mode (`:37-42`). **Layout**: thickness (`:101-104`). **Effects**: background opacity (`:181-185`). **Widgets**: font weight (`:228-243`). **Widget list**: start, centre, end (`:352-365`). D29 already names Shelly's groups (Layout, Style, Widgets).

## Points to decide

Where the reference and the requirements pull apart. None is decided; each has a proposal (`SCOPE-03`).

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | `BAR-14`: "A hidden bar reserves no space" `[ASSUMED]`. It does not say what a revealed auto-hide bar does. | By default an auto-hide bar keeps its zone even while hidden. The other two behaviours are in the table under "Reserved zone". | In On and Smart, never reserve (the reference's `reserve_space = false`): reserving only while shown resizes every window each time the pointer touches the edge. Smart mode shows the bar pinned only on an empty workspace, where there is nothing to resize. |
| 2 | `DS-40`: a widget whose popup is open keeps the tint | Not in the reference: the tint follows the pointer only | Build it as written; it is Shelly's addition |
| 3 | `DS-42`: the bar stays revealed while a panel opened from it is open | Only for attached panels and the tray menu | Build it as written, for every panel opened from the bar |
| 4 | `BAR-11`: when space runs out the active-window title shrinks first | Lanes are clipped; nothing shrinks | New logic in Shelly; the clipping order of the reference (outer widgets of the end lane survive) is the fallback when the title is already at its minimum |
| 5 | `BAR-17`: only a position change may recreate the surfaces | Thickness, auto-hide mode and others recreate them too | Resize and re-zone in place, as required |
| 6 | `BAR-05`: default text 13 px `[ASSUMED]`; "glyphs scale with it" | Text 14 px, glyph 16 px | Keep 13; glyph = `font_size × 16 / 14`, rounded (15 px at 13). Or change the default to 14 to match the reference. |
| 7 | Appendix A: `[bar] color` is the background colour (`BAR-04`) | `[bar.*] color` is the widgets' text and icon colour; the background has no setting | Keep Shelly's meaning; never read the reference's key as a background |
| 8 | Appendix A: `autohide = "off" / "on" / "smart"` | `auto_hide` and `smart_auto_hide`, two booleans | Keep Appendix A. §2.2 asks for the reference's names "wherever the feature is kept", so this is a deliberate exception. |
| 9 | `DS-43`: "One wheel notch is one step" | True for volume and brightness. For workspaces, notches less than 100 ms apart are one step. | Copy the reference: it is what stops a spun wheel from crossing six workspaces |
| 10 | `DS-41`: "single-line where possible" | Up to three lines, 280 px wide | Keep the reference's limits as the upper bound |
| 11 | DESIGN.md: hover layer 8 %, 120 ms, one curve | 10 %, 100 ms, ease-out cubic | Shelly's tokens (`DS-10`); the shape, size and trigger are copied |
| 12 | `BAR-12`: text on a vertical bar "is handled per widget" | A general rule: 13 px instead of 14, percent sign dropped | Record it here; each widget's parity file decides |

## Dropped, and why

| Reference feature | Why |
|---|---|
| Several named bars, `[bar] order`, `enabled` | Multiple bars are a non-goal (§1.3) |
| `[bar.<name>.monitor.*]` | Per-monitor overrides are a non-goal |
| All `capsule*` keys, `capsule_group`, accordion groups | Capsules and capsule groups are a non-goal. The defaults 0.76 and 6 live on as constants of the hover pill. |
| `actions`, `dead_zone.actions`, `dead_zone.click_through`, per-widget `scroll_repeat` and `actions` | Custom widget actions are a non-goal. `scroll_repeat` stays as fixed `auto` behaviour. |
| Right click on empty bar opens the control center | The control center is a non-goal |
| Middle click on a widget opens its settings (`src/shell/bar/widget_gesture_defaults.cpp:14-18`) | Not in the `DS-44` table |
| `radius*`, `concave_edge_corners`, `margin_ends`, `margin_edge`, `margin_opposite_edge`, `layer` | `BAR-10`: full length, flush, square, layer `top` |
| `shadow`, `contact_shadow`, `panel_overlap`, `border`, `border_width`, `compositor_blur` | Not in §6.2. Attached panels do not exist in Shelly (`DS-42` popups are separate surfaces). |
| `scale`, `font_scale` | Replaced by `BAR-05` Font size |
| `font_family` | One family for all surfaces (`APP-01`, `DS-12`) |
| `color`, `icon_color` | Not in §6.2; text colour follows the background automatically (`BAR-04`) |
| `padding`, `widget_spacing` as settings | Not in §6.2; fixed tokens (`DS-10`) |
| `hover_highlight`, `show_tooltip` as settings | Not in §6.2; always on (`DS-40`, `DS-41`) |
| `auto_hide_delay_ms`, `show_on_workspace_switch` as settings | `BAR-14`: the reference's defaults as fixed behaviour (0 ms; on) |
| `reserve_space`, `auto_hide_reserve_space` as settings | `BAR-13`, `BAR-14` fix the behaviour (point 1) |
| Per-widget `anchor`, `interactive`, `custom_label`, `show_glyph`, `scale`, `font_scale`, `font_family`, `color`, `icon_color` | Not in §6.3 |
| Spacer widgets and lanes that stretch (`bar.cpp:1202-1219`, `1293-1308`) | Not among the fifteen widgets (`WGT-01`) |
| IPC `bar-show`, `bar-hide`, `bar-toggle`, `bar-reserve-toggle`, `bar-auto-hide-set`, `bar-layer-set` (`index.mdx:184`, `207`) | Not in Shelly's IPC list (`SCOPE-01`) |
| Tooltip scale from the accessibility UI scale (`tooltip.cpp:641`) | Shelly has no such setting |
| Hover peek (a widget shows only its glyph until hovered, `bar.cpp:3155-3185`) | Dropped with `peek` in the widgets' parity files |

## Edge cases to test

- Centre lane with one widget: its centre is the bar's midpoint for every combination of start and end lane lengths.
- Centre lane empty: start and end lanes use the whole bar; with both too long, the end lane wins.
- A lane longer than its slot: nothing is drawn over a neighbouring lane.
- Click in the screen corner at the very end of the bar: reaches the first or the last widget.
- Pointer on the outermost pixel row of the screen: the widget below it is hovered and clickable.
- Hover across two neighbours: one pill fades out while the other fades in; nothing moves.
- Tooltip: appears after 500 ms; follows to the next widget without a new delay; gone while a panel is open; returns after the delay when the panel closes with the pointer at rest.
- Tooltip of the first and the last widget stays on screen; of a widget on a left or right bar opens beside the bar.
- One slow wheel notch on Audio: one step. Ten fast notches: ten steps.
- Ten fast notches on Workspaces: one switch. Notches a second apart: one switch each.
- Touchpad: a long swipe over Audio steps at most every 80 ms; over Workspaces it switches once. A swipe that reverses switches back once.
- Scroll begun on a widget and continued while content changes under the pointer: the same widget keeps it until the pointer moves.
- Auto-hide On: starts hidden; the 3 px strip reveals it; leaving hides it; an open popup keeps it.
- Workspace switch with the bar hidden: shown after 80 ms, hidden 450 ms later; not hidden when the pointer came in meanwhile.
- Smart: empty workspace shows the bar; the first window hides it; minimising the only window shows it again (where the compositor reports minimised state); niri's overview shows it.
- Vertical bar: glyph above value with no gap; text 13 px; tooltips beside the bar.
- Reduced motion: hover and slide are instant.

## Notes for the port

- **The hover pill is sized from two capsule defaults** (`capsule_thickness` 0.76, `capsule_padding` 6) although capsules are off. Dropping "everything capsule" without keeping these two numbers loses the hover's geometry.
- **The pill and the hit target go together.** The reference widens the widget's hit target along the bar to the pill (6 px each side) and across the bar to the full thickness. With a 6 px gap between widgets the bar has no dead pixel between two neighbours. Which of two neighbours wins the shared 6 px was not traced (`InputDispatcher::findInputAreaAt`).
- **The pill must not take part in layout.** The reference draws it on a separate layer under the widgets. In GTK a background on the widget itself would need padding, which changes spacing (`DS-40` forbids that); negative margins or a draw that overflows the allocation are the alternatives.
- **Flush bar: the end padding belongs to the first and last widget.** See "Padding at the ends". Easy to lose with a plain `margin-start` on the lane.
- **Tooltip offset is from the widget, not from the bar edge.** Copying "8 px" as a gap from the bar gives a different picture from the reference. Decide which is wanted when the Tooltip component is placed; `DS-42` uses "8 px from the bar edge" for panels.
- **Bar tooltips are popups of a layer surface, one at a time.** That is why the reference destroys and re-creates the popup when it cannot move it. GTK tooltips on a layer-shell window have the same parent and the same limit; a popover open on the bar and a tooltip cannot coexist.
- **Scroll: do not count events.** One step per event is wrong for high-resolution wheels (fractions) and for touchpads (many small values). The three constants are 20 units per step, 100 ms to end a gesture, 80 ms between touchpad steps; plus 1000 ms during which the gesture keeps its widget. Not from the reference: GTK's scroll controller reports a unit per event (`GDK_SCROLL_UNIT_WHEEL`, where 1.0 is a notch, or `GDK_SCROLL_UNIT_SURFACE`, pixels) and a `scroll-end` signal for `axis_stop`; `lines` maps to the first, `value / 20` to the second. Confirm when it is built.
- **"Once per gesture" is a property of the action, not of the widget.** In Shelly only Workspaces has such an action; Audio and Battery step every time.
- **`color` under `[bar]` means different things** in the two projects (point 7).
- **A bar that auto-hides is never unmapped.** Hiding by unmapping, or by shrinking the surface to the strip, loses the slide and makes the compositor re-lay out. The reference keeps the surface and moves the content; with GTK the content has to be translated inside the window and the input region set to the strip.
- **Smart auto-hide needs "windows on the active workspace of this output, minimised ones left out"** from the compositor backend. The fallback chain in "Smart auto-hide" is part of the behaviour, not an optimisation.
- **Any config change rebuilds every widget of the bar** in the reference. `BAR-17` asks for updates in place, and `CFG-06` gives each widget its own subscriptions, so this part is not copied.
- **Widgets detect a vertical bar from the box they are given**, not from the setting. A widget in Shelly should read `bar.position` instead; do not port the `height > width` test.
- **`font_weight` is not validated by the reference** (any integer is cast to a weight). Shelly's schema restricts it to four values (`BAR-06`, D21).
- **The glyph does not follow `font_scale` in the reference**, only `scale`. `BAR-05` says glyphs scale with the font size, so Shelly ties them together on purpose.

## Resolved in M1

The points to decide above were settled while building M1 (`docs/DECISIONS.md`):

| Point | Decision |
|---|---|
| 1, 3, 8 (auto-hide) | Built in M9: see below |
| 2 (tint kept while a popup is open) | D72: built as `.open`, set by the panel manager from M3 |
| 4 (`BAR-11`, title shrinks first) | D70: Shelly's own lane container |
| 5 (`BAR-17`) | D71: everything but position changes in place |
| 6 (font sizes) | D75: text 13 px, glyphs 1.25 × the text size |
| 7 (`[bar] color`) | Shelly's meaning: the background (`BAR-04`) |
| 9 (scroll per notch) | D73: one step per notch, also for workspaces; to confirm (Q9) |
| 10 (tooltip lines) | D74: GTK tooltips, styled; since M9 the bar's are Shelly's own, on the inward side (D240) |
| 11 (hover values) | D72: the shape and size copied, Shelly's tokens for strength and speed |
| 12 (vertical text) | Per widget: see `clock.md`, `active-window.md` |

## Resolved in M9

Auto-hide On and Smart were built against the sections above (`core/autohide.*`, `ui/bar/bar_window.*`; D234 to D239).

| Point | Decision |
|---|---|
| 1 (reserved zone) | D234: On and Smart never reserve; Off reserves the thickness |
| 3 (bar revealed while its panel is open) | D237, D239: for every panel opened from the bar; the click shields leave the bar's band free |
| 8 (`autohide = "off" / "on" / "smart"`) | Kept as Appendix A has it |

What is copied, and where it differs:

| Reference | Shelly |
|---|---|
| Surface stays mapped; content slides by thickness + 4 px | Same (D236) |
| 3 px trigger strip while hidden | Same |
| Input region whole while the bar is more than half visible | Whole while shown; the strip from the start of the slide out (D236) |
| Reveal 200 ms ease-out cubic, hide 200 ms ease-in quadratic | 200 ms, the one ease curve of the tokens both ways (D236) |
| `auto_hide_delay_ms` 0, `show_on_workspace_switch` on | Fixed behaviour: no delay; 80 ms debounce, 450 ms reveal |
| Hiding skipped while the workspace-switch debounce runs | Same: a bar on screen at the switch stays through it (D237) |
| Leaving the bar during the workspace-switch reveal hides at once | The reveal runs its 450 ms (D237) |
| Smart pinned: overview open, or no unminimised window on the active workspace | Same, per backend (D238) |
| An On bar starts hidden; a Smart bar unless pinned | Same |
| Re-evaluation coalesced into one deferred call | Same, one idle callback per bar |
| Tooltips beside a vertical bar | Built in M9 (D240); before, GTK's tooltips opened below the pointer |

Checked in a headless sway (generic backend) and against a scripted niri socket (`docs/TESTING.md`, M9). Not checked on Hyprland, niri or Mango themselves.

