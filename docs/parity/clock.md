# Parity: Clock widget

Parity record for the bar's Clock widget (`REF-10`): its settings (`CLK-01`, `CLK-02`), the format language, time zones, the layout on horizontal and vertical bars, the tooltip, when it updates, and its gestures. Reference version: Noctalia **5.5.0**. The month view that the clock opens (`CLK-04`) is **not** covered: `src/shell/calendar/calendar_view.cpp` was not read and needs its own parity file. What the bar does for every widget (hover, tooltip placement, scroll, fonts) is in `bar.md`.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `clock.cpp`, `clock.h` | `src/shell/bar/widgets/clock_widget.cpp`, `clock_widget.h` |
| `format.cpp`, `format.h` | `src/time/time_format.cpp`, `time_format.h` |
| `service.cpp`, `service.h` | `src/time/time_service.cpp`, `time_service.h` |
| `test` | `tests/time_format_test.cpp` |
| `clock.mdx` | `docs/user/bar/widgets/clock.mdx` |
| `tokens.mdx` | `docs/user/configuration/date-format-tokens.mdx` |

| File | Read | What it holds |
|---|---|---|
| `src/shell/bar/widgets/clock_widget.h`, `.cpp` | in full | The widget |
| `src/shell/bar/widgets/clock_widget_definition.h`, `.cpp` | in full | Its four settings |
| `src/time/time_format.h`, `.cpp` | in full | Formatting, time zones, the seconds test |
| `src/time/time_service.h`, `.cpp` | in full | Tick scheduling |
| `tests/time_format_test.cpp` | in full | Behaviour the reference pins with tests |
| `docs/user/bar/widgets/clock.mdx`, `docs/user/configuration/date-format-tokens.mdx` | in full | User documentation |
| `example.toml` | lines 651 to 660 | The commented `[widget.clock]` block |
| `src/shell/bar/widget_gesture_defaults.cpp` | in full | Default actions |
| `src/shell/bar/widget.h`, `widget.cpp` | in full | Settings every widget has |
| `src/shell/bar/widget_definition.h` | in full | How a setting's default is taken from the widget's `Options` struct |
| `src/shell/bar/bar.cpp` | `onSecondTick` (1610 to 1625), `updateWidgets` (3691 to 3724) | What a tick does |
| `src/app/application_ui.cpp`, `application_services.cpp` | the tick callback, precision provider, resume and unlock | Who drives the time service |
| `src/config/config_validate.cpp` | lines 482 to 523 | Validation of bar widgets |
| `src/config/config_service.cpp` | lines 222 to 264 | What a "component error" does |
| `src/config/config_types.cpp` | lines 562 to 641 | Common widget options |
| `src/shell/settings/widget_settings_registry.cpp` | lines 639 to 737 | Common widget settings in the reference's GUI |

**Not read:** `src/shell/calendar/calendar_view.cpp` and the control center's calendar tab (the month view); the desktop and lock-screen clock widgets (non-goals or separate features); the label and text renderer that apply `tnum`.

## Settings

### The clock's own keys, `[widget.clock]`

A default is the member initialiser in `ClockWidget::Options` (`src/shell/bar/widget_definition.h:418-425`).

| Key | Type | Default | Meaning | Source | Shelly |
|---|---|---|---|---|---|
| `format` | string | `{:%H:%M}` | Text on a horizontal bar; the fallback on a vertical bar | `clock.h:14`; `src/shell/bar/widgets/clock_widget_definition.cpp:10-12`; `clock.mdx:12` | **Kept**, `CLK-01` |
| `vertical_format` | string | `""` | Text on a vertical bar. Empty: derived from `format`. | `clock.h:15`; `clock_widget_definition.cpp:13-15`; `clock.mdx:13` | **Kept**, `CLK-01` |
| `tooltip_format` | string | `""` | Text of the tooltip. Empty: **no tooltip**. | `clock.h:16`; `clock_widget_definition.cpp:16-18`; `clock.mdx:14`; `clock.cpp:86-89` | **Kept**, `CLK-01`; see point 1 |
| `timezone` | string | `""` | IANA zone name for this clock. Empty: system local time. | `clock.h:17`; `clock_widget_definition.cpp:19-21`; `clock.mdx:15` | **Kept**, `CLK-01` |

None has a range or a list of allowed values. The values in `example.toml:652-654` and `clock.mdx:19-21` (`format = "{:%H:%M}\n{:%d/%m}"`, `vertical_format = "{:%H\n%M}"`, `tooltip_format = "{:%A, %B %d, %Y}"`) are examples, not defaults.

The clock does not read `[shell] time_format` (`{:%H:%M}`) or `[shell] date_format` (`%A, %x`) (`src/config/config_types.h:1348-1349`); the latter heads the control center's calendar tab (`src/shell/control_center/tabs/calendar_tab.cpp:44`).

### Keys every reference widget has

From `resolveCommonWidgetOptions` (`src/config/config_types.cpp:612-641`) and the GUI's common list (`src/shell/settings/widget_settings_registry.cpp:639-737`).

| Key | Type | Default | Meaning for the clock | Shelly |
|---|---|---|---|---|
| `font_weight` | int | unset: the bar's weight | Weight of the clock text. Read only when the value is an integer; the GUI offers "default" and twelve named weights. (`config_types.cpp:631-634`; `src/shell/bar/widget.cpp:346-347`; `widget_settings_registry.cpp:654-665`) | **Kept** as `CLK-02`: `0` inherits, else 400, 500, 600, 700 |
| `type` | string | the table's name | Lets several clocks exist, `[widget.clock-12h] type = "clock"` (`clock.mdx:23-25`; `src/config/config_types.h:465`) | Dropped: one of each widget (`WGT-01`) |
| `enabled` | bool | `true` | Create the widget | Replaced by `visible` (`WGT-01`) |
| `scale`, `font_scale` | float | `1.0` | Multiply the bar's scales; 0.2 to 2.5 (`config_types.cpp:562-610`) | Dropped: `BAR-05` |
| `font_family` | string | `""`: the bar's | Typeface | Dropped: `DS-12` |
| `color`, `icon_color` | colour | unset | Text colour; the clock has no icon | Dropped: not in §6.3 |
| `custom_label` | string | `""` | Extra text placed before the clock (`widget.cpp:135-159`, `184-215`) | Dropped: not in §6.3 |
| `show_glyph` | bool | `true` | No effect: the clock has no glyph node (`widget.cpp:217-231`) | Dropped: not in §6.3 |
| `anchor` | bool | `false` | Pin this widget, not the lane, to the bar's midpoint | Dropped: not in §6.3 |
| `interactive` | bool | `true` | `false`: no hover, tooltip or clicks | Dropped: not in §6.3 |
| `show_tooltip` | bool | the bar's | Hide the tooltip | Dropped: `WGT-04` |
| `scroll_repeat`, `enable_scroll` | string, bool | `auto`, `true` | The clock has no scroll action | Dropped |
| `capsule` and `capsule_*` | | | Capsule behind the widget | Dropped: non-goal (§1.3) |
| `actions` | table | | Rebind gestures | Dropped: non-goal (§1.3) |

## Format language

One formatter, `formatLocalTime` (and `formatTimezoneTime` for a named zone), serves `format`, `vertical_format` and `tooltip_format` (`clock.cpp:45-95`).

**In short:** the tokens are those of the C library's `strftime(3)`. They may be written bare (`%H:%M`) or wrapped in C++ chrono fields (`{:%H:%M}`); a wrapped spec is **also** given to `strftime`, not to `std::format`. `std::vformat` sees a format only when the strftime path does not apply or gives up (step 5).

### Procedure

`format.cpp:308-330`, in this order:

1. A null or empty format gives an empty string (`:310-312`; `test:36-39`).
2. The two characters backslash and `n` become a line break (`:72-84`, `:313`). A TOML basic string has already turned `\n` into a line break; this step covers literal strings and text typed into a settings field.
3. "Now" is the system clock cut to whole seconds, turned into local time with `tzset()` and `localtime_r` on every call, so a changed `TZ` is seen without a restart (`:314-319`; `test:69-74`).
4. The **strftime path** is taken when the format contains `%-`, or contains `%` and either has no `{` or has `{:` (`:86-88`).
   - No `{`: the whole string goes to `strftime` (`:232-234`).
   - Otherwise (`:236-278`): text outside braces is copied **literally**, so a `%` token there is not expanded; `{{` and `}}` give one brace; each `{...}` field must hold a colon and, after it, a `%`. Everything between the colon and the first `%` is thrown away (fill, alignment, width, the `L` flag), as is anything before the colon. The rest goes to `strftime`.
   - A field without a closing brace, without a colon or without a `%` abandons this path, and the whole format goes to step 5.
5. Otherwise `std::vformat(std::locale(""), format, local time)` (`:324-326`). A format without `%` and braces comes back unchanged. `{}` gives `2023-11-15 03:58:20` (`test:72`).
6. **Invalid format:** when `std::vformat` throws, the format string itself is returned and shown as the clock text (`:327-329`). There is no error, no log line and no validation of a format anywhere (`src/config/config_validate.cpp:482-523` checks only the time zone).

### Tokens

Whatever the C library's `strftime` accepts. The documentation lists (`tokens.mdx:23-100`):

| Group | Tokens |
|---|---|
| Time | `%H` `%k` `%I` `%l` `%M` `%S` `%p` `%P` `%R` `%T` `%r` `%X` `%z` `%Z` `%s` |
| Date | `%Y` `%y` `%C` `%m` `%B` `%b` `%h` `%d` `%e` `%F` `%D` `%x` `%c` |
| Week and day | `%A` `%a` `%u` `%w` `%j` `%U` `%W` `%V` `%G` `%g` |
| Literals | `%%` `%n` (line break) `%t` (tab) |
| Modifiers, between `%` and the letter | `-` no padding, `_` space padding, `0` zero padding, `^` upper case, `#` swap case, a width, `E` and `O` locale alternatives, `~` (below) |

Three tokens are handled by the reference itself, before `strftime` sees them:

| Token | Behaviour | Source |
|---|---|---|
| `%s` | Seconds since the Unix epoch, inserted as a number | `format.cpp:188-224`; `test:40-42` |
| `%Z` | The zone abbreviation is written into the spec first, because musl's `strftime` ignores `tm_zone` | `format.cpp:90-118`; `test:49-51` |
| `%~a` `%~A` `%~b` `%~B` `%~h` | The localised name with its first letter in upper case, by the rules of `LC_CTYPE`. `~` cannot be combined with another modifier. | `format.cpp:134-182`; `tokens.mdx:86` |

`%%` stays a literal percent sign through all three (`format.cpp:101-103`, `165-167`, `205-209`). An unknown letter after `%` is passed to `strftime` as it is; what comes out is up to the C library and is not pinned by the reference.

### Locale

- The process calls `setlocale(LC_ALL, "")` and then sets `LC_NUMERIC` to `C` (`src/main.cpp:273-274`). Names (`%A`, `%B`, `%p`) and locale formats (`%x`, `%X`, `%c`) therefore follow `LC_TIME`.
- The `std::vformat` path is given `std::locale("")` (`format.cpp:326`).
- The buffer for `strftime` starts at `max(64, 4 × length + 16)` bytes and doubles up to six times; a result that stays empty is returned as empty (`format.cpp:120-132`).

## Time zone

| Value | Behaviour | Source |
|---|---|---|
| `""` | System local time | `clock.cpp:47-50`; `format.h:37`; `test:44` |
| A name `std::chrono::locate_zone` knows (`Europe/Berlin`, `UTC`, `Pacific/Kiritimati`) | That zone, for the label and the tooltip. `%z` and `%Z` report it. Which names exist depends on the time-zone database of the C++ runtime; the reference does not pin it. | `format.cpp:343-393`; `clock.cpp:47-49`, `91-93`; `test:45`, `48-51` |
| Any other string, when the config is loaded | A config error, `unknown timezone "<value>"`, code `clock.timezone.unknown`. The whole `[widget.<name>]` table of that load is discarded: the widget keeps its previous settings, or its defaults if it had none. | `src/config/config_validate.cpp:513-519`; `src/config/config_service.cpp:248-257`; `test:46` |
| Any other string, when formatting | Falls back to local time, silently | `format.cpp:349-358`; `format.h:40-42` |

For a named zone the reference builds a `struct tm` by hand from the zone's local time, with `tm_isdst`, `tm_gmtoff` and `tm_zone` filled in, and runs the same procedure as above (`format.cpp:360-393`).

## Layout on a horizontal bar

The widget is one input area holding two labels (`clock.cpp:97-123`). Both labels use the widget's font weight and family, are centre-aligned, and ask for the OpenType feature `tnum`, tabular figures (`clock.cpp:102-106`, `113-117`). Colour: the widget's foreground, by default `on_surface` (`clock.cpp:132-134`). Base size: 14 px × the bar's scales (`lib/ui/style.h:38`; `clock.cpp:102`).

The formatted text is split at its **first** line break (`clock.cpp:20-26`, `209-213`):

| Text | Primary label | Secondary label |
|---|---|---|
| One line | The text, 14 px, one line | Hidden |
| Two or more lines | The first line, 14 px × **0.80** | Everything after the first break, 14 px × **0.72**, may itself have several lines |

(With a capsule the factors are 0.72 and 0.62; Shelly has no capsules. `clock.cpp:15-18`, `136-141`.)

- When both labels together are taller than the bar is thick, both sizes are multiplied by `thickness / height` (`clock.cpp:165-175`).
- The two lines are centred on each other by their ink, not by their boxes (`clock.cpp:177-190`).
- The widget is as wide as its widest line and as tall as its lines (`clock.cpp:163-164`, `194`).

## Layout on a vertical bar

The widget decides `vertical = height > width` of the bar (`clock.cpp:130`). Then:

- One label; any number of lines; maximum width the bar's thickness (`clock.cpp:150-152`). The size stays 14 px: the clock does not drop to the 13 px other widgets use on a vertical bar (`clock.cpp:140`).
- **`vertical_format` set:** it is formatted as it is (`clock.cpp:53-58`). Line breaks come from the format, as in `{:%H\n%M}`.
- **`vertical_format` empty** (the default): `format` is formatted, then every run of spaces, tabs and **colons** becomes one line break; a break at the start or the end is dropped (`clock.cpp:60-83`). `21:15` becomes `21` over `15`; `9:05 PM` becomes `9`, `05`, `PM`. Line breaks already in the text stay. Other separators stay: `04/05` remains one line.
- The documentation mentions only the colon (`clock.mdx:13`); the source also splits at spaces and tabs. The source wins (`REF-03`).
- A token wider than the bar is cut with an ellipsis (comment at `clock.cpp:60-63`).

## Tooltip

- Text: `tooltip_format` run through the same formatter and the same `timezone` (`clock.cpp:86-95`).
- **Default `""`: the clock has no tooltip.** An empty result removes it (`clock.cpp:229-231`).
- The text is recomputed on every update of the widget, not when the tooltip opens (`clock.cpp:226-235`). A tooltip that is showing is replaced in place (see `bar.md`, Tooltips).
- It is a plain text tooltip: 13 px, at most 280 px wide and three lines (`bar.md`).

## When it updates

| Step | Behaviour | Source |
|---|---|---|
| Does the label need seconds? | Decided **once, at construction**: `format` or `vertical_format` shows seconds. Both are tested whatever the bar's orientation. | `clock.cpp:29-33`; `clock.h:34-37` |
| Does the tooltip need seconds? | Only while it can show: `tooltip_format` shows seconds, tooltips are on, and the pointer is over the clock | `clock.cpp:35-43` |
| "Shows seconds" | A `%` conversion whose letter, after flags (`-_0^#`), digits and an `E` or `O`, is one of `S T X r c s`. `%%` is skipped. The raw string is scanned; braces are ignored. | `format.cpp:283-306`; `test:76-84` |
| Precision | The time service runs at second precision when any widget asks for it, else at minute precision. It is asked again before every sleep of the main loop. | `service.h:18-24`, `33-35`; `service.cpp:44-46`; `src/app/application_ui.cpp:1146`, `1191-1203` |
| Wake-up | At the **next boundary of the wall clock**: `floor(now) + 1` second or minute, the remaining time rounded up to a millisecond, at least 1 ms. Not a fixed interval. | `service.cpp:13-18`, `48-58` |
| Tick | Fires only when the whole second has changed since the last tick | `service.cpp:60-71` |
| Bar | On a tick, a bar is updated when the minute has changed since the last tick, or one of its widgets wants seconds. The first tick of a new minute counts even when it is late. | `src/shell/bar/bar.cpp:1610-1625`; `src/shell/bar/bar.h:209-212` |
| Update | The widget formats again and changes a label only when its text changed | `clock.cpp:197-224` |
| Lock screen | While it is active the bar gets no ticks; unlocking forces one | `src/app/application_ui.cpp:1135-1145`, `343-344` |
| Resume from suspend | Forces a tick ("the time poll deadline is monotonic and stalls across suspend") | `src/app/application_services.cpp:1292-1293`; `service.cpp:73-76` |

So with the default format the clock wakes once a minute, on the minute. With seconds in `format` it wakes every second, on the second. With seconds only in the tooltip it wakes every second only while hovered.

## Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | `panel-toggle control-center calendar`: the control center, calendar tab (`src/shell/bar/widget_gesture_defaults.cpp:41`, `105`) | Toggle the calendar popup near the widget (`CLK-04`, `DS-44`) |
| Middle click | `settings-open-widget`, the default of every widget (`widget_gesture_defaults.cpp:14-18`) | Dropped: not in `DS-44` |
| Right click | None | None |
| Scroll | None | None |

Because a button action is bound, the pointer becomes a hand over the clock and the bar's hover highlight applies (`src/shell/bar/widget.cpp:423-426`; `bar.md`).

## Glyph and width

- **No glyph.** The widget creates two labels and nothing else (`clock.cpp:97-123`). The `clock` glyph in the reference's widget picker is not drawn on the bar (`src/shell/settings/widget_settings_registry.cpp:235`).
- **Tabular figures:** yes, `tnum` on both labels.
- **Reserved width: none.** The minimum width is set to 0 and the widget takes the measured width of its text on every update (`clock.cpp:151`, `163`, `194`). With a font that has tabular figures, `21:15` and `21:16` are equally wide; `Monday` and `Wednesday` are not, and the widget's width changes with them.
- In the centre lane the lane as a whole is centred (`bar.md`), so a clock alone there stays centred when its width changes; widgets beside it in the same lane move.

## Points to decide

Where the reference and the requirements pull apart. None is decided; each has a proposal (`SCOPE-03`).

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | §6.3 Clock: "Tooltip: per `tooltip_format`; a full date by default". `WGT-04`: every widget has a tooltip. But `CLK-01`: defaults "as in the reference". | Default `tooltip_format` is `""`, which means no tooltip | Default `{:%A, %B %d, %Y}`, the example the reference documents for this key (`example.toml:654`); it gives "Tuesday, November 17, 2026". The alternative is `%A, %x`, the reference's `[shell] date_format` default, which follows the locale's date order. Also to settle: what an emptied `tooltip_format` does in Shelly (no tooltip as in the reference, or the default text because of `WGT-04`). |
| 2 | `DS-04`: values that change "reserve the width of their widest value" | Tabular figures only; no reserved width | New in Shelly. For an arbitrary format the widest value is not known in advance (`%A`, `%B`). Proposal: measure the current text with every digit replaced by the widest digit, and never shrink within a minute; accept a change when a name changes. |
| 3 | `CLK-02`: `font_weight = 0` means inherit; four weights | The key absent means inherit; any integer weight | Keep Appendix A. `CLK-02` is tagged `[NEW]` but matches the reference's per-widget `font_weight`. |
| 4 | `CFG-07`, D21: invalid values are reported and replaced | An invalid format is shown as the clock text, unreported. An invalid zone is a config error that discards the widget's whole table. | Format: copy the reference (the text shows the mistake; no format is provably wrong before it is tried). Zone: report it in `--check-config` and use local time; do not discard the other keys. |
| 5 | `CLK-04`: left click opens a calendar popup near the widget | Left click opens the control center on its calendar tab | As required; the control center is a non-goal |

## Dropped, and why

| Reference feature | Why |
|---|---|
| Several clock instances (`type = "clock"`) | Each widget exists once (`WGT-01`) |
| Middle click opens the widget's settings | Not in `DS-44` |
| `[widget.clock.actions]`, `scroll_repeat` | Custom widget actions are a non-goal (§1.3) |
| `capsule*`, and the smaller two-line factors 0.72 and 0.62 that go with a capsule | Capsules are a non-goal |
| `scale`, `font_scale`, `font_family`, `color`, `custom_label`, `show_glyph`, `anchor`, `interactive`, `show_tooltip` | Not in §6.3; size, family and colour come from the bar (`BAR-05`, `DS-12`, `BAR-04`) |
| Control center calendar tab as the click target | Non-goal; replaced by the popup of `CLK-04` |
| Desktop clock widget, lock-screen clock widget | Desktop widgets are a non-goal; the lock screen has its own section (§6.6) |
| Discarding the whole widget table on an invalid zone | Shelly's config reports and replaces single values (D21) |

## Edge cases to test

Formats, with local time Monday 4 May 2026, 09:05:07 (the example of `tokens.mdx:14-21`):

| `format` | Shown |
|---|---|
| `{:%H:%M}` | `09:05` |
| `%H:%M` | `09:05` |
| `{:%-I:%M %p}` | `9:05 AM` |
| `{:%A}\n{:%Y-%m-%d}` | `Monday` over `2026-05-04`, in the two-line layout |
| `{:%H:%M} %p` | `09:05 %p`: text outside braces is literal once braces are used |
| `{:>8%H:%M}` | `09:05`: the fill and width are thrown away |
| `{{{:%H}}}` | `{09}` |
| `100%% {:%H}` | `100%% 09`: outside braces `%%` is not collapsed |
| `%H%%` | `09%` |
| `{}` | `2026-05-04 09:05:07`, and it is **refreshed only once a minute**, because the seconds test looks only at `%` conversions |
| `{:%H:%M` | `{:%H:%M`: unclosed brace, the format itself |
| `{:%H} {}` | The format itself: the second field has no argument |
| `hello` | `hello` |
| `{} %H` | `2026-05-04 09:05:07 %H`: a `%` with braces but no `{:` goes to `std::vformat` |
| `""` | Empty text (`test:36-39`). How much room the empty widget takes on the bar was not checked. |

Others:

- `%S`, `%T`, `%X`, `%r`, `%c`, `%s`, `%OS`, `%-S` in `format`: updates every second. `%R`, `%x`, `%%S`: once a minute (`test:76-84`).
- Seconds only in `tooltip_format`: the tooltip counts while hovered; the main loop goes back to minute wake-ups when the pointer leaves.
- Seconds only in `vertical_format` on a horizontal bar: the reference still wakes every second.
- The label changes within a few milliseconds of the minute, not up to a minute late.
- After suspend and after unlocking: correct at once.
- `TZ` or the system zone changes while running: the next update shows the new zone.
- `timezone = "UTC"` with `%Z` and `%z`: `UTC`, `+0000`. `timezone = "Europe/Berln"`: reported; local time shown.
- A zone across midnight from local time: the date tokens of label and tooltip follow the zone.
- Daylight-saving change: the label follows without a restart.
- Vertical bar, default settings: `09` over `05`. `format = "{:%-I:%M %p}"`: three lines. `vertical_format = "{:%H\n%M\n%S}"`: three lines, every second.
- Two-line format on a 24 px bar: both lines shrink to fit.
- A locale with other day and month names: `%A`, `%B` follow `LC_TIME`; `%~A` capitalises the first letter.
- Width: `09:05` to `09:06` does not move a neighbour in the lane.

## Notes for the port

- **`{:%H:%M}` looks like `std::format` and is not.** The spec inside the braces goes to `strftime`. Formatting it with `std::format` or `fmt` chrono support gives different results: no `%-I`, `%k`, `%l`, `%P`, `%s`, `%^B`, and names that are not localised without the `L` flag. Port `time_format.cpp` as it is; it has no dependency on the reference's renderer or main loop and belongs in `core/`. Keep the MIT notice (`REF-21`).
- **Text outside braces is literal once a brace field is present**; `%` tokens there are not expanded. A bare format has no such split.
- **An invalid format is displayed, not rejected.** Do not add a validator that refuses formats the reference accepts.
- **`{}` prints seconds but updates once a minute.** A quirk of the reference; copying `formatShowsSeconds` copies it. Note it rather than fix it silently.
- **The default tooltip is nothing.** The requirement wants a date (point 1); whatever is decided has to be the schema default of `tooltip_format`, visible and editable in Settings (`CFG-02`).
- **Sleep until the boundary, not for an interval.** A 60 s timer started at an arbitrary second shows the wrong minute for up to 59 s. Compute the time to the next whole minute (or second) from the wall clock before every sleep, round up, and compare the whole second on waking. GLib timeouts run on the monotonic clock, so a tick must be forced after resume and after a step of the wall clock; the reference does it on resume and on unlock.
- **Second ticks are switched on by hover** when only the tooltip shows seconds. The decision is re-made before every sleep, not once.
- **Whether a format shows seconds is fixed when the widget is built** in the reference, because every config change rebuilds the widget there. Shelly applies settings live (`CFG-06`): recompute it when `format`, `vertical_format` or `tooltip_format` changes.
- **The vertical fallback splits at colons, spaces and tabs**, collapses runs, and keeps existing line breaks. The documentation names only the colon.
- **Two lines on a horizontal bar are two labels of different sizes** (0.80 and 0.72 of the bar's text size), split at the first line break only, and shrunk together when they do not fit the bar.
- **On a vertical bar the clock keeps the full text size**; other widgets' labels go from 14 to 13 px there.
- **`tnum` needs a font that has it.** With a font without tabular figures the clock's width changes every minute in the reference too. `DS-04` asks for more than the reference does (point 2).
- **Check `timezone` twice**: when the config is read, to report it, and again when formatting, to fall back to local time. The formatter must never throw into the main loop (`NFR-04`).
- **Locale:** names come from `LC_TIME` through the C locale. GTK sets the locale from the environment at start-up; nothing in Shelly may reset `LC_TIME` to `C`. The reference resets only `LC_NUMERIC`.
- **The calendar popup needs its own parity file** before `CLK-04` is built. Two things for it were seen on the way: the first day of the week comes from the locale through glibc's `_NL_TIME_FIRST_WEEKDAY`, with Monday as the fallback (`format.cpp:476-501`), and the calendar's header uses `[shell] date_format`, default `%A, %x` (`src/shell/control_center/tabs/calendar_tab.cpp:44`).

## Resolved in M1

| Point | Decision |
|---|---|
| 1 (tooltip default) | D82: `{:%A, %B %d, %Y}`; an emptied format means no tooltip. To confirm (Q10) |
| 2 (`DS-04` width) | D84: tabular figures only for now; open (V3) |
| 3 (`CLK-02`) | Appendix A kept: `0` inherits, else 400, 500, 600, 700 |
| 4 (invalid format and zone) | D83: a bad format is shown as it is; a bad zone is reported and replaced by the system's |
| 5 (left click) | The calendar popup, M4 (`CLK-04`) |
