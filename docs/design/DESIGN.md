# Shelly — Design

The design of Shelly's surfaces (`DS-51`): the final token values, a spec for each shared component, and a layout sketch for every surface.

**Status: agreed by the owner (D38).** Changes since are recorded in `docs/DECISIONS.md` and marked here. The components described here exist and can be seen with `shelly-gallery`.

Where this document and `docs/requirements.md` disagree, the requirements win.

## 1. Design study (`DS-50`)

What was studied:

- **The reference's style constants** (`lib/ui/style.h`): spacing 4 / 8 / 12 / 16; radii 3 / 6 / 9 / 12; control heights 32 / 38 / 44; type 11 / 13 / 14 / 16 / 20; animation 100 / 200 / 400 ms; focus ring 2 px in the `secondary` role; slider track 8 px with an 18 px thumb; toggle thumb 18 px.
- **Two reference screenshots** from its documentation (`docs/assets/hyprland-blur/`, `docs/assets/niri-overview/`): a control-center panel over a bar, and a bar alone.

What they show, and what Shelly takes from it:

| Observation | In Shelly |
|---|---|
| The bar is thin and dark with small glyphs; the clock is centred on the bar; each value sits right beside its glyph. | `BAR-10`, `BAR-11`. Glyph and value 4 px apart, widgets 12 px apart. |
| The focused workspace is a wider pill in the accent colour; the others are small and quiet. | The Pills style (`WS-13`). |
| Panels are dark rounded surfaces holding slightly lighter cards with hairline borders. Depth comes from the fill, not from shadows inside the panel. | The surface ramp of `DS-11`; one shadow, for floating surfaces only. |
| Accent colour appears only on the selected item, the title and the clock. | `DS-02`: accent signals state, never decoration. |
| Quick actions are square tiles, glyph above label. | The session panel's grid (`SES-05`). |
| Every bar widget sits in an outlined capsule. | **Not taken**: capsules are a non-goal (§1.3). Shelly's bar is flat; hover is a tint (`DS-40`). |
| Radii are small (3 to 12). | Shelly's are larger (6 to 16), as the token table in §4.2 of the requirements sets them. |

**Not done yet:** the study of other shells and setups that `DS-50` also asks for (Caelestia, DankMaterialShell, end-4's dotfiles, popular Hyprland and niri setups). No running instance of the reference was available either. Until that is done, the choices below rest on the requirements' token table and the two sources above.

## 2. Tokens

The single definition is `data/css/tokens.css`; C++ reads the generated mirror `shelly::tokens` (`DS-10`). Nothing else holds a literal value.

### Colour

| Role | Value | Use |
|---|---|---|
| `surface` | `#0B0B0E` | Windows, bar, panels, toasts, popovers |
| `surface_container_low` | `#111115` | Recessed tracks (segmented control) |
| `surface_container` | `#17171C` | Cards, inputs, buttons, list-row hover |
| `surface_container_high` | `#1E1E24` | Hover of filled controls, selected segment, tooltips, chips |
| `outline_variant` | `#2A2A33` | Hairline borders, separators, empty tracks |
| `on_surface` | `#ECECF1` | Primary text and glyphs |
| `on_surface_variant` | `#9C9CA8` | Secondary text, resting glyphs |
| `primary` / `on_primary` | `#F7E9A8` / `#302C1E` | Primary button, switch on, slider and progress fill, selection marks |
| `secondary` / `on_secondary` | `#B3B8ED` / `#252740` | Focus ring, text selection |
| `tertiary` / `on_tertiary` | `#A0DDC0` / `#1D3029` | Workspace colours |
| `error` / `on_error` | `#ED8296` / `#3B2029` | Destructive button, critical toast, error chip |
| `hover` / `on_hover` | `#A0DDC0` / `#1D3029` | Workspace hover, as in the reference (`WS-17`) |
| `scrim` | black at 50 % | Behind centred panels |
| GNOME accents | Appendix C | Workspace colour dropdowns only |

Accents are the reference's default dark palette, copied (`DS-11`). The lowest text contrast in use is 5.8:1 (`on_error` on `error`); secondary text on the lightest surface is 6.1:1. `tests/test_tokens.cpp` fails if any pair drops below 4.5:1.

### Scales

| Group | Values |
|---|---|
| Spacing | 4, 8, 12, 16, 24, 32 |
| Radius | 6 small controls and chips · 8 buttons, inputs, list rows · 12 cards, menus · 16 panels, toasts, OSD · full for pills and thumbs |
| Border | 1 px `outline_variant` |
| Focus ring | 2 px `secondary`, 2 px outside the control; drawn inside for list rows |
| Type | caption 11 · body 13 · title 15 · heading 20 · display 96 (lock clock); Settings one step up: 12 · 14 · 16 · 22 (D250). Weights 400, 500, 600, 700 |
| Icons | small 14 · panel 18 · large 24 · hero 40; bar glyphs are 1.25 × the bar font size |
| Motion | 120 ms hover and press · 180 ms popup · 200 ms bar slide · 240 ms page. One curve: `cubic-bezier(0.2, 0, 0, 1)`. Popups slide 8 px |
| Elevation | `0 8px 24px` black at 45 %, on floating surfaces only |

### Added to the requirements' table

The requirements leave these to the design pass.

| Token | Value | Why |
|---|---|---|
| State layers | hover 8 %, pressed 14 % of the control's own text colour | One rule for how any surface reacts, whatever its fill |
| Disabled | 40 % opacity | One treatment for every control |
| Control height | 32 (small 24, large 40) | Every control in a row lines up |
| Row height | 48 minimum | A comfortable target; label and description fit |
| Switch | 36 × 20, thumb 14 | |
| Slider | track 4, thumb 16, at least 160 wide | |
| Progress | 4 | Same weight as the slider track |
| Swatch | 12 | |
| Scrollbar | 6 | |

## 3. Components

All in `src/ui/components/`, styled only by `data/css/components.css` (`DS-20`, `DS-21`). Every interactive one has rest, hover, pressed, focused and disabled states, and the focus ring above (`DS-22`).

| Component | Anatomy and size | States and behaviour |
|---|---|---|
| **Icon** | One Tabler glyph, by name. Names are checked when compiling. | Takes the colour of the text around it. |
| **Button** | Height 32, padding 0 12, radius 8, weight 500, optional glyph 8 px before the label. Default: `surface_container` with a border. Primary: `primary`. Destructive: `error`. | Default hover `surface_container_high`, pressed `outline_variant`. Filled variants darken with a state layer. |
| **Icon button** | 32 × 32, radius 8 (small 24, radius 6; large 40 with a 24 px glyph). No fill at rest; glyph in `on_surface_variant`. | Hover: 8 % layer, glyph `on_surface`. Always has a tooltip and an accessible name. |
| **Switch** | 36 × 20 pill, 14 px thumb. Off: `outline_variant` track. On: `primary` track, `on_primary` thumb. | Thumb brightens on hover. |
| **Slider** | 4 px track, `primary` fill, 16 px `on_surface` thumb, value label to the right in tabular figures with a fixed width. | Halo on hover and press; ring on the thumb when focused. Arrow keys step. |
| **Segmented control** | Height 32; track `surface_container_low` with a border, radius 8; segments of equal width, radius 6. | Selected segment `surface_container_high` with `on_surface` text; others `on_surface_variant`. |
| **Dropdown** | Height 32, at least 128 wide; optional swatch, label, chevron. Opens a menu: `surface`, border, radius 12, shadow, rows 32 high, optional group headings, a check on the selected row. | Arrow keys and Enter in the menu; Escape closes. Never on the lock screen (`ARCH-24`). |
| **Stepper** | Height 32: minus, value, plus. Value in tabular figures with a fixed width, optional unit. | A button disables at its end of the range. Up and Down step. |
| **Text field** | Height 32, padding 0 12, radius 8, `surface_container` with a border, optional leading glyph. Optionally a small icon button at its end, inside the border, 4 from it, its glyph 18 like a leading one (a password's reveal button, D306). | Focus: border and ring in `secondary`. Commits on Enter or focus loss (`SET-10`). |
| **Progress bar** | 4 px, `outline_variant` track, `primary` fill, fully rounded. | Not interactive. |
| **Chip** | Height 24, padding 0 8, radius 6, caption size, weight 500, optional glyph. Neutral, Accent, Error. | Not interactive; labels a state. |
| **Card** | Optional title above (weight 600, `on_surface_variant`); body `surface_container`, border, radius 12; children separated by hairlines. | |
| **Row** | At least 48 high, padding 8 16. Label (body) over an optional description (caption, `on_surface_variant`); one control at the right; optional leading widget. | The label ends in an ellipsis. The description wraps to at most two lines, then ends in an ellipsis; a cut-off description shows in full as a tooltip (`SET-04`). Disabled rows dim the text. |
| **Panel** | `surface`, border, radius 16, padding 16, shadow. Optional header: title (15, weight 600) and controls at the right. | As tall as its content. Placement and closing belong to the panel manager (`DS-42`). |
| **Reorderable list** | Rows 40 high: drag handle, content. An empty list shows a dashed drop target. | Drag by the handle; the row follows the pointer and a 2 px `primary` line marks the landing place. Lists in a group exchange rows. Alt+arrows move by keyboard (`SET-32`). |
| **Tooltip** | `surface_container_high`, border, radius 6, padding 4 8, body size (D253). Text only. | GTK's delay, about 500 ms (`DS-41`). |
| **Toast** | `surface`, border, radius 16, shadow, at least 288 wide. Glyph, title (weight 600), body (up to three lines), optional action buttons, dismiss button. | Critical: border and glyph in `error` (`NOT-04`). |
| **Empty state** | Centred: 40 px glyph, title (15, weight 600), one sentence. | |
| **Scroll area** | Vertical; a 6 px overlay scrollbar that does not take width from the content. | Thumb brightens on hover. |

Added in M2:

| Component | Anatomy and size | States and behaviour |
|---|---|---|
| **Font dropdown** | The Dropdown's button, the family drawn in its own face. Its menu: a Text field with a search glyph, then a list of families, each in its own face, at most eight rows high and 288 wide. | Typing filters; Enter picks the first match; Down moves into the list. The list is virtual, so hundreds of families cost only the visible rows (`APP-01`, D97). |
| **Colour button** | A Text field holding the hex value, with a 24 px swatch button at its start. The swatch opens a menu of 18 swatches in two rows: the surface ramp, the two text colours, Primary, Tertiary, then the GNOME accents. The current colour wears a ring. | A malformed value marks the field in the error colour and is not used (`BAR-04`, D96). |

Added in M3:

| Component | Anatomy and size | States and behaviour |
|---|---|---|
| **Spinner** | The Tabler `loader-2` glyph at a glyph size, `on_surface_variant` | Turns once a second (`--shelly-motion-spinner`); stands still with GTK's animations off (D142) |
| **Pick list** | A list of rows (`.shelly-device-list`, `.shelly-network-list`): at least 32 high, padding 4 8, radius 8; optional heading rows with a Chip | Hover and pressed state layers, the focus ring drawn inside; used for networks, devices and places |

Added in M4 (styled in `panels.css` and `settings.css`, tokens only):

| Part | Anatomy and size | States and behaviour |
|---|---|---|
| **Result list and grid** (launcher, clipboard) | GTK list views without stock styling: rows radius 8, padding 4 8; grid tiles radius 8, padding 8, five to a row | Hover `surface_container`, selected `surface_container_high` (D146) |
| **Session tile** | 96 × 96 (`--shelly-session-tile`), radius 12, border, glyph 24 over the label; list rows 40 high | Keyboard selection drawn as the focus ring; Shut down in `error` / `on_error` (D153) |
| **Calendar day** | Row height 36, radius 8, tabular figures, medium weight; weekday names caption; in BS the AD day under it, 11 px (`CLK-07`) | Today `primary` on a `primary` tint, selected bold on a `primary` fill, neighbouring days `on_surface_variant` at 75 %, week numbers at 70 % (tokens, D309) |
| **Icon choice** (Settings) | 40 × 40, radius 8, border | Chosen: `primary` border on a `primary` tint |

Added in M5 (D169, D172 to D174):

| Part | Anatomy and size | States and behaviour |
|---|---|---|
| **Toast** (extended) | A 40 px slot (picture, theme icon or glyph), title of two lines, body of three, actions three to a row, an inline-reply field, the application's name in caption size at the end, a 4 px time strip at the top inset 12; every size × `--shelly-toast-scale` | Strip `primary`, low `on_surface` at 90 %, critical `error`; critical border `error`, at least 3 px; flashes from 70 % when it changes |
| **Thumbnail** | A picture at an exact square, cropped to cover; corners from its container | Never grows with the picture |
| **History entry** | Card: 32 px icon, "App • 5 min ago" (caption), expand and dismiss icon buttons; title semibold, body `on_surface_variant`; an opened group's header in `surface_container_high`, its entries indented 16 | The chevron appears only when the text was cut |
| **Unread dot** | 6 px `primary` circle at the bell's top right (`--shelly-notification-dot`) | Hidden with Do Not Disturb |
| **OSD** | Panel-like card, radius 16, padding 12: glyph 24, 4 px bar on `surface_container_high`, value semibold in tabular figures; 256 × 48, vertical 64 × 256; × `--shelly-osd-scale` | Glyph and bar `primary`; muted or off `on_surface_variant`; above 100 % `error`; text OSDs centre glyph and text |

Also from M2: a Text field has an error state (border in `error`, the reason as tooltip); the Scroll area scrolls while a drag nears its top or bottom edge (D108); a Row can be disabled with a note that shows over its whole width (D94). What M0 left unfinished here (auto-scroll, type-to-search, the colour button) is done.

## 4. Surfaces

Sketches, not pixel maps. `[x]` is a widget or control, `·` is flexible space.

### Bar (`BAR-10` to `BAR-12`)

Full length, flush to the edge, square corners, `top` layer. Thickness 34 by default. Lanes have 8 px of padding at the screen edge; widgets are 12 px apart; glyph and text of a widget 4 px apart. Center is centred on the bar itself.

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ [apps] 1 2 3 4 5 6  [icon] Title of the window…  ·  12:34  ·  [wall][clip][net][bt][vol][87 %][bell][pwr] │
└──────────────────────────────────────────────────────────────────────────────┘
  Start                                               Center                                            End
```

Vertical bar (Left or Right): lanes run top to bottom, each widget stacks its glyph above its text, the window title is rotated, the network label is hidden, the clock uses its vertical format.

```
┌────┐
│apps│  Start
│ 1  │
│ 2  │
│ ⟳  │  (rotated title)
│ ·  │
│ 12 │  Center
│ 34 │
│ ·  │
│ 87 │  End
│ pw │
└────┘
```

Hover: a soft tint of the widget in its own text colour, without changing its size (`DS-40`). The widget whose popup is open keeps the tint.

### Popup near a widget (`DS-42`)

A Panel aligned to its widget along the bar, 8 px from the bar's edge, clamped to the screen. Opens with a 180 ms fade and an 8 px slide away from the bar. Width 320 to 360.

```
        ───────────────────────[vol][87 %][bell]── bar
                         ┌───────────────────────────────────┐   8 px gap
                         │ Battery                           │
                         │ ╭───────────────────────────────╮ │
                         │ │ (⚡) 87 %                      │ │
                         │ │      3 h 10 min remaining     │ │
                         │ │ ▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬░░░░░░ │ │
                         │ ╰───────────────────────────────╯ │
                         │ ╭───────────────────────────────╮ │
                         │ │ Brightness                    │ │
                         │ │ ☀ ━━━━━━━━━━●─────────── 70 % │ │
                         │ ├───────────────────────────────┤ │
                         │ │ Power profile                 │ │
                         │ │ [ Saver | Balanced | Perform. ]│ │
                         │ ├───────────────────────────────┤ │
                         │ │ Refresh rate                  │ │
                         │ │ [    60 Hz    |    144 Hz   ] │ │
                         │ ╰───────────────────────────────╯ │
                         │ ╭───────────────────────────────╮ │
                         │ │ Battery health           92 % │ │
                         │ │ 52.3 Wh of 57.0 Wh design     │ │
                         │ ╰───────────────────────────────╯ │
                         └───────────────────────────────────┘
```

Battery popup rows in this order: battery, brightness, power profile, refresh rate, health (`BAT-03`), in three Cards 12 px apart (D307): the battery; brightness, power profile and refresh rate, parted by the card's hairlines; health. Blocks inside a card are padded 16 px; the battery card shows its glyph 24 px on a 40 px disc tinted `primary` (`error` with the level bar when low), the percentage in heading size over the state, and an 8 px level bar (`--shelly-battery-level-height`). Brightness, power profile and refresh rate are named in the Row label style over their control; more than five rates are a Dropdown at the end of the name's line (D130). Each row hides when it has nothing to show, a card when all of its rows do; the popup is titled "Power" on a machine without a battery. Popups are `--shelly-popup-width` (336) at least; a list in one scrolls past `--shelly-popup-list-max-height` (360). Audio popup: Output and Input, each in its own Card padded 16 px, the two 12 px apart (D308): the title, the device name, then a draggable level with its percentage and a mute button (`AUD-03`); on headphones the Output button, like the bar's glyph, is a headset (`AUD-05`, D305). Calendar: a month grid with today marked and month navigation in the header (`CLK-04`). Notifications: header with a Do Not Disturb switch and "Clear all", then a scroll area of entries, or an empty state (`NTW-02`). Bluetooth: header with a spinner, rescan and the adapter switch; a Discoverable row; then devices in Cards headed Connected, Paired and Available (the heading says "Connected", so no chip for it), each a pick-list row with its type glyph, name, battery and signal Chips, a text button (Connect, or Disconnect when connected; D303) and, for a paired device, a Forget glyph button; a row opens to show Auto-reconnect and the address (`BTW-01`, D136). Wi-Fi: a Current Connection card, the password card while one is asked for, then a Wi-Fi card with spinner, rescan and switch over the networks (`NET-03`). The surface around a panel is transparent room for its shadow; the click shield under it is invisible (D122).

### Centred panel

Centred on the output over the scrim. Used by the launcher, the clipboard panel, and by Wallpaper and Session unless "Open near widget" is on.

### Launcher (`LCH-02`, `LCH-03`)

Width 560. A text field with a search glyph has focus on opening. List: rows 48 high with icon, name and description. Grid: tiles with a 48 px icon above the name. A calculation appears as the first row.

```
┌──────────────────────────────────────────┐
│ [⌕  Search applications               ]  │
│ ┌──────────────────────────────────────┐ │
│ │ = 42            12 × 3.5             │ │  calculation (first row)
│ │ [icon] Files      Browse your files  │ │  selected row: surface_container_high
│ │ [icon] Firefox    Web browser        │ │
│ │ [icon] Terminal   Command line       │ │
│ └──────────────────────────────────────┘ │
└──────────────────────────────────────────┘
```

### Session panel (`SES-05`)

Grid: square buttons of 96, a 24 px glyph above the label, in one row or wrapped (three to a row). List: one action per row, glyph then label, 200 wide (`--shelly-session-row-width`, D301). Arrow keys move, Enter activates, Escape closes. Shut down is drawn in the error colour (D153, Q34).

```
┌────────────────────────────────────────────────┐
│ [ lock ] [ log out ] [ suspend ] [ reboot ] [ power ] │
│   Lock     Log out     Suspend     Reboot    Shut down│
└────────────────────────────────────────────────┘
```

### Clipboard panel (`CLW-01`, `CLW-02`)

Centred, 720 × 560. Two columns, 2 : 3: the title "Clipboard" with a clear button, a search field and the history list (thumbnail, swatch or glyph; the entry; "5 min ago  •  1.2 KB"; a pin); then the selected entry with copy, image action, pin and delete buttons, its meta line and the preview in a card. Confirmations appear inline above both columns (D158).

### Calendar popup (`CLK-04`)

Near the clock (D309). The month and year (21, bold) over the months of the other calendar that it covers (caption, `on_surface_variant`), a click on them returning to today; previous and next at the end of that line. Below, a Card padded 8: weekday names, 12 above six rows of days 4 apart, ISO week numbers with a divider when switched on (D159). Below the card, a Segmented control of AD and BS across the popup (`CLK-06`). Parts 12 apart. Days are medium weight; the selected day bold on a `primary` fill; today, once another day is selected, `primary` on a `primary` tint. In BS each day carries its AD day under it, 11 px (`--shelly-calendar-font-size-secondary`, `CLK-07`).

```
┌──────────────────────────────────────┐
│ December 2026                  ‹   › │
│ Mangsir – Poush 2083                 │
│ ╭──────────────────────────────────╮ │
│ │ Sun  Mon  Tue  Wed  Thu  Fri  Sat│ │
│ │  29   30    1    2    3    4  [5]│ │
│ │   6    7    8    9   10   11   12│ │
│ │  ...                             │ │
│ ╰──────────────────────────────────╯ │
│ [        AD        |       BS      ] │
└──────────────────────────────────────┘
```

### Wallpaper picker (`WPW-02`)

Width 720. In this order: the thumbnail grid (the current wallpaper carries a `primary` border), the transition dropdown, the slideshow switch, and the interval, shown only while the slideshow is on.

```
┌──────────────────────────────────────────────┐
│ Wallpaper                                 [x]│
│ ┌────┐ ┌────┐ ┌────┐ ┌────┐                  │
│ │    │ │ ▣  │ │    │ │    │   scrolls        │
│ └────┘ └────┘ └────┘ └────┘                  │
│ Transition                      [ Fade    ▾] │
│ Auto slideshow                         (on)  │
│ Slideshow interval              [− 30 min +] │
└──────────────────────────────────────────────┘
```

### Toasts and OSD

Toasts: the Toast component, stacked with 8 px between them, at the position the reference's settings give (`NOT-02`). OSD: a pill-shaped Panel, radius 16, holding a 24 px glyph, a 4 px progress bar and the value in tabular figures. Both fade in and slide 8 px from the side they sit at (D169, D174).

```
┌──────────────────────────────┐        ┌───────────────────────────┐
│ [bell] Download complete  [x]│        │ [vol]  ▬▬▬▬▬▬▬▬░░░░  62 % │
│        ubuntu.iso was saved… │        └───────────────────────────┘
│        [Open] [Show in folder]│
└──────────────────────────────┘
```

### Lock screen (`LOCK-01` to `LOCK-04`)

Two steps on the blurred, tinted wallpaper. No popovers and no tooltips anywhere (`ARCH-24`), so no Dropdown and no tooltip-bearing control.

```
 1. Cover                              2. Sign-in

        12:34                                  ( photo )
   Monday, 16 November                       Full Name
                                       [ ••••••••            ]
                                        Wrong password
                                       [suspend] [reboot] [power]
```

Cover: the clock at the display size (96), the date at heading size. Any input slides the cover up and fades it (180 ms) into the sign-in step: a circular 128 px photo, the name at 32 (D256), a 280 px text field, a caption-size feedback line that reserves its height, and buttons for the session actions. Amended in M7 (D211): the buttons carry glyph and label, since an icon-only button needs a tooltip (`DS-41`) and the lock screen may have none (`LOCK-25`). The cover rises 32 px as it fades (`--shelly-lock-cover-lift`); a wrong password shakes the field 8 px each way over 360 ms (`--shelly-lock-shake`, `--shelly-motion-shake`).

### Settings app (`SET-02` to `SET-06`)

A normal window, 960 × 660 by default, 720 × 480 at least, with a 40 px title bar carrying the title and a close button. Sidebar 240 wide: the search field, then the ten entries (nine until the Sounds page of 2026-11-30, D277), each a glyph and a name; the selected one is `surface_container_high`. The page scrolls: a heading, then Cards of Rows, at most 720 wide and centred in wider windows.

```
┌─ Settings ──────────────────────────────────────────────── [x]┐
│ [⌕ Search        ] │  Bar                                      │
│                    │                                           │
│ [▣] Appearance     │  Layout                                   │
│ [▣] Bar          ◀ │  ┌───────────────────────────────────────┐│
│ [▣] Wallpaper      │  │ Position       [Top|Bottom|Left|Right]││
│ [▣] Launcher       │  │ Height                     [− 34 px +]││
│ [▣] Lock Screen    │  │ Auto-hide             [Off|On|Smart]  ││
│ [▣] Notifications  │  └───────────────────────────────────────┘│
│ [▣] OSD            │  Style                                    │
│ [▣] Power          │  ┌───────────────────────────────────────┐│
│ [▣] Night Light    │  │ Colour                  [● #0B0B0E ]  ││
│                    │  │ Opacity            ▬▬▬▬▬▬▬▬▬● 100 %   ││
│                    │  └───────────────────────────────────────┘│
│                    │  Widgets                                  │
│                    │  Start                                    │
│                    │  ┌───────────────────────────────────────┐│
│                    │  │ ⠿ [▣] Launcher                   [eye]││
│                    │  │ ⠿ [▣] Workspaces          [gear] [eye]││
│                    │  └───────────────────────────────────────┘│
│                    │  Center ...   End ...                     │
└────────────────────┴───────────────────────────────────────────┘
```

The widget editor is three Cards, Start, Center and End, one under the other (D89: side by side, 216 px columns cut names short), each a Reorderable list whose rows are: handle, glyph, name, gear, eye (`SET-31`). A hidden widget's row is dimmed with the eye-off glyph. A widget's settings open as a sub-page with a back button and the breadcrumb "Bar › Widgets › Workspaces" (`SET-34`). While searching, results replace the navigation list, each showing the setting's label over its location (`SET-22`). When the shell is not running, a quiet banner under the title bar says changes apply when Shelly starts (`SET-14`); an unreadable `config.toml` gets an error banner and makes the pages read-only (D107). A page whose features are not built yet shows an Empty state naming the milestone that brings them (D86).

Group names of the pages specified so far are in `docs/DECISIONS.md`, D29.

## 5. Review status (`DS-53`)

The gallery was reviewed at 1× scale in a headless sway session, with Inter as the font.

| Check | Status |
|---|---|
| 4 px grid, paddings from tokens | Holds by construction: `components.css` has no literal sizes, and a test checks the size tokens are multiples of 4. Exceptions are deliberate: 1 px borders, the 2 px focus ring, the 6 px scrollbar, the 14 and 18 px glyphs and thumb. |
| Glyphs and text centred on one line | Looks right at 1× in the gallery's test line. |
| Hover, pressed, focused, disabled states | Present for every interactive component; shown pinned in the gallery. |
| Long text ends in an ellipsis | Built into Row, Button, Chip, Card and Panel titles. Not yet exercised with very long strings. |
| Contrast at least 4.5:1 | Enforced by a test. |
| 1.25×, 1.5×, 2× scale; vertical bar | **Not checked yet.** There is no bar before M1. |
| Nothing shifts when values update | Slider and Stepper reserve their widest value. To be checked on real widgets from M1. |
