# Parity: Calendar popup (month view)

Parity record for the month view that the Clock widget opens (`CLK-04`, `REF-10`): the month grid, the week-number column, the weekday header, the date heading and month header, navigation, colours, sizes, animation, when the view refreshes, and the keyboard. Reference version: Noctalia **5.5.0**. Calendar accounts, synchronisation, events and reminders are out of scope (`CLK-04`, §11 row 14, D43); they are listed only to say what is dropped. The clock itself is in `clock.md`; what every panel does (placement, click shield, Escape) is in `DS-42` and D122 to D124.

> **Changed by D261 (2026-11-20):** Shelly's popup no longer shows the date heading, and `[widget.clock] date_format` is removed. What this file says about the heading describes the reference only.

> **Changed by D309 to D311 (2026-12-05):** the popup is laid out anew (the month and year left-aligned over a caption, previous and next together at the end, the grid in a card, medium-weight days, today tinted) and has a second calendar, Bikram Sambat, with a switch under the card and a setting for the one it opens in (`CLK-05` to `CLK-07`). Neither is in the reference. What this file says about the title's place, the day weights and today's colour describes the reference and Shelly's popup before D309.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `view.cpp`, `view.h` | `src/shell/calendar/calendar_view.cpp`, `calendar_view.h` |
| `tab.cpp`, `tab.h` | `src/shell/control_center/tabs/calendar_tab.cpp`, `calendar_tab.h` |
| `desk.cpp` | `src/shell/desktop/widgets/desktop_calendar_widget.cpp` |
| `format.cpp`, `format.h` | `src/time/time_format.cpp`, `time_format.h` |
| `button.cpp` | `lib/ui/controls/button.cpp` |
| `style.h` | `lib/ui/style.h` |
| `cc.mdx` | `docs/user/control-center/index.mdx` |
| `widgets.mdx` | `docs/user/desktop/widgets.mdx` |
| `shell.mdx` | `docs/user/configuration/shell.mdx` |
| `en.json` | `assets/translations/en.json` |

| File | Read | What it holds |
|---|---|---|
| `src/shell/calendar/calendar_view.h`, `.cpp` | in full | The month grid and the event list, as free functions shared by two hosts |
| `src/shell/control_center/tabs/calendar_tab.h`, `.cpp` | in full | The control center's calendar tab: date heading, month header, navigation, animation, sizes, events card |
| `src/shell/desktop/widgets/desktop_calendar_widget.cpp` | in full | The other host of the view (a desktop widget), read for its view options only |
| `src/time/time_format.h`, `.cpp` | lines 120 to 186, 300 to 514 | `formatStrftime`, `formatLocalTime`, `localeFirstDayOfWeek` |
| `src/config/config_types.h` | lines 1338 to 1349, 1905 to 1932 | `[shell]` date and time formats; `[control_center.calendar]` |
| `src/config/schema/config_schema_control_center.cpp` | in full | Schema of `[control_center.calendar]` and `[calendar]` |
| `src/config/schema/config_schema_shell.cpp`, `src/config/schema/ranges.h` | lines 440 to 441; lines 15 to 18 | Schema of `time_format` and `date_format`; the calendar ranges |
| `src/shell/settings/settings_registry_shell.cpp`, `settings_registry_services.cpp` | the date format and calendar entries | Where the reference's Settings GUI puts the keys |
| `example.toml` | lines 1 to 30, 286 to 311 | `[shell]`, `[calendar]`, `[control_center.calendar]` |
| `docs/user/control-center/index.mdx` | lines 60 to 72, 170 to 195 | The calendar tab's documentation |
| `docs/user/desktop/widgets.mdx` | lines 202 to 231 | The desktop calendar widget's documentation |
| `docs/user/configuration/shell.mdx` | lines 30 to 50, 242 | `date_format`, `time_format` |
| `assets/translations/en.json` | lines 339 to 349, 3195 to 3198, 3490 to 3493 | The view's strings and setting labels |
| `lib/ui/controls/button.cpp` | lines 1 to 260 | Button palettes, focus and keys |
| `lib/ui/style.h` | in full | Sizes, radii, durations |
| `src/shell/control_center/control_center_panel.cpp`, `.h`, `src/shell/control_center/tab.h`, `tab.cpp` | key handling, update, tab activation, card style | The host's keyboard and refresh |
| `lib/ui/split_pane_focus.cpp` | in full | Arrow and Tab keys inside a control-center tab |
| `src/shell/panel/panel_manager.cpp` | `refresh`, `prepareFrame`, the Escape branch | When a panel updates; Escape |
| `lib/render/scene/input_area.h`, `lib/render/scene/input_dispatcher.cpp`, `lib/ui/controls/label.cpp`, `lib/render/animation/animation_manager.cpp` | scroll steps and their propagation, focus order, label tooltips, animation cancel | Details the behaviour depends on |
| `src/app/application_ui.cpp` | lines 1135 to 1145 | Who receives the time tick |

**Not read:** the calendar service and its providers (`src/calendar/`), the reminder monitor, the event list's link handling beyond what is cited; the home tab; the control center's sidebar and tab transitions. All of them belong to dropped features.

## What the view is

`calendar_view` is not a widget. It is a set of free functions, chiefly `rebuildMonth` (`view.cpp:176-432`) and `rebuildEventList` (`view.cpp:503-705`), that fill containers owned by a host. Two hosts call it:

| Host | Status in Shelly | Source |
|---|---|---|
| Control center, calendar tab, opened by the clock's left click (`panel-toggle control-center calendar`) | Control center is a non-goal (§1.3); its month card is what `CLK-04` ports | `src/shell/bar/widget_gesture_defaults.cpp:41`; `src/shell/control_center/control_center_panel.cpp:65-66`; `cc.mdx:64`, `170-195` |
| Desktop calendar widget | Desktop widgets are a non-goal | `desk.cpp`; `widgets.mdx:202-231` |

The date heading, the month header with its buttons, the sizes, the animation and the refresh logic are the **host's**, not the view's (`tab.cpp:52-218`, `482-599`). "The reference's month view" in `CLK-04` is therefore taken to be what the user sees in the tab's month card: the date heading, the header, the weekday row, the grid and the optional week numbers (`tab.cpp:89-188`). The tab's second card, the events card, is dropped.

The reference card as drawn in a Monday-first locale (`en_GB`) on Tuesday 17 November 2026, week numbers on:

```
┌──────────────────────────────────────┐
│ Tuesday, 17/11/26                    │  date heading: [shell] date_format; click = back to today
│ [‹]         November 2026        [›] │  header: previous, month and year, next
│    │ Mon Tue Wed Thu Fri Sat Sun     │  weekday row; Sat and Sun in the secondary colour
│ 44 │  26  27  28  29  30  31   1     │  26 to 31: October, dimmed
│ 45 │   2   3   4   5   6   7   8     │
│ 46 │   9  10  11  12  13  14  15     │
│ 47 │  16 (17) 18  19  20  21  22     │  (17): today and selected, primary fill
│ 48 │  23  24  25  26  27  28  29     │
│ 49 │  30   1   2   3   4   5   6     │  1 to 6: December, dimmed
└──────────────────────────────────────┘
```

## Settings

### Keys that affect the month view

| Key | Type | Default | Range | Meaning | Source | Shelly |
|---|---|---|---|---|---|---|
| `[shell] date_format` | string | `%A, %x` | none; any clock format | Text of the date heading above the month header. Same format language as the clock (`clock.md`, "Format language"). | `src/config/config_types.h:1349`; `src/config/schema/config_schema_shell.cpp:441`; `tab.cpp:43-46`, `100`, `307`, `549`; `example.toml:15`; `shell.mdx:37`, `242` | **Kept** (`REF-11`): point 2 |
| `[control_center.calendar] show_week_numbers` | bool | `false` | | A column of ISO 8601 week numbers left of the grid, with a divider | `src/config/config_types.h:1909`; `config_schema_control_center.cpp:23`; `tab.cpp:65`, `559`; `example.toml:311`; `cc.mdx:181`, `190` | **Kept** (`REF-11`): point 3 |

Neither key is validated. In the reference's Settings GUI, `date_format` is a text field under Shell ▸ General, label "Date Format", description "Default date format for shell UI without its own setting" (`src/shell/settings/settings_registry_shell.cpp:53-58`; `en.json:3490-3493`). `show_week_numbers` is a switch under Calendar ▸ General, label "Week Numbers", description "Show ISO 8601 week numbers alongside the calendar grid", available even when event sync is off (`src/shell/settings/settings_registry_services.cpp:67-73`; `en.json:3195-3198`; `cc.mdx:195`).

`date_format` is read by the home tab, the calendar tab, the desktop calendar widget and the plugin API (`src/shell/control_center/tabs/home_tab.cpp:117`; `tab.cpp:44`; `desk.cpp:79`, `281`; `src/app/application_services.cpp:656`). The documentation also names the lock screen (`shell.mdx:242`); the lock screen's source does not read it. The source wins (`REF-03`). In Shelly the calendar heading is its only reader.

`[shell] time_format` (`{:%H:%M}`, `src/config/config_types.h:1348`) is **not** read by the month view; its readers are the home tab, the weather tab and the plugin API (`home_tab.cpp:112`; `src/shell/control_center/tabs/weather_tab.cpp:989-1151`; `application_services.cpp:655`). Not kept by this file.

### Keys dropped with events and accounts

| Key | Default | Why dropped |
|---|---|---|
| `[control_center.calendar] show_events_card` | `true` | Events (`CLK-04`); `tab.cpp:64`, `213`, `629-641` |
| `[control_center.calendar] show_events_location` | `false` | Events |
| `[control_center.calendar] hide_past_events` | `false` | Events |
| `[control_center.calendar] past_events_threshold_minutes` | `30`, range 0 to 1440, step 5 | Events (`src/config/schema/ranges.h:18`) |
| `[calendar] enabled`, `dedupe_events`, `dedupe_ignore_patterns`, `refresh_minutes` (15, range 5 to 240), `event_date_format` (`%A %e %B`), `event_time_format` (`%H:%M`) | | Accounts, synchronisation, events (`config_schema_control_center.cpp:220-236`; `ranges.h:15`; `example.toml:288-294`) |
| `[calendar.reminders] *`, `[calendar.account.<id>] *` | | Reminders and accounts (`config_schema_control_center.cpp:61-218`) |

`[control_center.calendar]` is declared at `src/config/config_types.h:1907-1915`; `[calendar]` and its sub-tables at `config_schema_control_center.cpp:61-236`.

### The desktop widget's view options (for comparison only)

`show_events` (`true`), `show_week_numbers` (`false`), `show_events_location` (`false`), `font_family` (`""`) (`widgets.mdx:213-225`). Desktop widgets are a non-goal. Both hosts pass the same `MonthBuildOptions` (`view.h:50-62`); the desktop widget has no month-view option that the tab lacks.

## The month grid

| Rule | Behaviour | Source |
|---|---|---|
| Rows | **Always 6**, 42 cells, whatever the month. The grid's height is fixed at 6 cells and 5 gaps. | `view.cpp:264-273`, `368` |
| Columns | 7, stretched to the grid's width | `view.cpp:265-267` |
| First day of the week | From the locale: glibc's `_NL_TIME_FIRST_WEEKDAY` counted from `_NL_TIME_WEEK_1STDAY`; **Monday** when glibc is absent or reports nothing usable. Read again on every rebuild. | `view.cpp:199`; `format.cpp:476-501`; `format.h:24-25` |
| Leading cells | `(weekday of the 1st − first weekday + 7) % 7` days, 0 to 6, from the end of the previous month | `view.cpp:234-237`, `277-281` |
| Trailing cells | Whatever is left of the 42, from the start of the next month: 6 to 14 days | `view.cpp:282-286` |
| Year wrap | December's trailing days are January of the next year; January's leading days are December of the previous year | `view.cpp:235-240` |
| Day numbers | Plain decimal digits (`std::to_string`), no locale digits | `view.cpp:299` |
| Outside cells (previous or next month) | Shown, **dimmed**: label `on_surface_variant` at 75 %, normal weight. They are buttons: hover and press as any day. Never drawn as today or as selected, even when the date is today or the selection. | `view.cpp:314-317`; `button.cpp:133-145` |
| Clicking an outside cell | Selects that date **and** moves one month back or forward, with the slide animation | `view.cpp:331-336`; `tab.cpp:575-586` |
| In-month cells | Label `on_surface`, **bold**, no fill | `view.cpp:326-328`; `button.cpp:133-145` |
| Today, not selected | Label in `primary`, bold, no fill. Only when the shown month is the current one. | `view.cpp:320-328` |
| Selected day | The `Primary` button variant: `primary` fill, `on_primary` label, not bold | `view.cpp:318-319`; `button.cpp:56-72` |
| Selection on open | Today. So on opening, today is drawn **filled**; it changes to primary text only when another day is selected. | `tab.cpp:255-260`, `311-317`, `325-335` |
| Clicking an in-month cell | Moves the selection there; no animation. In the reference the selection drives the event list; it changes nothing else. | `tab.cpp:575-586` |
| Right click on any cell | Launches the default application for MIME type `text/calendar` and, if one was launched, closes the panel. Nothing visible happens otherwise. | `view.cpp:337-339`; `tab.cpp:587-592`; `cc.mdx:174` |
| Event dots | A strip under each day number, up to three coloured dots, reserved even when there are no events | `view.cpp:242-262`, `342-364`; `tab.cpp:522-527` |

### Weekday header

- One row above the grid, same columns and gap (`view.cpp:208-232`).
- Names: `strftime("%a")` of a `tm` with only `tm_wday` (and `tm_mday = 1`) set, starting from the first weekday (`view.cpp:200-206`). Abbreviated names in full as the locale gives them ("Mon", "Di", ...), not cut to one or two letters. They follow `LC_TIME`.
- Caption size, medium weight, one line (`view.cpp:221-229`).
- Colour: **Saturday and Sunday** (`tm_wday` 6 and 0) in `secondary`, the others `on_surface_variant` (`view.cpp:219`, `227`). Fixed to those two days whatever the locale's weekend.

### Week numbers

- Only with `show_week_numbers` (`view.cpp:374`).
- One number per row, left of the grid: the **ISO 8601 week of the row's Thursday column** (`std::format("{:%V}")`), so two digits, `01` to `53` (`view.cpp:378-388`; `cc.mdx:190`). With a Sunday-first locale the row's Sunday belongs to the previous ISO week; the row still carries its Thursday's number.
- Every row, outside days included; no header above the column (an empty spacer, `view.cpp:376`).
- Caption size, `on_surface_variant` at 70 %, aligned with the day buttons (`view.cpp:384-403`).
- In the tab: a 1 px divider in `outline_variant` between the column and the grid, inset one grid gap on each side (`view.cpp:410-425`; `tab.cpp:504-506`; `lib/ui/controls/separator.h:40`). The desktop widget has no divider (`desk.cpp:342-353`).
- Width: the larger of 0.55 of a day column and 1.45 × the caption size; the day columns share what is left (`tab.cpp:38-41`, `509-521`).

### Header and date heading

| Part | Behaviour | Source |
|---|---|---|
| Date heading | First line of the card: `[shell] date_format` formatted by `formatLocalTime`, title size, medium weight, `secondary`, one line, at most the card's width | `tab.cpp:97-121`, `548-551` |
| Clicking the heading | Back to today: current month, today selected, no animation. Does nothing when already there. No tooltip. | `tab.cpp:105-118`, `325-335` |
| Header row | Previous button, month title, next button, spread to the card's width | `tab.cpp:123-169` |
| Previous / next | Ghost icon buttons, glyphs `chevron-left` and `chevron-right` (swapped in right-to-left languages), 38 × 38. **No tooltip.** | `tab.cpp:131-167`; `style.h:43` |
| Month title | `%OB` (glibc's stand-alone month name) or `%B` elsewhere, a space, the year in plain digits: "November 2026". Title size + 4, bold, `on_surface`, centred, one line. | `view.cpp:45-57`, `185`; `tab.cpp:144-154` |
| Month title tooltip | "Today" while the view is not on the current month with today selected; none otherwise. In the tab the title has **no click action**, so the tooltip names an action it does not perform. In the desktop widget, clicking the title returns to today. | `view.cpp:186-191`; `en.json:347`; `lib/ui/controls/label.cpp:221-240`; `desk.cpp:116-119`; `widgets.mdx:229` |
| "Today" button | None besides the heading | |
| Tab title | "Calendar" in the control center's header, with an events-card toggle (`calendar-event` / `calendar-off`) | `tab.cpp:220-239`; `src/shell/control_center/control_center_panel.h:143` |

### Navigation

| Input | Effect | Source |
|---|---|---|
| Previous / next button | One month back / forward, animated | `tab.cpp:139`, `164`, `370-387` |
| Vertical wheel anywhere over the month card (over a button or the heading too: the event walks up to the card's input area) | Down: next month; up: previous. **One month per axis event**, whatever its step count. Touchpad streams are accumulated into notch-sized steps by the input layer. Horizontal scroll: nothing. | `tab.cpp:75-87`, `187`; `lib/render/scene/input_area.h:45-55`; `lib/render/scene/input_dispatcher.cpp:352-372` |
| Outside day | Select it and move to its month | `tab.cpp:575-586` |
| Heading | Back to today | `tab.cpp:105-118` |
| Keyboard | See "Keyboard" | |

**Lost steps.** A change that arrives while the previous one is still sliding out (the first 100 ms) cancels it, and the cancelled change is never applied: the animation manager drops a cancelled animation without its completion, and `cancelMonthSlide` clears the pending delta (`tab.cpp:375`, `389-402`, `444-452`; `lib/render/animation/animation_manager.cpp:84-86`). Two clicks or two wheel notches less than 100 ms apart therefore move one month, not two. A change during the slide-in phase is not lost.

## Colours by role

| Element | Role | Source |
|---|---|---|
| Card | `surface_container` fill, `outline_variant` border, radius XL | `tab.cpp:92-94`; `src/shell/control_center/tab.cpp:9-15`; `lib/ui/controls/flex.cpp:274-283` |
| Date heading | `secondary` | `tab.cpp:103` |
| Month title | `on_surface` | `tab.cpp:150` |
| Weekday names | `on_surface_variant`; Saturday and Sunday `secondary` | `view.cpp:227` |
| In-month day | `on_surface` text, no fill | `button.cpp:133-136` |
| Today (not selected) | `primary` text | `view.cpp:322-324` |
| Selected day | `primary` fill, `on_primary` text | `button.cpp:56-60` |
| Outside day | `on_surface_variant` at 75 % | `view.cpp:315-316` |
| Any day or nav button, hovered | `hover` fill, `on_hover` text | `button.cpp:137-138` |
| Ghost button, pressed | `surface_container` fill, `on_surface` text | `button.cpp:139-141` |
| Week numbers | `on_surface_variant` at 70 % | `view.cpp:391` |
| Week divider | `outline_variant` | `lib/ui/controls/separator.h:40` |

## Sizes

All reference sizes are multiplied by the control center's content scale (`tab.cpp:53`, `488`). Values at scale 1 (`style.h:9-44`):

| Item | Tab | Desktop widget |
|---|---|---|
| Card padding, gap between heading, header and grid | 12, 8 (the card style overrides the 12 given at `tab.cpp:91`) | gap 8 |
| Grid gap (rows and columns) | 8 | 4 |
| Header height; previous and next buttons | 38; 38 × 38 | 38 |
| Weekday row height | 17 (caption 13 + 4) | 20 |
| Day cell height | `(available − 17 − 6 × 8) / 6`, clamped to 36 to 48 | 43 |
| Day button (square) | `floor(min(cell − 5 − 2, column width, 44))` | `min(34, column width)` |
| Dot strip under each day | 5, plus a 2 px gap | 4, plus 2 |
| Day button radius | radius MD (6) × corner-radius scale | same |
| Width | The card's: 3/5 of the tab beside the events card, the whole tab without it | 340 (+ 28 with week numbers) |
| Fonts | heading 16 medium; month title 20 bold; weekdays 13 medium; days 14; week numbers 13 | same |

Sources: `tab.cpp:30-41`, `488-527`; `desk.cpp:26-36`, `215-247`, `326-353`; `view.cpp:221-224`, `298-309`, `389`.

## Animation

Only in the tab; the desktop widget changes month at once (`desk.cpp:297-304`).

| Phase | Duration | Easing | Motion | Source |
|---|---|---|---|---|
| Out | 100 ms (`animFast`) | ease-out cubic | The grid moves by the viewport's full width towards the side it leaves (next month: left), opacity 1 → 0.7 | `tab.cpp:404-422`, `424-455`; `style.h:9` |
| Swap | — | — | The month changes; the grid and month title are rebuilt | `tab.cpp:444-452`, `288` |
| In | 100 ms | ease-out cubic | From the opposite side to its place, opacity 0.7 → 1 | `tab.cpp:457-480` |

The grid's viewport clips (`tab.cpp:176`). The heading and the header do not move; the month title changes at the swap. A day click inside the month and a return to today are not animated (`tab.cpp:325-335`, `583-585`).

## When the view refreshes

| Trigger | Effect | Source |
|---|---|---|
| The tab becomes active (the clock opens the control center on it) | Back to today: offset 0, today selected, rebuilt | `tab.cpp:311-317`, `325-335`; `control_center_panel.cpp:609` |
| The panel closes | Reset to today, so the next open starts there; nothing is remembered | `tab.cpp:337-368` |
| Every minute while the tab is active | A repeating 1-minute timer, started at activation and **not aligned** to the minute, asks for a refresh (meant for fading finished events) | `tab.cpp:317-322` |
| Any refresh of the open panel (that timer, or any service change the control center listens to) | Update, then layout: the heading text is formatted again; the grid is rebuilt when the date, the shown month or the size changed | `src/shell/panel/panel_manager.cpp:1953-1963`, `3040-3077`; `lib/wayland/surface.cpp:1107-1112`; `tab.cpp:262-288`, `304-309` |
| The clock's tick | **Not delivered** to panels | `src/app/application_ui.cpp:1135-1145` |
| Desktop widget | On its host's tick it compares today's date and rebuilds when it changed | `desk.cpp:272-287` |

**Midnight while open:** the heading and the today marker follow within a minute, not at midnight. The selection stays on the old day. The shown month is an offset from the current month, so when the month changes at midnight the view moves with it: on 1 December a view left on November jumps to December, and the selected 30 November becomes a dimmed outside cell (`view.cpp:124-141`; `tab.cpp:262-288`).

**Time zone:** the system's. "Today" and the shown month come from `localtime_r` of the system clock (`view.cpp:124-131`); the heading from `formatLocalTime`, which calls `tzset()` first (`format.cpp:308-319`). The clock's `timezone` is not passed: the clock's left click is `panel-toggle control-center calendar`, with no zone (`src/shell/bar/widget_gesture_defaults.cpp:41`).

## Keyboard

The calendar tab handles no key of its own: it does not override `Tab::handleKey` (`tab.h:18-40`; `src/shell/control_center/tab.h:69-76`). What works comes from the control center and the button control:

| Key | Effect in the calendar tab | Source |
|---|---|---|
| Up / Down | Moves focus through the tab's focusable controls in tree order, wrapping: previous, next, then the 42 day buttons row by row | `lib/ui/split_pane_focus.cpp:129-138`; `lib/render/scene/input_dispatcher.cpp:36-46`, `414-440` |
| Tab / Shift+Tab | Jumps between the control center's sidebar and the tab's first or last control | `lib/ui/split_pane_focus.cpp:38-67`, `94-99` |
| Left / Right | Nothing inside the tab | `lib/ui/split_pane_focus.cpp:101-140` |
| Return, keypad Enter, Space | Activates the focused button: change month, or select a day (an outside day also changes month) | `button.cpp:232-242`; `src/config/config_types.cpp:164-169` |
| Ctrl+Tab, Ctrl+Shift+Tab | Next or previous control-center tab | `control_center_panel.cpp:429-438`; `config_types.cpp:184-187` |
| Escape | Closes the panel | `src/shell/panel/panel_manager.cpp:2182-2205` |
| Page Up / Page Down, Home | Nothing | |

The date heading is a label, not a button, and labels are not focus targets, so **returning to today has no keyboard path** (`tab.cpp:97-121`; `lib/render/scene/input_area.h:254`). There is no right-click equivalent either.

## Points to decide

Where the reference and the requirements pull apart, or where the reference is unclear. None is decided; each has a proposal (`SCOPE-03`).

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | `CLK-04`: "the reference's month view (today highlighted, month navigation, and whatever else that view shows)" | The month card shows the date heading, the header, the weekday row, the 6-row grid with outside days, the selection, and optional week numbers. The events card, event dots, the events toggle and the right-click launch sit around it. | The popup shows exactly the month card: date heading, header (previous, month and year, next), weekday row, 6 × 7 grid, week numbers when on. No events card, no dots and no reserved dot strip, no header toggle. Panel title: none; the month header is the popup's header, as `DESIGN.md` describes ("month navigation in the header"). |
| 2 | `REF-11`: a reference option is kept unless it depends on a non-goal | `[shell] date_format` (`%A, %x`) heads the month card. Its other readers (home tab, desktop widget, plugins) are non-goals. | Keep it, default `%A, %x`, as `[widget.clock] date_format`, following the precedent of `[widget.clipboard]` holding `[shell] clipboard_*` (Appendix A) and D136. Settings: Clock sub-page (`WGT-05`), group "Popup" (D29), label "Calendar date format", description "The date above the calendar's month grid, in the same tokens as the clock format." (The reference's "Date Format" reads as the clock's own date on that page.) Formatted with Shelly's clock formatter; an invalid format is shown as it is (D83). An empty format hides the heading line; the reference formats it to an empty string and keeps the label in the card (`format.cpp:310-312`; `tab.cpp:97-121`). |
| 3 | `REF-11` | `[control_center.calendar] show_week_numbers` (`false`) is a decoration of the month grid and works without accounts (`cc.mdx:195`) | Keep it as `[widget.clock] show_week_numbers`, default off, a switch on the Clock sub-page, group "Popup", label "Week numbers", description "Show ISO 8601 week numbers beside the month grid." Applies live (`CFG-06`). |
| 4 | Time zone: `CLK-01` gives the clock a `timezone`; the popup belongs to the clock | The month view uses the system's zone; the clock's zone is never passed | Copy the reference: the popup's "today" and heading follow the system's zone. A clock set to another zone can then show a different date from the popup's today; that is the reference's behaviour too. Alternative: follow the clock's `timezone`. |
| 5 | `DS-41`: every icon-only control has a tooltip; `NFR-06`: accessible names | Previous and next have neither | Tooltips and accessible names "Previous month" and "Next month" (new strings, English only, §1.4). |
| 6 | `NFR-06`, `DS-42`: panels fully keyboard-operable | No keys of its own; the heading (back to today) cannot be reached by keyboard; Left and Right do nothing | **Proposed, not in the reference:** the popup takes the keyboard while open, as the M3 panels do (D123). Focus starts on the selected cell (today). GTK's own focus movement: Tab and Shift+Tab through heading, previous, next and the grid; arrow keys between cells; Enter and Space activate. **Page Up / Page Down** change the month. The heading and month title are buttons, so "back to today" is reachable. Arrow keys at the grid's edge do not change the month. Escape closes (`DS-42`). |
| 7 | — | The month title's tooltip says "Today" but clicking it does nothing in the tab; in the desktop widget, and in its documentation, clicking it returns to today | Clicking the month title returns to today, as the desktop widget does, with the same "Today" tooltip while not on today. The date heading does the same, as in both hosts. |
| 8 | `DS-43`: one wheel notch is one step | One month per axis event; a second change within 100 ms of the first is lost | Every click and every wheel notch counts. A change during the animation finishes the running one at once and starts the next. |
| 9 | `DS-05`, `DS-10` | 100 ms out, 100 ms in, ease-out cubic, full-width slide with a fade to 70 % | A horizontal slide of the grid in the direction of travel, over a motion token (`--shelly-motion-page`, 240 ms, unless the design says otherwise); instant when GTK's animations are off (D123). The heading and header do not move. |
| 10 | — | Midnight while open: noticed within a minute; the selection stays on the old day; the shown month moves with the current month | Watch `TimeService` at minute precision while the popup is open (`NFR-02`), so the change shows on the minute. Otherwise copy the reference, except: when the selection was today, it moves to the new today. |
| 11 | `CLK-04` excludes accounts, sync, events, reminders | Right click on a day opens the default `text/calendar` application and closes the panel | Keep it: it is none of the excluded four, and GIO already provides the lookup (`g_app_info_get_default_for_type`); no new dependency. With no handler, nothing happens. Alternative: drop it as event-related. |
| 12 | — | Clicking an in-month day only moves the selection (its purpose is the event list) | Keep the selection as in the reference: it is how today is shown on opening (filled), and it is visible state. Alternative: drop selection and always draw today filled. |

## Dropped, and why

| Reference feature | Why |
|---|---|
| Event dots and the reserved dot strip under each day (`view.cpp:242-262`, `342-364`; `tab.cpp:522-527`) | Events (`CLK-04`, D43) |
| Events card, event list, "No events.", past-event toggle, event links (`view.cpp:434-715`; `tab.cpp:190-215`, `601-627`) | Events |
| Events-card toggle in the tab header (`tab.cpp:220-239`, `629-641`) and `show_events_card` | Events |
| `show_events_location`, `hide_past_events`, `past_events_threshold_minutes`; the whole `[calendar]` table with `[calendar.reminders]` and `[calendar.account.<id>]` | Accounts, synchronisation, events, reminders (`CLK-04`) |
| The calendar service's change callback (`tab.cpp:55-61`) and the 1-minute event-fade timer (`tab.cpp:311-323`) | Events; the date change is watched through `TimeService` instead (point 10) |
| Control-center chrome: sidebar, "Calendar" tab title, Ctrl+Tab tab switching | Control center is a non-goal (§1.3) |
| Desktop calendar widget and its `show_events`, `font_family` | Desktop widgets are a non-goal; font family comes from Appearance (`DS-12`) |
| Content scale applied to every size | Shelly sizes come from tokens (`DS-10`) |
| Swapping the chevrons in right-to-left languages (`tab.cpp:135`, `160`) | English only (§1.4) |
| `date_format` through the plugin API | Plugins are a non-goal |

## Edge cases to test

Grid, with the first weekday given:

| Month | First weekday | Expected |
|---|---|---|
| November 2026 | Monday | 6 October days (26 to 31), 30 November, 6 December (1 to 6); week numbers 44 to 49 |
| November 2026 | Sunday (`en_US`) | No October day, 30 November, 12 December (1 to 12); week numbers 45 to 50 (each row's Thursday) |
| February 2026 (starts on a Sunday) | Sunday | No January day; 28 February; 14 March days: the last two rows are all March |
| February 2026 | Monday | 6 January days (26 to 31), 28 February, 8 March |
| February 2028 | any | 29 days |
| December 2026 | Monday | 1 November day (30), 31 December, 10 January days; fifth row 28 December to 3 January 2027, week **53**; sixth row 4 to 10 January, week 1 |
| January 2027 | Monday | First row 28 to 31 December 2026 and 1 to 3 January, week 53 |

Others:

- Next from December reaches January of the next year; previous from January reaches December of the previous year; the same by clicking an outside day.
- First weekday from `LC_TIME`: `de_DE` and `en_GB` give Monday, `en_US` Sunday; a locale glibc reports nothing for falls back to Monday. Weekday and month names follow `LC_TIME`; `%OB` gives the stand-alone month name where the locale has one.
- Saturday and Sunday headers are `secondary` in every locale.
- On opening: current month, today filled. Click another day: it is filled, today turns to primary text. Navigate away and back: same. Heading or month title: back to today, no animation.
- Today shown as an outside cell (viewing October, 1 November in the last row): dimmed, not highlighted.
- Outside-day click: the date is selected and filled after the month changes.
- Week numbers switched on and off while the popup is open (`CFG-06`).
- `date_format = ""`: no heading line (point 2). `date_format = "{:%A %e %B}"`: "Tuesday 17 November". An invalid format: shown as typed.
- Two clicks on next within 100 ms: two months (point 8). Fast wheel: one month per notch.
- Midnight while open, including the last day of a month and of a year; resume from suspend across midnight; the system zone changed while open.
- A long month name with week numbers on, at the popup's minimum width: the title stays on one line.
- Keyboard only: open from the bar, change month, select a day, return to today, close (point 6).

## Notes for the port

- **Build the grid from Shelly's Button component**, not `Gtk::Calendar`: the stock widget has its own header, selection and styling (`DS-20`, `DS-21`).
- **Put the month model in `core/`**: for a year, month and first weekday, the 42 cells (date, in-month or not), the leading offset and the six week numbers. It is pure and unit-testable without a display (the table above is its test).
- **There is no first-weekday helper in Shelly yet.** `src/core/time_format.hpp:13-52` has `moment_at`, `now`, `format`, `shows_seconds` and `split_for_vertical`; `src/services/time_service.hpp:16-53` only ticks. Port `localeFirstDayOfWeek` (`format.cpp:476-501`) into `core/time_format` with the MIT notice (`REF-21`): `nl_langinfo(_NL_TIME_FIRST_WEEKDAY)` is a 1-based offset from the date packed into the pointer value of `nl_langinfo(_NL_TIME_WEEK_1STDAY)`; guard it with `__GLIBC__` and fall back to Monday. Read it on every rebuild, as the reference does.
- **Week numbers are the ISO week of each row's Thursday column**, `(4 − first weekday + 7) % 7`, not of the row's first day. `std::chrono` with `{:%V}`, or GLib's `g_date_time_get_week_of_year` on that Thursday, gives the same.
- **Names:** weekday headers are `%a` of a `tm` with only `tm_wday` set; the month is `%OB` on glibc, `%B` elsewhere; years and day numbers are plain digits.
- **Use the system zone throughout** (point 4): `time_format::now("")` for today and the heading, `time_format::format(date_format, …)` for the heading text.
- **The selection and the shown month reset on every open**; nothing is stored.
- **No literal values** (`DS-10`): the 75 % outside-day and 70 % week-number strengths need tokens; the roles map one to one onto Shelly's (`secondary`, `primary`, `on_primary`, `on_surface`, `on_surface_variant`, `outline_variant`). Hover and press use the Button component's own states.
- **Sizes:** the reference's tab grows cells between 36 and 48 px to fill a large card; the popup is `--shelly-popup-width` (336). Seven square day buttons of `--shelly-control-height` with a `--shelly-space-2` gap need 272 px; with week numbers on, the gap may have to drop to `--shelly-space-1`. To settle in the design, not here.
- **`milestone_of`** (`src/core/config/schema.cpp:628-661`): `widget.clock.*` is milestone 1; the two kept keys are M4 and need their own entries before that prefix, as `widget.bluetooth.connection_notifications` has.
- **`REF-12` and `WGT-05` disagree on placement**: the reference puts `date_format` under Shell ▸ General and week numbers under Calendar ▸ General; Shelly has neither page, and `WGT-05` puts widget settings on the widget's sub-page. Proposed: the Clock sub-page (points 2 and 3).
- **Do not copy the lost-step quirk** (point 8) or the unaligned minute timer (point 10); note them as differences when the popup is built.
- **The popup watches nothing while closed** (`NFR-02`): the `TimeService` watch is created on open and destroyed on close.

## Resolved in M4

| Point | Decision |
|---|---|
| 1 to 12 | D159 (the time zone and the right click asked as Q36) |
