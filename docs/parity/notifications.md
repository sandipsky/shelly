# Parity: Notifications

Parity record for the notification feature (`REF-10`): the `org.freedesktop.Notifications` daemon, the notification model (ids, replacement, timeouts, filters, Do Not Disturb, history), history persistence, toasts, the history panel, the bar widget and the `[notification]` keys (`NOT-01` to `NOT-07`, `NTW-01`, `NTW-02`, `CFG-03`). Reference version: Noctalia **5.5.0** (D31). The DND kind of the OSD is in `osd.md`; how a panel surface is placed and closed is D122 and D123.

## Source

Read from the local checkout `../noctalia-main` on 2026-11-18. Paths are relative to it. Short names used below:

| Short name | File |
|---|---|
| `svc.cpp` | `src/dbus/notification/notification_service.cpp` |
| `mgr.cpp`, `mgr.h` | `src/notification/notification_manager.cpp`, `.h` |
| `n.h` | `src/notification/notification.h` |
| `filter.cpp` | `src/notification/notification_filter.cpp`, `.h` |
| `store.cpp` | `src/notification/notification_history_store.cpp`, `.h` |
| `name.cpp` | `src/notification/notification_display_name.cpp` |
| `toast.cpp` | `src/shell/notification/notification_toast.cpp`, `.h` |
| `tab.cpp` | `src/shell/control_center/tabs/notifications_tab.cpp`, `.h` |
| `widget.cpp`, `def.cpp` | `src/shell/bar/widgets/notification_widget.cpp`, `notification_widget_definition.cpp` |
| `schema.cpp` | `src/config/schema/config_schema_notifications.cpp` |
| `types.h` | `src/config/config_types.h` (`NotificationConfig`, `NotificationFilterConfig`) |
| `reg.cpp` | `src/shell/settings/settings_registry_notifications.cpp` |
| `app_svc.cpp` | `src/app/application_services.cpp` (`syncNotificationDaemon`, name watch) |
| `su.h` | `lib/util/string_utils.h` (`sanitizeMarkup`) |
| `notifications.mdx`, `widget.mdx` | `docs/user/services/notifications.mdx`, `docs/user/bar/widgets/notifications.mdx` |
| `en.json` | `assets/translations/en.json` (cited by key) |

`svc.cpp`, `mgr.cpp`, `mgr.h`, `n.h`, `filter.cpp`, `name.cpp`, `schema.cpp`, `reg.cpp` and `notifications.mdx` were read in full; `store.cpp` for its JSON layout (encryption is not ported); `app_svc.cpp` lines 150 to 260. `toast.cpp` (3337 lines), `tab.cpp`, `widget.cpp` and `def.cpp` were read in full by a helper and summarised with line citations; the points below that rest on that summary are the toast, panel and widget sections. Not read: `kde_notification_client.cpp` (KDE is not a target), `sound_player.*` (no sounds, point 6).

## Settings

### `[notification]` (`types.h:899-929`, `schema.cpp:112-244`)

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `enable_daemon` | bool | `true` | | Kept. Off releases the bus name; toasts of Shelly's own notifications still work |
| `show_app_name` | bool | `true` | | Kept |
| `colorize_icons` | bool | `false` | | **Dropped** (`NOT-06`, theme engine) |
| `show_actions` | bool | `true` | | Kept |
| `show_progress_bar` | bool | `true` | | Kept |
| `group_by_app` | bool | `true` | | Kept |
| `position` | string | `top_right` | `top_right`, `top_left`, `top_center`, `bottom_right`, `bottom_left`, `bottom_center` (`reg.cpp:285-290`; the schema checks nothing) | Kept as a choice of those six |
| `layer` | string | `top` | `top`, `overlay` | Kept as a choice |
| `scale` | float | `1.0` | 0.5 to 2.5, step 0.05 | Kept. Shelly has no `ui_scale`; this alone scales toasts |
| `width` | int | `360` | 240 to 500, step 10 | Kept |
| `background_opacity` | float | `0.97` | 0 to 1 | Kept |
| `border` | bool | `true` | | Kept |
| `border_color` | colour spec | `outline_variant` | a palette role or a hex colour | Kept (point 24) |
| `border_width` | float | `1.0` | 0 to 6, step 0.5 | Kept |
| `follow_focused_output` | bool | `false` | | Kept |
| `offset_x` | int | `20` | no range in the schema; the Settings stepper is 0 to 200 (`reg.cpp:317`) | Kept, 0 to 200 (point 23) |
| `offset_y` | int | `8` | as `offset_x` | Kept, 0 to 200 |
| `monitors` | string list | `[]` | connector names or description words | Kept (point 25) |
| `newest_on_edge` | bool | `false` | | Kept |
| `collapse_on_dismiss` | bool | `true` | | Kept |
| `keep_dismissed_in_history` | bool | `true` | | Kept |
| `history_retention_hours` | int | `0` | 0 to 8760 | Kept |
| `max_visible` | int | `0` | 0 to 20 | Kept |
| `filter_order` | string list | `[]` | filter names | Kept: the order filters are tried in |
| `blacklist`, `blacklist_allow_critical`, `allowed_urgencies` (top level) | | | | **Dropped**: read only to convert configurations written for older reference versions (`schema.cpp:137-241`); no Shelly configuration predates filters |

### `[notification.filter.<name>]` (`types.h:343-360`, `schema.cpp:65-110`)

| Key | Type | Default | Meaning | Shelly |
|---|---|---|---|---|
| `enabled` | bool | `true` | | Kept |
| `match` | string | `""` | One case-insensitive token: equal to the app name, desktop entry or category, or contained in the app name | Kept |
| `match_content` | string | `""` | ECMAScript regex, case-insensitive, searched in summary or body; an invalid one makes the filter never match | Kept |
| `show_toast` | bool | `true` | | Kept |
| `save_history` | bool | `true` | | Kept |
| `play_sound` | bool | `true` | | **Dropped** (point 6) |
| `bypass_dnd` | bool | `false` | | Kept |
| `allow_permanent` | bool | `true` | false turns a timeout of 0 into 6000 ms | Kept |
| `override_duration` | int, optional | unset | ms; replaces the timeout | Kept, 0 to 3 600 000 |
| `allowed_urgencies` | string list | `[]` | `low`, `normal`, `critical`; empty or all three means all | Kept |
| `matches`, `allow_critical` | | | Legacy forms | Dropped, as the top-level legacy keys |

A filter with neither `match` nor `match_content` never matches. Filters are tried in `filter_order`, then the rest in name order; the first enabled match wins (`filter.cpp:115-150`). A name is made of letters, digits, `-` and `_` (`filter.cpp:13-33`).

### `[widget.notifications]` (`def.cpp:7-14`)

| Key | Type | Default | Shelly |
|---|---|---|---|
| `hide_when_no_unread` | bool | `false` | Kept. Shown when false, or when something is unread, or while its panel is open |

### Settings page (`REF-12`, `reg.cpp:243-407`)

Notifications page, in the reference's groups and order: **General** (`enable_daemon`, `show_app_name`, `show_actions`, `show_progress_bar`, `collapse_on_dismiss`), **Toasts** (`layer`, `position`, `newest_on_edge`, `scale`, `width`, `offset_x`, `offset_y`, `max_visible`, `background_opacity`, `border`, `border_color`, `border_width`, `follow_focused_output`, `monitors` shown only while `follow_focused_output` is off), **History** (`group_by_app`, `keep_dismissed_in_history`, `history_retention_hours`), **Filtering** (the filter editor). `NOT-02` lists `collapse_on_dismiss` under Toasts; the reference's own Settings has it under General, which `REF-12` follows. `hide_when_no_unread` sits on Bar › Widgets › Notifications. Labels and descriptions come from `en.json` (`settings.schema.notifications.*`) in Shelly's sentence case.

## Daemon

- **Bus name** `org.freedesktop.Notifications` on the session bus, object `/org/freedesktop/Notifications`, flags allow-replacement and do-not-queue (`svc.cpp:49-78`). Failing to get it posts an internal low-urgency notification "DBus notifications disabled" with the reason (`app_svc.cpp:225-245`); a `NameOwnerChanged` for the name retries (`app_svc.cpp:236-255`). `enable_daemon = false` releases it (`app_svc.cpp:177-184`).
- **Methods** (`svc.cpp:102-147`): `Notify`, `GetCapabilities` → `actions`, `activation-token`, `body`, `persistence`, `inline-reply` (no `body-markup`, `body-hyperlinks`, `body-images`, `icon-static`, `sound`); `GetServerInformation` → name, vendor, version, `1.2`; `CloseNotification(id)` → `org.freedesktop.Notifications.Error.NotFound` when unknown; `InvokeAction(id, key)` (a reference extension) → `…Error.InvalidAction` when empty or not available; `GetNotifications` (extension; dropped, point 27).
- **Signals**: `NotificationClosed(id, reason)`, `ActionInvoked(id, key)`, `ActivationToken(id, token)` (sent before `ActionInvoked`), `NotificationReplied(id, text)`. Each is addressed to the notification's sender only (`svc.cpp:500-622`).
- **Ingest** (`svc.cpp:211-454`):
  - app name, summary, body, action keys and labels, icon, category and desktop entry are cut to 1024 bytes at a UTF-8 boundary;
  - the body goes through `sanitizeMarkup` (`su.h:429-510`): the tags `b i u br br/ br / /br`, `a href=…`, `/a`, `img src=…` are removed (case-insensitive, spaces trimmed), every `br` form becomes a line break, `&lt; &gt; &amp; &quot; &apos;` are decoded, anything else stays as written. The summary is plain text;
  - actions: pairs with an empty key are dropped, a blank label becomes "Action"; more than six pairs are cut to six (`mgr.cpp:284-290`);
  - urgency from the `urgency` byte hint (0 low, 1 normal, 2 critical; anything else normal); `transient` (bool), `category`, `desktop-entry` hints;
  - icon: `app_icon`, replaced by `image-path` or `image_path` when present; it is an app icon only when `app_icon` is set, not a URL, and no image hint exists;
  - image data: the first of `image-data`, `image_data`, `icon_data` that decodes as `(iiibiiay)`; otherwise a readable local `image-path` file decoded to pixels at once, so screenshot tools that reuse one file keep their picture (`svc.cpp:352-425`);
  - with no icon and no image, the desktop entry's `Icon=` becomes the app icon (`mgr.cpp:292-301`);
  - timeout: 0 persistent, below 0 → 6000 ms, above 0 as given (`mgr.h:31-47`). No per-urgency default, no clamp.

## Model (`mgr.cpp`)

- **Ids** count from 1. `replaces_id` naming a live notification updates it in place (same id; restarts its timeout, moves its history entry to the newest place, keeps its `seen`); an `Updated` event only when something changed. Otherwise it is a new notification with a new id (`mgr.cpp:330-400`).
- **Duplicates**: a new notification identical to a live one (origin, app, summary, body, sender) received less than 1 s earlier returns that one's id and shows nothing (`mgr.cpp:406-413`).
- **Expiry**: the earliest expiry drives one timer; an expired notification closes with reason 1 (Expired). A notification with at least one action that expires keeps its `NotificationClosed` back until it is dismissed, an action is invoked from history, its entry leaves history, or the shell exits (then reason Expired) (`mgr.cpp:684-689, 1047-1057`). Its actions stay invokable from history meanwhile.
- **Close reasons**: 1 Expired, 2 Dismissed (by the user), 3 ClosedByCall.
- **Filters** (`mgr.cpp:818-853`): a match whose `allowed_urgencies` excludes the urgency suppresses everything; otherwise toast = `show_toast`, history = `save_history` (and the history rules below), bypass = `bypass_dnd`, `override_duration`, `allow_permanent`. Neither toast nor history: fully suppressed; the caller still gets an id, `CloseNotification` on it succeeds (`mgr.cpp:855-860`, `627-635`).
- **Do Not Disturb**: an in-memory flag, off at start (point 8). Policies Respect (default), Bypass (`bypass_dnd`). While on, Respect notifications get no toast but are stored, counted unread, and expire as usual. Critical urgency does **not** bypass it.
- **History** (`mgr.cpp:78-212, 709-741`):
  - kept for external notifications that are not low urgency and not transient, when the filter allows;
  - newest last in storage, shown newest first; at most 100 entries, the oldest dropped;
  - an entry is `active` while its notification is live; closing keeps it in place with its reason;
  - `keep_dismissed_in_history = false`: dismissing a toast removes its entry; expiry and closing by the sender do not;
  - `history_retention_hours > 0`: inactive entries older than that are removed, checked every 60 s;
  - **unread**: an entry starts unseen; ClosedByCall marks it seen; opening the history marks all seen; clearing marks all seen. A notification arriving while the history is open is marked seen (`application.cpp:124-126`).
- **Internal notifications** (Shelly's own: config problems, Wi-Fi and Bluetooth messages, a daemon that cannot start) are toast-only and never enter history (`mgr.cpp:78-80`). Their actions run in-process.

## Persistence (`store.cpp`)

The reference encrypts; Shelly stores plaintext in user-only files (`NOT-05`, D44), in the layout of the reference's earlier plaintext version: `$XDG_STATE_HOME/shelly/notification_history.json` (`{"version": 2, "next_id", "change_serial", "entries": [{"notification": {...}, "active", "seen", "close_reason", "event_serial"}]}`, fields as `store.cpp:439-520`) and images in `notification_history_assets/` (0700), one file per image named by a hash of its pixels, downscaled to at most 96 px a side (`store.cpp:113`). Images no entry names are deleted when the file is written. Loading drops entries the history rules would not keep, caps at 100, and keeps ids from colliding with ones handed out since start.

## Toasts (`toast.cpp`)

### Surfaces and outputs

- One layer surface per output, namespace `noctalia-notification` (Shelly `shelly-toast`, `ARCH-25`), layer `top` or `overlay` (`layer`), keyboard none, exclusive zone 0. Anchored top and bottom (full height) and to the side of `position` (`_left`, `_right`; `_center` neither side). The input region is the union of the cards, so the gaps pass clicks through.
- `offset_y` is the margin from the top and bottom; `offset_x` the distance of the card from the side edge (part of it inner padding, part layer margin). `_center` ignores `offset_x`.
- Without `follow_focused_output`: every output matching `monitors` (empty = all; exact connector, or a whole word of description, make, model or serial; none connected = all) shows the same stack; positions are computed against the tallest output and a card that does not fit a shorter one is left off it. With it: each toast stays on the output focused when it arrived; each output has its own stack; `monitors` is ignored; a toast whose output goes away moves to the focused one.
- Surfaces exist only while toasts do; hotplug adds and removes them; a change of position, layer or monitors rebuilds them.

### Card

Width `width × scale`; content clipped at 320 × scale high. Progress bar at the top (inset 12, 3 high), then a row: icon slot (45, or 38 when `show_actions` is off), and a text column of the summary (bold, at most 2 lines), the body (at most 3 lines, hidden when blank), the action buttons, the inline-reply row while replying, and the app name right-aligned in caption size when `show_app_name`. A close button sits top right. Leading blank lines of summary and body are trimmed. No timestamp. Fill `surface` at `background_opacity`; border `border_color` at `border_width × scale` (none when `border` is off). Everything scales with `scale`.

### Stacking

- Gap 8 × scale. With `newest_on_edge` off, a new toast takes the first gap from the anchored edge that fits it, else follows the last; on, it goes against the edge and pushes the others away, newest first.
- A toast that does not fit waits in a queue (its timeout paused) and appears, oldest first, when room frees, with its full timeout again.
- `max_visible` (0 = as many as fit): after placing, the oldest placed toasts beyond the limit go back to the queue (no exit animation).
- `collapse_on_dismiss`: after a toast leaves (or hover ends), the rest slide together (200 ms); a hovered toast keeps its place. Off: gaps stay until a new toast fills one.
- An update that changes a toast's height re-places it; a toast it would overlap goes back to the queue.

### Time, hover, dismissal

- The countdown is the notification's timeout; persistent toasts have none. Hovering a card (or its buttons) pauses it; leaving resumes the remaining time. While the pointer is over a stack it does not collapse.
- **Progress bar** (`show_progress_bar`): shown for timed toasts and for critical ones; shrinks from both ends toward the centre; a persistent critical toast shows it full and still. Colour: low `on_surface` at 90 %, normal `primary`, critical `error`.
- Left click on the card: invokes the `default` action when there is one (pointer cursor then), whatever `show_actions` says; else nothing. Right click anywhere on the card: dismiss. Close button: dismiss. Middle click, scroll, swipe: nothing. Dismissing sends reason 2.
- Enter: 200 ms wipe from the anchored side, content fading in from 15 % of the way. Exit: 200 ms reverse wipe. Update: content flashes from 70 % opacity over 100 ms.

### Actions and reply

- `show_actions`: one button per action except `default` (at most six), wrapped in rows that fill the text width. Pressing one sends `ActivationToken` and `ActionInvoked`, then dismisses (reason 2). Off: no buttons, no reply.
- **Inline reply** (an action keyed `inline-reply`): its button opens a text field with a send button in place of the actions; Enter or send delivers `NotificationReplied` and dismisses; blank text is ignored. The surface takes the keyboard on demand only while a field is open; hovering or typing pauses the countdown.

### Urgency

Critical: border in `error`, at least 3 px (when `border` is on), progress bar in `error`, shown even when persistent. Critical toasts still expire on their timeout. Low: progress bar in `on_surface`. No other difference.

### Images

One slot, image or icon, never both: image data; else the icon as a readable path or `file://` URL; else an icon-theme name; else the glyph `bell`. Images fill the square (cover), corners rounded. Remote URLs are downloaded by the reference into `/tmp` (point 4).

### DND and replacement

While DND is on, Respect notifications show no toast; turning DND on removes those on screen at once (their timeouts run on). An update of a toast on screen changes it in place and restarts its full timeout; one waiting in the queue is replaced there.

## History panel (`tab.cpp`, as a panel near the widget, `NTW-02`)

- **Header**: Do Not Disturb (bell / bell-off button in the reference, no OSD from it) and Clear all (`trash`, destructive, no confirmation; shown only with history): closes every live notification with reason 2 and clears the history.
- **Date filter**: All, Today, Yesterday, Older (by local date of arrival); kept while the shell runs. Changing it slides the list.
- **List**, newest first. With `group_by_app`, entries group by display app name (nameless ones alone); groups ordered by their newest entry; a group of one is a plain entry. A collapsed group shows its newest entry with a count chip, "Expand group" and "Dismiss group" (the group's entries in the current filter). Expanded: a header card (icon, name, count, collapse, dismiss) and every entry indented by 16.
- **Entry**: icon slot 36 (image, path or theme icon, else `bell`); "App • 5 min ago" (caption); expand chevron when the text is longer than 2 summary lines or 3 body lines; dismiss (`trash`). Summary bold, "Untitled notification" when empty; body in `on_surface_variant`. Action buttons only while the notification's close is held back (expired with actions); pressing one invokes it, sends the close and drops the buttons. `inline-reply` cannot be answered from history. No unread marker, no critical treatment, clicking the card does nothing. Dismiss closes a live notification (reason 2) and removes the entry.
- **Relative time**: "just now", "N min ago", "N hr ago", "N day(s) ago", then a date; refreshed every 15 s while shown.
- **Empty**: "No Notifications" / "Recent notifications will show here."; with a filter that matches nothing: "Nothing here" / "No notifications match this filter."
- **Keys**: Delete removes the topmost item (a whole group, or an entry).
- Opening the history marks everything seen.

## Bar widget (`widget.cpp`)

- Glyph `bell`; `bell-off` while DND is on. A 6 px `primary` dot at the glyph's top right while something is unread and DND is off. No count.
- Left click: the history. Right click: DND on or off, with the DND OSD. Middle click: Settings (dropped, `DS-44` has no middle column). No scroll.
- No tooltip in the reference; `WGT-04` asks for one (point 12).

## Points to decide

| # | Point | Reference | Proposal |
|---|---|---|---|
| 1 | Toast look | Its own sizes: title 16, body 14, icon slot 45, bar 3 px | `NOT-04`: Shelly's Toast component and tokens: title 15 semibold, body 13, caption 11, icon slot 40 (`icon-size-hero`), progress 4 px, small close icon button, padding 12, radius 16, shadow; all multiplied by `scale`. The icon slot does not shrink when `show_actions` is off |
| 2 | Motion | Clip wipe 200 ms; collapse slide 200 ms; update flash 100 ms | Shelly's motion tokens: fade and 8 px slide from the anchored side over `--shelly-motion-popup`, the same out; collapse slides over `--shelly-motion-popup`; update flash over `--shelly-motion-hover`. Instant with GTK's animations off |
| 3 | Shadow room | No shadow | The surface keeps room for the shadow around the stack; where `offset_x` or `offset_y` is smaller than that room the shadow is cut at the screen edge |
| 4 | Remote images | Downloaded over HTTP into `/tmp` | Not fetched (`REF-20`, `NFR-05`: only Open-Meteo); the toast falls back to the glyph |
| 5 | Reading images | `image-path` read and decoded on the main thread at ingest | Read and decoded on a worker (`NFR-01`); `Notify` answers once the picture is in, and notifications are handled in arrival order. A local `app_icon` path is decoded the same way, so the UI never reads files |
| 6 | Sound | Plays `message-new-instant` when `[audio] enable_notification_sounds` and the filter's `play_sound` allow | Not ported: `[audio]` is not a Shelly section, and `play_sound` is dropped. Since 2026-11-30 Shelly plays its own notification sound, a WAV file chosen on the Sounds page, when a new notification's toast appears (`SND-05`, `SND-16`, D279) |
| 7 | Critical timeout | Expires like any other (−1 → 6 s) | As the reference; asked, since the specification suggests critical notifications stay until dismissed |
| 8 | DND across restarts | In memory, off at start | As the reference |
| 9 | Low urgency | Toast, no history | As the reference |
| 10 | Date filter | All / Today / Yesterday / Older | Kept, as a Segmented control under the header |
| 11 | DND switch and OSD | Panel button shows no OSD; widget right click does | DND OSD on every change (`OSD-04`); see `osd.md` |
| 12 | Widget tooltip | None | "No new notifications", "1 new notification", "N new notifications"; with DND "Do Not Disturb" and the count on a second line |
| 13 | Unread count | Seen flags only | Count = unseen history entries (for the tooltip) |
| 14 | Panel width | Control center, 600 wide | `--shelly-popup-width` like the other popups; the list scrolls past a taller limit of its own (`--shelly-notification-list-max-height`, 480) |
| 15 | DND in the header | Icon button | A caption "Do Not Disturb" and a Switch in the header (`DESIGN.md` names a switch; the caption keeps it from reading as "notifications on") |
| 16 | Clear all | No confirmation | As the reference |
| 17 | Keyboard in the panel | Delete removes the topmost item; no selection | As the reference, plus Tab through every button (`NFR-06`) |
| 18 | Toast keyboard | None but the reply field | As the reference |
| 19 | Collapse while hovered | A hovered toast is pinned and the others flow around it | The stack does not move while the pointer is on any of its toasts; it collapses when the pointer leaves. Simpler, and nothing moves under the pointer |
| 20 | Countdowns per output | One countdown per output | One per notification, shared by its copies on every output; hovering any copy pauses it |
| 21 | Display names | Desktop entry Name, last dotted part, prettified id | As the reference, through `services/app_identity` (D81) |
| 22 | Files | Encrypted `notification_history.enc` | Point "Persistence" above |
| 23 | Offsets | No range (`[notification]`), at least 0 (`[osd]`) | 0 to 200, the reference's Settings range; a larger hand-written value is clamped |
| 24 | `border_color` | 28 palette roles or `#RGB[A]`/`#RRGGBB[AA]` | A new type: one of Shelly's roles (`DS-11`: the surface ramp, `on_surface`, `on_surface_variant`, `outline_variant`, `primary`, `secondary`, `tertiary`, `error` and their `on_`, `hover`, `on_hover`) or `#RGB`/`#RRGGBB`; the reference's container roles have no Shelly colour and are reported and replaced by the default. Edited with the colour button, whose field also takes a role name |
| 25 | `monitors` editor | A list with the connected outputs suggested | A list of the connected outputs, each with a switch; selectors that match nothing connected stay listed as "not connected". All on, or none chosen, writes `[]` |
| 26 | Filters editor | Rows with a summary; add, edit, reorder, delete | A Card "Filtering": one row per filter in `filter_order` (drag handle, summary "match · toast, history", enable switch), opening to edit its fields; Add filter; Delete. `NOT-07`: last |
| 27 | `GetNotifications`, IPC | Extension method; `notification-*` IPC commands | Dropped (`SCOPE-01`, `IPC-01`) |
| 28 | Daemon taken by another | Internal toast, retry on `NameOwnerChanged` | GDBus queues the request instead; Shelly gets the name when the other daemon leaves. The toast "Another notification daemon is running" is shown once per loss |
| 29 | Internal notifications | Toast-only | As the reference. Their app name is "Shelly" for config problems, "Network" and "Bluetooth" for those messages |
| 30 | Config problems (`CFG-03`) | A toast per migration | One toast per new problem: title "Config problem", body `key: message (line N)`; a problem already reported is not reported again while it stays |

## Dropped, and why

| What | Why |
|---|---|
| `colorize_icons` | `NOT-06` (theme engine) |
| `play_sound`, notification sounds | Point 6 |
| Legacy keys (`blacklist`, `blacklist_allow_critical`, top-level `allowed_urgencies`, `matches`, `allow_critical`) | Conversions for older reference configurations |
| Encryption, key provider, recovery UI | `NOT-05`, D44 |
| KDE `NotificationWatcher` client | KDE is not a target compositor |
| `GetNotifications`; `notification-*` IPC; `noctalia-glyph:` icons | Point 27; Shelly's internal notifications name glyphs directly |
| Remote image download | Point 4 |
| Calendar reminders in history | `NOT-06` |
| Middle click on the widget | `DS-44` |
| Lock-screen automatic DND | Kept with the lock screen after all: `LOCK-07` lists `[lockscreen] dnd` (M7, D215). `LOCK-24` also hides toasts while locked |

## Edge cases to test (exit criterion: `notify-send` cases)

- `notify-send -u low|normal|critical`: progress colours; critical border; low not in history.
- `notify-send -t 0` stays; `-t 2000` closes after 2 s with `NotificationClosed` reason 1; no `-t` gives 6 s.
- `notify-send -A yes=Yes -A no=No`: buttons; pressing one prints the key (`notify-send --wait` / `-A`); the toast closes with reason 2. `-A default=Open`: clicking the card prints `default`.
- `notify-send -p` then `-r <id>`: the toast changes in place, same id.
- `notify-send -i /path/picture.png`, `-i firefox` (theme icon), `-h string:image-path:/tmp/shot.png`, `image-data` from a script: the picture shows; a missing file falls back to the glyph.
- Markup: `<b>bold</b> a<br>b &amp; c` shows "bold a", a line break, "b & c".
- Six toasts with `max_visible = 3`: three show, the rest appear as they close.
- Hover pauses the countdown; leaving resumes.
- DND on: no toast, history fills, dot hidden; DND off: dot back.
- `CloseNotification` from `gdbus call`: the toast leaves; reason 3; the entry turns seen.
- Another daemon (mako) running: Shelly says so once; quitting it hands the name to Shelly.
- History persists across a restart; files are 0600 and 0700.
- A filter with `show_toast = false, save_history = false` suppresses; `allowed_urgencies = ["critical"]` lets only critical through; an invalid regex never matches.

## Notes for the port

- Keep the model pure and tested in `core/` (`TEST-01`, "notification filter rules"): ingest rules, markup, filters, the manager with an injected clock, history JSON, and the toast placement (stack) maths.
- The D-Bus side uses GDBus directly (`g_bus_own_name`, `g_dbus_connection_register_object`), as the network and Bluetooth agents do. Reply to `Notify` asynchronously when an image must be read first.
- An activation token comes from GDK's launch context (`g_app_launch_context_get_startup_notify_id`), as the launcher gets one (D149).
- Toast and OSD sizes that follow `scale` reach CSS as custom properties set at run time (`set_runtime_css`), computed from the tokens; the static stylesheet holds only `var()` references (`DS-10`).
- Keep the MIT notice on ported code (`REF-21`); no Noctalia names in strings or paths (`REF-22`).

## Resolved in M5

| Point | Decision |
|---|---|
| 1 to 3 | D169 |
| 4, 5 | D166 |
| 6, 7 | D168; asked as Q38, Q39 |
| 8, 9 | D165; 8 asked as Q42 |
| 10, 14 to 17 | D172 |
| 11 | D175; asked as Q41 |
| 12, 13 | D173 |
| 18 | D171 |
| 19, 20 | D170 |
| 21, 22 | D165 to D167 |
| 23, 24 | D177 |
| 25, 26 | D178 |
| 27, 28 | D164 |
| 29, 30 | D179 |
