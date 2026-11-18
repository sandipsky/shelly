# Parity: Clipboard

Parity record for clipboard history (`REF-10`): the data-control client that watches and sets the selection, what history keeps and how it is stored, the clipboard panel, the bar widget, the reference's `[shell] clipboard_*` keys, and the IPC toggle (`CLW-01` to `CLW-04`, `ARCH-27`, `IPC-01`). Reference version: Noctalia **5.5.0**. What the bar does for every widget (hover, tooltip placement) is in `bar.md`; how a panel surface is placed and closed is D122 and D123.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `globals.cpp`, `globals.h` | `src/shell/wayland/clipboard_globals.cpp`, `.h` |
| `svc.cpp`, `svc.h` | `src/shell/wayland/clipboard_service.cpp`, `.h` |
| `poll.h` | `src/shell/wayland/clipboard_poll_source.h` |
| `panel.cpp`, `panel.h` | `src/shell/clipboard/clipboard_panel.cpp`, `.h` |
| `paste.cpp` | `src/shell/clipboard/clipboard_paste.cpp` |
| `widget.cpp`, `widget.h`, `def.cpp` | `src/shell/bar/widgets/clipboard_widget.cpp`, `.h`, `clipboard_widget_definition.cpp` |
| `gestures.cpp` | `src/shell/bar/widget_gesture_defaults.cpp` |
| `app_ui.cpp`, `app_svc.cpp` | `src/app/application_ui.cpp`, `application_services.cpp` |
| `types.h` | `src/config/config_types.h` |
| `schema.cpp` | `src/config/schema/config_schema_shell.cpp` |
| `pm.cpp` | `src/shell/panel/panel_manager.cpp` |
| `grid.cpp` | `lib/ui/controls/virtual_grid_view.cpp` |
| `shell.mdx`, `clipboard.mdx` | `docs/user/configuration/shell.mdx`, `docs/user/bar/widgets/clipboard.mdx` |
| `test` | `tests/clipboard_service_test.cpp` |
| `en.json` | `assets/translations/en.json` (cited by key) |

| File | Read | What it holds |
|---|---|---|
| `src/shell/wayland/clipboard_globals.h`, `.cpp`, `clipboard_poll_source.h` | in full | Which managers are bound, and when |
| `src/shell/wayland/clipboard_service.h`, `.cpp` | in full | Offers, reads, writes, history, persistence |
| `src/shell/clipboard/clipboard_panel.h`, `.cpp` | in full | The panel |
| `src/shell/clipboard/clipboard_paste.cpp` | in full | Auto-paste chord choice |
| `src/shell/wayland/virtual_keyboard_service.cpp` | `sendPasteShortcut`, `ensureKeyboard` (78 to 116) | How the chord is typed |
| `src/shell/bar/widgets/clipboard_widget.h`, `.cpp`, `clipboard_widget_definition.cpp`, `src/shell/bar/glyph_button_definition.h` | in full | The widget and its keys |
| `src/shell/bar/widget_gesture_defaults.cpp` | in full | Default actions |
| `src/shell/bar/widget_factory.cpp` | 185 to 194 | When the widget is built |
| `src/app/application_ui.cpp` | 550 to 669 | Panel registration, activation callback, auto-paste timer |
| `src/app/application_services.cpp` | 475 to 530, 825 to 870, 930 to 943 | Config sync, binding order, change callback |
| `src/shell/panel/panel_manager.cpp` | 285 to 370, 2165 to 2213, 3100 to 3165 | Placement keys, Escape, `panel-toggle` |
| `lib/ui/controls/virtual_grid_view.cpp` | 66 to 97, 728 to 791 | What a click on a row does |
| `lib/ui/controls/input.cpp` | 1174 to 1192 | Keys the search field hands to the panel first |
| `src/config/config_types.h`, `config_types.cpp`, `config_limits.h`, `schema/ranges.h`, `schema/config_schema_shell.cpp` | the clipboard, panel and keybind parts | Keys, defaults, ranges |
| `src/shell/settings/settings_registry_shell.cpp` (104 to 168), `settings_registry_panels.cpp` (108 to 124) | as given | How the reference's GUI groups the keys (`REF-12`) |
| `lib/util/file_utils.h` | 19 to 45, 385 to 407 | File modes, state directory |
| `lib/wayland/wayland_connection.cpp` | 1064 to 1075 | Which seat |
| `src/time/time_format.cpp` | 24 to 50, 547 to 551 | "5 min ago" |
| `lib/render/text/glyph_registry.cpp` | aliases | `unpin`, `warning`, `close` |
| `tests/clipboard_service_test.cpp` | in full | Behaviour the reference pins with tests |
| `tests/clipboard_storage_permissions_test.cpp` | names and modes only | Legacy plaintext file names |
| `example.toml` | 1 to 90 | `[shell]` and `[shell.panel]` clipboard keys |
| `docs/user/configuration/shell.mdx` | 50 to 105, 274 to 296, 336 to 352, 610 to 680 | User documentation, keybinds |
| `docs/user/bar/widgets/clipboard.mdx`, `docs/user/ipc/surfaces.mdx`, `ipc/media-and-ui.mdx` (53 to 59), `compositor-settings/kde.mdx` (35 to 41, 93 to 94), `hyprland.mdx` (137) | as given | Widget, IPC and compositor notes |
| `assets/translations/en.json` | every `clipboard` string | UI text |

**Not read:** the encrypted file store and the storage key provider (`src/security/*`, dropped by D44); `VirtualKeyboardService::ensureKeymap` and `pressChord` beyond their call sites; `tryParseCssColor` (which colour syntaxes give a swatch); `AsyncTextureCache` beyond the fact that it decodes on worker threads; the generic `Panel` and `PanelManager` beyond the lines listed; the scripting and plugin users of the clipboard service.

## Settings

### The reference's `[shell] clipboard_*` keys

A default is the member initialiser in `ShellConfig` (`types.h:1378-1393`).

| Key | Type | Default | Range | Meaning | Source | Shelly (proposed, point 1) |
|---|---|---|---|---|---|---|
| `clipboard_enabled` | bool | `true` | | `false`: no history is recorded or stored, the widget is not built, an open panel closes. The live transport stays bound. | `types.h:1378-1379`; `schema.cpp:463`; `app_svc.cpp:478-501`; `shell.mdx:278` | **Kept**, `widget.clipboard.enabled`, points 1 and 2 |
| `clipboard_keep_from_closed_apps` | bool | `true` | | When the owner of the selection exits, the shell offers its last copy again, so it stays pasteable | `types.h:1380-1382`; `schema.cpp:464`; `example.toml:32-37`; `shell.mdx:280` | **Kept**, `widget.clipboard.keep_from_closed_apps` |
| `clipboard_history_max_entries` | int | `100` | 10 to 10000, step 10 | Unpinned entries kept; pins are extra | `types.h:1383-1384`; `src/config/config_limits.h:7-10`; `src/config/schema/ranges.h:28-32`; `schema.cpp:465-467`; `svc.cpp:511-523` | **Kept**, `widget.clipboard.history_max_entries` |
| `clipboard_confirm_clear_history` | bool | `true` | | Ask before Clear and before deleting an unpinned entry; a pinned entry always asks | `types.h:1385-1386`; `schema.cpp:468`; `panel.cpp:1444-1449`, `1581-1587`; `shell.mdx:288` | **Kept**, `widget.clipboard.confirm_clear_history` |
| `clipboard_auto_paste` | enum | `"auto"` | `off`, `auto`, `ctrl_v`, `ctrl_shift_v`, `shift_insert` | After an entry is activated, type a paste chord into the focused window | `types.h:940-954`, `1392`; `schema.cpp:473`; `paste.cpp:15-29`; `shell.mdx:290` | Point 3 |
| `clipboard_image_action_command` | string | `""` | | Non-empty: image entries get an action button that runs this command on the image | `types.h:1393`; `schema.cpp:474`; `panel.cpp:82-98`, `1675-1707`; `shell.mdx:292` | **Kept**, `widget.clipboard.image_action_command`, point 4 |

`example.toml:30-41` and `shell.mdx:60-65` agree with these defaults. The config is re-applied on every reload (`app_svc.cpp:603`), so every key applies live in the reference too; lowering `clipboard_history_max_entries` trims at once (`svc.cpp:511-523`).

### Keys elsewhere that touch the clipboard

| Key | Default | Meaning | Source | Shelly |
|---|---|---|---|---|
| `[shell.panel] clipboard_placement` | `"floating"` | `attached` or `floating` | `types.h:1145`; `schema.cpp:122` | Dropped, point 10 |
| `[shell.panel] clipboard_position` | `"center"` | Screen position of a floating panel | `types.h:1156`; `schema.cpp:128`; `pm.cpp:303-305` | Dropped: centred is fixed (`CLW-02`) |
| `[shell.panel] open_near_click_clipboard` | `false` | Open next to the clicked widget; ignored while placement is floating with a position other than `auto` | `types.h:1164`; `schema.cpp:136`; `pm.cpp:356-358` | Dropped, point 10 |
| `[shell.panel] list_item_background` | `false` | Filled background behind launcher and clipboard rows | `types.h:1141`; `schema.cpp:101`; `panel.cpp:671-676` | Dropped: styling belongs to the design system (`DS-01`) |
| `[shell.panel] floating_layer` | `"overlay"` | Layer of floating panels | `types.h:1143`; `pm.cpp:318-325` | Dropped: Shelly's panels are on `overlay` (D123) |
| `[shell.launcher] auto_paste` | `"auto"` | The launcher's own auto-paste | `app_ui.cpp:650-662`; `shell.mdx:386` | Not a clipboard key; excluded by `LCH-08` |
| `[keybinds] validate`, `cancel`, `up`, `down`, `delete` | Return, KP_Enter, Space; Escape; Up; Down; Delete | Keys the panel reacts to | `src/config/config_types.cpp:162-198`; `shell.mdx:619-659` | Fixed at these defaults; no `[keybinds]` in Shelly |
| `[storage] key_source`, `key_file` | `secret-service` | Master key for encrypted history | `shell.mdx:444-457` | Dropped: D44 |

### The widget's own keys, `[widget.clipboard]`

| Key | Type | Default | Meaning | Source | Shelly |
|---|---|---|---|---|---|
| `glyph` | string | `"clipboard"` | Bar glyph | `widget.h:14-18`; `src/shell/bar/glyph_button_definition.h:14-36`; `clipboard.mdx:10-14` | Dropped: not in §6.3, as in `audio.md` and `system-monitor.md` |
| `custom_image`, `custom_image_colorize` | string, bool | `""`, `false` | Image instead of the glyph | same | Dropped: not in §6.3 |
| Keys every reference widget has (`scale`, `color`, `actions`, `capsule*`, …) | | | | `clock.md`, "Keys every reference widget has" | Dropped for the same reasons as there |

### Constants (not keys)

| Constant | Value | Source |
|---|---|---|
| Largest text entry kept in history | 4 MiB | `svc.cpp:40` |
| Largest image entry kept in history | 32 MiB | `svc.cpp:41` |
| Byte budget of unpinned history | 256 MiB | `svc.cpp:35` |
| Largest selection kept for re-offering (`keep_from_closed_apps`) and largest read | 200 MiB | `svc.cpp:47`, `1067-1068` |
| Largest manifest | 16 MiB | `svc.cpp:48` |
| Text preview | first 200 bytes | `svc.cpp:49`, `2162-2190` |
| Panel size | 720 × 560 logical px | `panel.h:39-40` |
| Debounce: search | 120 ms | `panel.cpp:46` |
| Debounce: loading the preview's payload after a selection change | 75 ms | `panel.cpp:45` |
| Text shown in the preview | 8000 bytes, 200 lines | `panel.cpp:1292-1293` |
| Auto-paste delay after the panel closes | 130 ms (`animFast` 100 + 30) | `app_ui.cpp:590`; `lib/ui/style.h:9` |

### Settings page (`REF-12`, `WGT-05`, `CLW-03`)

The reference's GUI has one group, Shell › Clipboard, in this order (`src/shell/settings/settings_registry_shell.cpp:104-168`). Every row but the first two is hidden while `clipboard_enabled` is off; `clipboard_keep_from_closed_apps` deliberately is not (`:110-112`). The placement keys are on Panels › Clipboard (`settings_registry_panels.cpp:108-124`) and are dropped.

Shelly: Bar › Widgets › Clipboard, one group "General" in the reference's order. Labels and descriptions from `en.json` (`settings.schema.shell.clipboard-*`), in Shelly's sentence case; on the clipboard's own sub-page a leading "Clipboard" is dropped ("Clipboard Auto-Paste" becomes "Auto-paste"):

| Key | Control | Label / description |
|---|---|---|
| `enabled` | Switch | Reference: "Clipboard" / "Enable clipboard history, the clipboard panel, and copy/paste integration". Shelly: "Record clipboard history" / "Record copied text and images, and offer them in the clipboard panel" (point 2) |
| `keep_from_closed_apps` | Switch | "Keep clipboard from closed apps" / "Keep the last copied item available to paste after the application you copied it from closes" |
| `history_max_entries` | Stepper 10 to 10000, step 10 | "History size" / "Maximum unpinned entries kept in clipboard history" |
| `confirm_clear_history` | Switch | "Confirm clear history" / "Ask before clearing clipboard history or deleting an unpinned entry from the panel; when off, those actions apply immediately (pinned entries still ask before delete)" |
| `auto_paste` | Dropdown: Off, Auto, Ctrl+V, Ctrl+Shift+V, Shift+Insert | "Auto-paste" / "Automatically paste clipboard selections" (point 3) |
| `image_action_command` | Text field, placeholder "gimp {path} or satty -f -" | "Image action command" / "Command to run from image clipboard entries; use {path} for the file path, {stdin} to mark the stdin position, or omit {path} to pipe automatically" |

## Protocols

### Binding

| Step | Behaviour | Source |
|---|---|---|
| Managers | `ext_data_control_manager_v1` is preferred. If it is announced after a `zwlr_data_control_manager_v1` was bound, the wlr manager is destroyed and ext is bound instead; a wlr manager announced after ext is ignored. | `globals.cpp:28-48`; `globals.h:11-12` |
| Versions | ext at version 1; wlr at `min(advertised, 2)` | `svc.cpp:196-199`, `260-263` |
| Seat | The connection's `wl_seat`: every `wl_seat` global is bound and the last one wins, so in practice the only seat | `lib/wayland/wayland_connection.cpp:1069-1072`; `globals.cpp:88` |
| When | A data device is made once service, manager and seat all exist; re-checked on each of the three (`wl_seat`, a manager, the service being set) | `globals.cpp:20-26`, `77-96`; `svc.cpp:535-564` |
| Always bound | The transport is bound whatever `clipboard_enabled` says; only history follows that key | `app_svc.cpp:482-488` |
| `finished` | The device and everything on it is dropped (`cleanup`). It is made again the next time `bind` runs, which happens on the next config reload (`syncClipboardService` sets the service again). | `svc.cpp:1240`, `566-591`; `app_svc.cpp:486`, `603` |
| Primary selection | Not watched: every `primary_selection` offer is destroyed at once | `svc.cpp:370-372`, `414-417`, `1238` |
| Availability | `isAvailable()` is "a device exists". Nothing in the bar or the panel asks it; only the screenshot code does. | `svc.cpp:593`; grep of `src/` |

The first `selection` event arrives as soon as the device is bound (`protocols/wlr-data-control-unstable-v1.xml:128-129` in Shelly's tree), so the current clipboard is captured at start-up.

### Offers and the MIME type that is read

Each `data_offer` is tracked with the MIME types its `offer` events announce (`svc.cpp:1120-1142`). On `selection`, the read in progress is cancelled, the previous selection offer destroyed, and the new one read (`svc.cpp:1144-1172`). Exactly **one** type is read, the first match in this order (`svc.cpp:2037-2052`, `52-61`):

1. Text: `text/plain;charset=utf-8`, `text/plain`, `UTF8_STRING`.
2. Only when no text type is offered, images: `image/png`, `image/jpeg`, `image/jxl`, `image/avif`, `image/heic`, `image/heif`.

An offer with none of these (only `text/html`, `text/uri-list`, `image/webp`, `image/gif`, `image/bmp`, …) is not read: nothing reaches history, and nothing is kept for re-offering (`svc.cpp:1166-1171`). The extension table also knows WebP, GIF, BMP, TIFF and SVG (`svc.cpp:137-172`), but only for exporting; the chooser never picks them. Text and image limits are told apart by the type read: the three text types are "text", anything else counts as an image (`svc.cpp:859-861`, `2054-2056`).

### Reading

| Step | Behaviour | Source |
|---|---|---|
| Pipe | `pipe2(O_CLOEXEC | O_NONBLOCK)`; the write end goes to `receive` and is closed locally at once | `svc.cpp:1345-1351` |
| Polling | The read end is polled for `POLLIN`, `POLLHUP`, `POLLERR` on the main loop | `svc.cpp:722-733`; `poll.h:15-20` |
| Chunks | 16 KiB reads until `EAGAIN`; `EINTR` retried | `svc.cpp:1058-1092` |
| End | EOF or `POLLHUP` after draining: finished. `POLLERR` or another error: discarded. | `svc.cpp:1053-1056`, `1078-1096` |
| Ceiling | 200 MiB while `keep_from_closed_apps` is on, else the per-kind history limit (4 or 32 MiB). Crossing it discards the whole read with a warning. | `svc.cpp:1063-1073` |
| Concurrency | One read at a time. A new selection cancels the read in progress. | `svc.cpp:1145`, `1307-1317` |
| Timeout | **None.** A source that never closes its end keeps the read open until the next selection. | no timer in `svc.cpp` |

### What a finished read becomes

In this order (`svc.cpp:1362-1450`, `1452-1551`):

1. Empty or discarded: nothing (`:1363`, `1377-1385`).
2. Text becomes the "live text" that the reference's own text fields paste (`:1387-1390`). Shelly's fields paste through GDK; this step has no counterpart.
3. Sensitive (below): stop here (`:1392-1397`).
4. With `keep_from_closed_apps` on and at most 200 MiB, the bytes become the backup for re-offering (`:1405-1420`).
5. Larger than the per-kind limit (text 4 MiB, image 32 MiB): not in history (`:1421-1425`, `1529-1532`).
6. Text made only of spaces, tabs, line breaks, form feeds, vertical tabs and NUL bytes: not in history (`:1461-1463`, `2058-2071`).
7. History off: it replaces the single in-memory entry, unless it equals it; never written (`:1476-1493`).
8. A duplicate (below): not added (`:1503-1527`).
9. Inserted at the top of the unpinned entries, trimmed, written, and its bytes dropped from memory once written (`:1534-1546`).

The entry keeps every type the source offered (`mime_types`), the type read (`data_mime_type`), the byte count, the capture time and, for text, the preview (`:1431-1444`).

### Duplicates

A new entry is a duplicate when it has the same size and the same bytes as **any pinned entry** or **the newest unpinned entry**, and either the same `data_mime_type` or both are text types (`svc.cpp:1499-1527`). Older unpinned entries are not compared: copying A, B, A gives three entries. Comparing loads an evicted payload from disk and evicts it again (`:1504-1513`). A copy equal to a pin adds nothing but is still the live selection (`test:439-448`).

### Becoming the selection again

`copyData` creates a data-control source, offers the types, keeps the bytes in a shared buffer, and calls `set_selection` (`svc.cpp:1008-1040`). The types offered (`svc.cpp:863-886`):

| Stored type | Offered |
|---|---|
| A text type | That type, then `text/plain;charset=utf-8` and `text/plain` when missing (`UTF8_STRING` gives all three) |
| An image type | That type only |

The other types the original source offered (`text/html`, `x-moz-url`, …) are kept in the manifest but not offered again: rich text comes back as plain text (`svc.cpp:863-865`; `test:450-457`).

Serving: `send` for an offered type queues a non-blocking write of the whole buffer, drained on `POLLOUT`; an unknown type closes the fd at once (`svc.cpp:1242-1253`, `2073-2160`). Several writes may run at once. A source lives until `cancelled`; a write in flight then still finishes from the shared buffer (`svc.cpp:1255-1270`). There is no write timeout either.

### The shell's own copy comes back

A data-control device also reports selections its own client sets. The shell therefore reads back every copy it makes, from its own source, through the compositor, and the read goes through the steps above. The duplicate rule absorbs it: an activated unpinned entry is moved to the top of the unpinned entries **before** it is copied, so the echo equals the newest unpinned entry; a pinned one equals a pin (`panel.cpp:1721-1725`; comment at `svc.cpp:1499-1502`). Text the shell copies for other reasons (the launcher's calculator, `LCH-05`) is not activated from history, so it arrives as a new entry.

### Sensitive entries

| | Behaviour | Source |
|---|---|---|
| Hint | An offer that advertises the MIME type `x-kde-passwordManagerHint`. Only presence counts; its value is never read. No other hint is recognised. | `svc.cpp:63-76`, `1339` |
| Read | Only when the chosen type is text, and only for the reference's own text fields; an image with the hint is not read at all | `svc.cpp:1336-1343` |
| Kept | Never in history, never on disk, never backed up, so never offered again after the password manager exits | `svc.cpp:1392-1397`, `1162`; `test:413-437` |
| Memory | Buffers that held it are zeroed (`sodium_memzero`) | `svc.cpp:833-836`, `1309-1311`, `1378-1380`, `1394` |
| Caveat | A password manager that does not set the hint is stored like any copy, and, if it "clears" the clipboard by exiting, its secret is offered again by `keep_from_closed_apps` | `example.toml:32-36`; `shell.mdx:282` |

### Keeping the selection after its owner exits (`keep_from_closed_apps`)

- A `NULL` selection (the owner exited, or a client cleared the selection) marks an adoption as pending and clears the live text (`svc.cpp:1149-1158`).
- The adoption runs on the next main-loop tick, so a replacement offer in the same batch of events wins (`svc.cpp:1203-1214`; `test:303-316`). The poll source asks for a zero timeout while it is pending, since no fd would wake it (`poll.h:10-13`; `test:318-337`).
- Only the current selection's backup is used; a new selection drops the old one (`svc.cpp:1161-1162`; `test:254-269`).
- A PNG without its `IEND` trailer, a JPEG without `FF D9`, or a GIF without `3B` is not offered again: the owner died mid-transfer. Every other type, text included, is offered even when cut short (`svc.cpp:1174-1201`, `1228-1231`; `test:233-241`).
- It is offered with the same types as an activated entry (`svc.cpp:1415-1416`, `1233`; `test:209-231`).
- Independent of history: it works with `clipboard_enabled` off, and covers items too large for history, up to 200 MiB (`app_svc.cpp:489-491`; `test:271-301`).
- Off: the backup is dropped at once and nothing is adopted (`svc.cpp:500-509`; `test:243-252`).
- Consequence: clearing the clipboard with `wl-copy --clear` puts the last item straight back.

### Without a data-control protocol

No device is made (`globals.cpp:87-96`). The widget is still built (it checks only `clipboard_enabled`, `src/shell/bar/widget_factory.cpp:187-194`) and the panel still opens, with whatever history was loaded from disk. Activating an unpinned entry moves it to the top; the copy fails, but the panel closes and, with auto-paste on, the paste chord is still typed (`panel.cpp:1724-1733`; `svc.cpp:1011-1013`). The user documentation says the widget is unavailable on such a compositor (`docs/user/compositor-settings/kde.mdx:37`); the source wins (`REF-03`). See point 8.

### With `clipboard_enabled` off

- Only the latest capture is kept, in memory; pins and older entries leave memory; nothing is written (`svc.cpp:472-498`, `1476-1493`, `1795`).
- **Files on disk are not deleted**; turning history back on loads them again (`svc.cpp:478-481`).
- The widget is not built (`widget_factory.cpp:188-190`); an open panel closes (`app_svc.cpp:496-499`).
- `panel-toggle clipboard` still opens the panel: nothing checks the key there (grep of `clipboardEnabled`). The documentation says the panel is unavailable (`shell.mdx:278`).

## History

### Order and pins

- The list is one sequence: the **pinned block first**, most recently pinned first, then unpinned entries newest first (`svc.cpp:924-950`, `1495-1497`).
- Pinning moves the entry to the very front. Unpinning puts it at the top of the unpinned entries, not back where it was (`svc.cpp:936-944`).
- Activating an unpinned entry moves it to the top of the unpinned entries and sets its capture time to now; a pinned entry stays where it is (`svc.cpp:896-922`).
- There is no limit on pins. They are outside both the entry limit and the byte budget (`svc.cpp:1873-1924`; `types.h:1383`).
- "Keep pinned" and the IPC clear remove only unpinned entries; "Clear everything" removes pins too (`svc.cpp:969-999`; `test:379-411`).
- Pins and their order survive a restart (`pinned` in the manifest; `svc.cpp:1745`).

### Trimming

After every insertion, and when the limit changes, while the last entry is unpinned (`svc.cpp:1873-1924`):

1. More unpinned entries than `clipboard_history_max_entries`: drop the oldest unpinned entry.
2. Else unpinned bytes above 256 MiB: drop the **oldest unpinned image**, or the oldest unpinned entry when no image is left. A screenshot is given up before the text copied before it (`test:339-377`).

The entry just inserted can itself be trimmed when it alone exceeds the budget (`svc.cpp:1539-1542`).

### Text preview

The first 200 bytes, cut back to the last whole UTF-8 sequence, with line feeds, carriage returns and tabs turned into spaces (`svc.cpp:2162-2190`). It is stored in the manifest, so the list and the search work without reading payloads. It is not checked for valid UTF-8.

## Persistence

### Files

| | Reference | Source |
|---|---|---|
| Directory | `$XDG_STATE_HOME/noctalia/clipboard/` (`$HOME/.local/state/…` without the variable); `/tmp/noctalia-clipboard` when neither variable is set | `svc.cpp:2002-2008`; `lib/util/file_utils.h:385-405` |
| Encrypted (5.5) | `index.enc` (the manifest), `entries/<id>.enc` (one payload each) | `svc.cpp:2010-2018` |
| Plaintext (before 5.5, migrated away) | `index.json`, `entries/<id>.bin`: the raw bytes as received | `svc.cpp:2012`, `2020-2022`, `1959-1991`; `tests/clipboard_storage_permissions_test.cpp:206-207` |
| Exports for the image action | `exports/<id><extension>` | `svc.cpp:787-799` |
| Modes | Directories are created 0700 and exports written 0600; at every load each directory under the root is set to 0700 and each file to 0600 again. The mode of the encrypted writes was not read. | `lib/util/file_utils.h:21-45`; `svc.cpp:81-131`, `788-792`, `1560`, `1802-1803` |
| Storage id | `<milliseconds since the epoch>-<counter>`; valid ids are 1 to 128 of `[A-Za-z0-9_-]` | `svc.cpp:2024-2035` |

### Manifest

JSON, indented by two spaces, `{"entries": [ … ]}` in list order (`svc.cpp:1831-1845`). Each entry:

| Field | Type | Meaning |
|---|---|---|
| `id` | string | Storage id, also the payload's file name |
| `mime_types` | array of strings | Every type the source offered, plus the type read |
| `data_mime_type` | string | The type read |
| `text_preview` | string | As above; empty for images |
| `byte_size` | integer | Payload size |
| `captured_at_ms` | integer | Capture (or last activation) time, ms since the Unix epoch |
| `pinned` | bool | |

Loading rejects the **whole** manifest when one entry has an invalid or repeated id, an empty `data_mime_type`, a zero size, or a size over its kind's limit (`svc.cpp:1704-1750`). Pins are moved before unpinned entries, keeping their order (`:1745`). A payload is accepted only when its size equals `byte_size` (`:1943`, `1974`).

### When it is written

On every change: an insertion, activation (promotion), pin, unpin, delete and clear (`svc.cpp:919`, `947`, `964`, `986`, `997`, `1543`). Each write stores the payload of every entry whose bytes are in memory, then the whole manifest, then deletes payload files the manifest no longer names (`svc.cpp:1794-1871`). After a new entry is written its bytes leave memory (`:1543-1546`); later reads come from disk. All of this runs synchronously on the main loop.

### Loading at start-up

History is loaded once the storage key is ready (the Secret Service answers), which can be after the first selection was captured (`svc.cpp:603-639`, `686-709`). Entries load without their payloads (`:1727`). They are merged by id: a pinned entry joins the pinned block, an unpinned one goes after the entries captured in this session; then the history is trimmed (`svc.cpp:1752-1770`, `1604-1609`). The merge compares ids only, so the selection captured at start-up can appear twice when it equals the newest stored entry.

When the manifest cannot be read, the key stays active, so the next copy writes a new manifest and the sweep deletes every payload the old one named (`svc.cpp:686-693`, `1856-1865`).

### Encryption and migration

Payloads and manifest are encrypted with a key derived from a master key kept in the Secret Service or a key file; plaintext history from earlier versions is migrated and then deleted; Settings offers Retry and "Recover Private Storage" (`svc.cpp:603-709`, `1580-1702`; `shell.mdx:284`, `444-457`; `src/app/application_ui.cpp:557-575`). All of it is dropped: D44 and `CLW-04` store history unencrypted.

## Panel

### Placement and size

- Floating, centred on the output (`types.h:1145`, `1156`; `pm.cpp:290-316`); on the `overlay` layer (`types.h:1143`).
- Opened from the widget: on that bar's output. Opened over IPC: the output is resolved by the panel manager, from keyboard focus or by asking the compositor (`pm.cpp:3134`).
- 720 × 560 logical pixels times the UI scale (`panel.h:39-40`). Keyboard: exclusive (`panel.h:41`).
- The content is built on open and torn down on close; closing drops every payload from memory and trims the thumbnail cache (`panel.cpp:940-989`).

### Layout

Two columns side by side, widths in the ratio **2 : 3** (`panel.cpp:587-593`, `715-721`). Above them, across the whole panel, one of two inline confirmation boxes when armed (`panel.cpp:616-654`, `767-800`, `818`).

**Left column** (`panel.cpp:595-711`):
1. Header: the title "Clipboard" (title size, bold, `primary`) and, while the history is not empty, a compact destructive icon button `trash` that clears (`:595-613`, `1064-1068`).
2. Search field: placeholder "Filter clipboard…", a clear button, focused when the panel opens (`:656-669`, `991-993`).
3. The list, one column, rows `spaceXs` apart, scroll bar, only visible rows built (`:686-701`).
4. In place of the list when nothing is listed: a caption (below).

**Right column** (`panel.cpp:723-815`):
1. Header: a title ("Text Clipboard Entry", "Image Clipboard Entry", or "Clipboard Entry" with nothing selected) and compact icon buttons, shown only with a selection: `copy`; `photo-edit` (only for an image entry while `clipboard_image_action_command` is set); `pin` or `unpin` (`pinned-off`; primary variant while pinned); `trash` (destructive; `warning`, an alias of `exclamation-circle`, while its confirmation is armed); `close` (`x`) when the reference's close buttons are on, the default (`:723-757`, `1104-1150`; `lib/ui/style.cpp:14`; `lib/render/text/glyph_registry.cpp:27`, `32`, `45`).
2. Meta line, caption, `on_surface_variant` (`:759-765`).
3. A scrolling card with the preview (`:802-815`).

### List rows

| Part | Behaviour | Source |
|---|---|---|
| Height | From the font: the larger of the 40 px thumbnail and title plus meta line heights, plus 4 px above and below | `panel.cpp:51-56` |
| Leading slot, 40 × 40 | An image entry: its thumbnail, cover-fitted, small radius, decoded at 40 px; `photo` (24 px) until it is ready. A text entry whose preview parses as a CSS colour: a swatch of that colour, 82 % of the slot. Other text: `file-text` (24 px). | `panel.cpp:270-296`, `361-403`, `426-429` |
| Title | Body size, semibold, one line, ellipsised. Text: the preview with runs of white space collapsed to one space. Image: "Image". | `panel.cpp:306-313`, `357-358`, `100-122`, `168-176` |
| Meta | Caption: "5 min ago  •  1.2 KB" | `panel.cpp:359`, `124-140` |
| Pin | A 16 px `pin` glyph at the end of pinned rows | `panel.cpp:324-333`, `462-466` |
| Colours | Selected: `primary` fill, `on_primary` text. Hovered: `hover` fill, `on_hover` text. At rest: glyph `primary` for text and `secondary` for images, title `on_surface`, meta `on_surface_variant`. | `panel.cpp:441-467` |

Time: "just now" under a minute, "N min ago", "N hr ago", "N day ago" / "N days ago", and from seven days on the date as `%b %e` (`src/time/time_format.cpp:24-50`, `547-551`; `en.json` `time.relative.*`). Sizes: bytes as "512 B", else one decimal in KB, MB or GB of 1024 (`panel.cpp:124-140`). The times do not tick while the panel is open; a row changes only when rebuilt.

### Preview

| Entry | Shown | Source |
|---|---|---|
| Any | Meta: "5 min ago  •  1.2 KB", for images also "  •  PNG" (the subtype in capitals, cut at `+`) and, once decoded, "  •  1920x1080" | `panel.cpp:143-166`, `1257-1259` |
| While the payload loads | "Loading preview…". The payload of a newly selected entry is loaded 75 ms after the selection stops moving. | `panel.cpp:1018-1051`, `1191-1202` |
| Text | A colour swatch 80 px high first when the preview parses as a CSS colour; then the text, tabs expanded to four spaces, wrapped, at most 8000 bytes and 200 lines; "… truncated" when cut; "(empty text payload)" when empty | `panel.cpp:1273-1342` |
| Image | Contain-fitted, `min(280, max(180, available height − 12))` px high, decoded at the larger of width and that height; a 64 px `photo` glyph until decoded, and for good when the format cannot be decoded (HEIC and AVIF without libheif), the entry staying usable | `panel.cpp:1210-1272`; `shell.mdx:294` |

The 8000-byte cut can split a UTF-8 sequence (`panel.cpp:1295-1299`).

### Search

- Case-insensitive **ASCII** substring match (`std::tolower` per byte) against each entry's list title before white space is collapsed: the 200-byte preview for text, "Image" for images (`panel.cpp:1356-1384`, `168-176`). Text beyond the first 200 bytes is not searched; "image" matches every image.
- Applied 120 ms after the last keystroke; the first match is then selected and its preview loads after a further 75 ms (`panel.cpp:1386-1412`).
- Reset to empty each time the panel opens (`panel.cpp:913-938`).

### Activation: Enter, a click on the selected row, the Copy button

(`panel.cpp:1709-1735`; `app_ui.cpp:576-596`)

1. The payload is loaded (from disk if it was evicted).
2. Unpinned: moved to the top of the unpinned entries with the time set to now. Pinned: left where it is.
3. The shell becomes the selection owner with the entry's bytes.
4. Auto-paste `off`: the panel closes, animated.
5. Otherwise: the panel closes **without** animation, so keyboard focus returns to the window at once; 130 ms later a virtual keyboard types the chord. `auto` types Ctrl+Shift+V for text and Ctrl+V for images; the other values type their chord for both (`paste.cpp:15-29`; `src/shell/wayland/virtual_keyboard_service.cpp:78-100`). The mode is read again when the timer fires.
6. Without `zwp_virtual_keyboard_manager_v1` the chord is not typed and a warning is logged; the entry is still copied (`paste.cpp:33-44`; `globals.cpp:50-56`). Hyprland lists the keyboard as `hl-virtual-keyboard-noctalia` (`docs/user/compositor-settings/hyprland.mdx:137`).

### Delete

- The preview's `trash`, or the Delete key (`panel.cpp:730-732`, `1775-1784`).
- With `clipboard_confirm_clear_history` off and an unpinned entry: deleted at once (`panel.cpp:1444-1449`).
- Otherwise the first press arms a confirmation for that entry (by id): the button turns to `warning` and a box appears at the top: "Delete clipboard item?" / "This removes the selected item from clipboard history." with **Cancel** (ghost) and **Delete item** (destructive, `trash`). A second press of Delete or of the preview's button disarms it; Delete when armed deletes (`panel.cpp:767-800`, `1431-1461`, `1499-1515`).
- After a delete the selection stays at the same list position, clamped (`panel.cpp:1463-1497`).

### Clear

- The header's `trash`, shown only while history is not empty (`panel.cpp:1064-1068`).
- Confirmation off: unpinned entries are removed; when every entry is pinned nothing happens (`panel.cpp:1582-1587`, `1600-1608`).
- Confirmation on: the first click arms (`trash` turns to `warning`), a second click disarms. The box reads "Clear clipboard history?" and, by case (`panel.cpp:1053-1087`; `en.json` `clipboard.confirm.*`):

| History holds | Description | Buttons |
|---|---|---|
| No pins | "This removes every entry from clipboard history." | Cancel, Clear everything |
| Pins and unpinned entries | "Choose whether pinned items should be kept." | Cancel, Keep pinned, Clear everything |
| Only pins | "Every entry is pinned. Use Clear everything to remove them all." | Cancel, Clear everything |

- "Clear everything" is destructive with a `trash` glyph; "Keep pinned" is a default button (`panel.cpp:633-653`).
- When a clear leaves the history empty, the panel closes (`panel.cpp:1627-1631`, `1650-1654`).
- Arming one confirmation disarms the other (`panel.cpp:1455`, `1592`).

### Keyboard

| Key | Effect | Source |
|---|---|---|
| Typing | Goes to the search field, focused on open | `panel.cpp:991-993` |
| Up / Down | Selection one row up or down; no wrap | `panel.cpp:1742-1746`, `1760-1768` |
| Page Up / Page Down | Selection by a page of rows | `panel.cpp:1748-1758` |
| Return, KP_Enter | Activate | `panel.cpp:666`, `1770-1773` |
| Space | Activate while the list has focus; in the search field it types a space | `src/config/config_types.cpp:164-169`; `lib/ui/controls/input.cpp:1184-1186` |
| Delete | Arm, or carry out, the delete of the selected entry | `panel.cpp:1775-1784` |
| Escape | Closes the panel at once, even with text in the search field or a confirmation showing | `pm.cpp:2182-2206` |

The search field hands every key to the panel before editing (`lib/ui/controls/input.cpp:1186-1191`), so Up, Down, Page Up, Page Down, Enter and **Delete act on the list while the field has focus**: Delete never deletes forward in the search text. Only when nothing is listed does the panel decline the keys and the field edit normally (`panel.cpp:1738-1740`). Home, End, Tab and shortcuts for pin, clear, copy or the image action do not exist in the panel.

### Pointer

- A press on an unselected row selects it; a press on the selected row activates it. A double click is therefore select-then-copy (`panel.cpp:678-684`; `grid.cpp:728-765`). The documentation says a double click deletes (`shell.mdx:288`); the source wins.
- Right click on a row: nothing (`grid.cpp:83-85`; the adapter has no secondary action, `panel.cpp:492-548`).
- Hover tints a row that is not selected (`panel.cpp:529`).
- A press outside the panel closes it (the click shield, D122).

### Empty states

| Case | List column | Preview column |
|---|---|---|
| No history | "Clipboard history is empty" | Title "Clipboard Entry"; "No entries in the clipboard history." |
| No match | "No matching entries" | "No entries match the current filter." |

Caption size, `on_surface_variant`; the clear button and the preview's buttons are hidden (`panel.cpp:1089-1101`, `1166-1183`).

### While the panel is open

Every change of the history (a new copy, a trim, an IPC clear) refreshes the open panel and **disarms both confirmations** (`app_svc.cpp:937-942`; `panel.cpp:877-911`). The selection keeps its list **position**, clamped: when a new copy arrives, the highlight passes to the entry that moved into that place (`panel.cpp:890-894`). On open the first row is selected, which is the newest pin when pins exist (`panel.cpp:913-938`).

### Image action

Image entries only, while `clipboard_image_action_command` is not blank (`panel.cpp:1118-1120`). The payload is written to `exports/<id>.<ext>` (mode 0600, extension from the type, `.img` when unknown); `{path}` becomes the shell-quoted path and `{stdin}` becomes `-`; without `{path}`, or with `{stdin}`, the command becomes `cat -- <path> | <command>`. It runs with `/bin/sh -lc` and the panel closes (`panel.cpp:82-98`, `1675-1707`; `svc.cpp:765-807`; `src/system/process.cpp:877-882`). **Exports are never deleted**: nothing in the service removes the `exports` directory.

## Bar widget

| | Reference | Shelly |
|---|---|---|
| Built | When `clipboard_enabled` is on, whether or not a data-control protocol exists (`widget_factory.cpp:187-194`) | Point 8 (`WGT-03`) |
| Content | One glyph, `clipboard` (Tabler outline), 16 px × the bar's scale, `on_surface` (`widget.h:15`; `widget.cpp:15-31`; `lib/ui/style.h:34`) | The `clipboard` glyph at bar glyph size (`DS-32`) |
| State | None: the widget never changes | Same |
| Tooltip | None: the input area gets no tooltip (`widget.cpp:15-31`) | "Clipboard history" (§6.3) |
| Left click | `panel-toggle clipboard` (`gestures.cpp:40`, `104`) | Toggle the clipboard panel (`DS-44`) |
| Right click | Nothing; the right-click default of empty bar space opens the control center, but not on a widget (`gestures.cpp:20-23`) | Nothing: "As reference" (`DS-44`), point 9 |
| Middle click | `settings-open-widget`, every widget's default (`gestures.cpp:14-18`) | Dropped: not in `DS-44` |
| Scroll | Nothing | Nothing |

## IPC

The reference toggles the panel with `noctalia msg panel-toggle clipboard` (`docs/user/ipc/surfaces.mdx:33`; `pm.cpp:3123-3142`); `panel-open` and `panel-close` also accept it. It has three more clipboard commands: `clipboard-clear` (clears unpinned entries, no confirmation), `clipboard-copy <text>`, `clipboard-text` (`src/app/application_ipc.cpp:339-358`; `docs/user/ipc/media-and-ui.mdx:53-59`).

Shelly has `shelly msg clipboard toggle` only (`IPC-01`); the panel opens centred on the focused output (`IPC-02`).

## Points to decide

Where the reference and the requirements pull apart, or where the reference is wrong. None is decided; each has a proposal (`SCOPE-03`).

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | Appendix A: `[widget.clipboard]` holds "visible + reference keys ([shell] clipboard_*)". §2.2: keep names. | `[shell] clipboard_*` | `[widget.clipboard]` with the `clipboard_` prefix dropped, since the table now says it, as `[bluetooth] connect_when_enabled` became `widget.bluetooth.connect_when_enabled` (D136): `enabled`, `keep_from_closed_apps`, `history_max_entries`, `confirm_clear_history`, `auto_paste`, `image_action_command`. Types, defaults and ranges unchanged. Alternative: the full names (`widget.clipboard.clipboard_enabled`). |
| 2 | `CLW-03` keeps `clipboard_enabled`; `WGT-01` gives every widget a `visible` flag | `false` stops recording and storing, removes the widget, closes the panel; IPC still opens it; files stay on disk | Keep it as a privacy switch (`NFR-05`), distinct from `visible` (which only hides the glyph). Off: nothing recorded or written; the widget renders nothing and its editor row says "Clipboard history is off" (`WGT-03`); `shelly msg clipboard toggle` does nothing, as the reference's documentation says (`shell.mdx:278`); stored files are kept, as in the reference. The rows that need history are disabled with that reason; `keep_from_closed_apps` stays editable. |
| 3 | `CLW-03` keeps every `clipboard_*` option; `CLW-01` does not list auto-paste; `LCH-08` excludes auto-paste from the launcher | `clipboard_auto_paste = "auto"`: activation types Ctrl+Shift+V or Ctrl+V into the focused window through `zwp_virtual_keyboard_v1` | Keep, default `auto`: `CLW-03` and `REF-11` cover it, and `LCH-08` names only the launcher's own `[shell.launcher] auto_paste`. Needs `virtual-keyboard-unstable-v1.xml` from the reference's `protocols/` (`THIRD_PARTY_NOTICES.md`), no library. Without the protocol: copy only, logged once, the row disabled with a reason. **To confirm** with the owner, since it types into other windows by default; the alternatives are default `off`, or dropping the key. |
| 4 | `CLW-03`, `REF-11`; `NFR-05` | `clipboard_image_action_command` exports the image to `exports/<id>.<ext>`, mode 0600, and never deletes it | Keep, default `""`. Export to `$XDG_STATE_HOME/shelly/clipboard/exports/` (0700, files 0600) on a worker; delete an export when its entry leaves history and at start-up. Run with `/bin/sh -lc` as the reference. |
| 5 | `CLW-04`, D44, `CFG-01`, `NFR-05` | Encrypted `index.enc` + `entries/<id>.enc`; earlier versions used plaintext `index.json` + `entries/<id>.bin`; `/tmp/noctalia-clipboard` when no state directory | The reference's plaintext layout under `$XDG_STATE_HOME/shelly/clipboard/`: `index.json` with the same fields, `entries/<id>.bin` raw bytes; directories 0700, files 0600, atomic writes (temporary file, then rename). No `/tmp` fallback: without `XDG_STATE_HOME` and `HOME`, history lives in memory only. Never read or migrate Noctalia's files. |
| 6 | `NFR-01`: the main loop never blocks on I/O; image decoding off the main thread | Manifest and payload writes on every change, payload reads for duplicates, thumbnails, preview and activation, all on the main loop | All file I/O on a `SerialWorker`. A new entry keeps its bytes in memory until its write is done. Duplicates are found by size and a SHA-256 (GLib `GChecksum`) stored in the manifest as an extra field `sha256`, so no payload is read to compare. Activating an evicted entry loads it on the worker, then copies. Images decode on a worker. Observable behaviour unchanged. |
| 7 | `CLW-01` "search" | ASCII-only case folding over the 200-byte preview | Same scope (the preview), but fold case with `g_utf8_casefold`, so "É" finds "é". Small deviation; cheap to revert. |
| 8 | `WGT-03`: a widget whose service is unavailable renders nothing | Widget built and panel openable without a data-control protocol; activation can still type a paste chord | No data-control global: the widget renders nothing, its editor row says "Your compositor does not offer clipboard access (data-control)", `shelly msg clipboard toggle` does nothing (logged once). Stored history stays on disk. |
| 9 | `DS-44`: right click "As reference" | No right-click action on the clipboard widget | Right click does nothing. No conflict; recorded so it is not mistaken for a gap. |
| 10 | `CLW-02` centred; §11 row 15; `CLW-03` keeps only `[shell] clipboard_*` | `[shell.panel] clipboard_placement`, `clipboard_position`, `open_near_click_clipboard` | Drop the three keys: the panel always opens centred, on the clicked bar's output (`MON-03`) or the focused output over IPC (`IPC-02`). Unlike Wallpaper (`WPW-01`) and Session (`SES-04`), §6.3 gives Clipboard no "Open near widget". |
| 11 | `CLW-01` "image entries" | An entry counts as an image when **any** type the source offered starts with `image/`, even when text was read (`svc.cpp:531-533`): a text copy from an app that also offers a bitmap shows the `photo` glyph, a preview that cannot decode, Ctrl+V for auto-paste, and is evicted first as if it were an image | Classify by `data_mime_type`, the bytes actually stored. A deviation that fixes a defect; to confirm. |
| 12 | `NFR-06` keyboard-operable; `SCOPE-01` | No keys for pin, clear or the image action | No new shortcuts. Tab moves through the search field, the list and the header buttons (GTK's focus chain), which makes every action reachable. Enter, Delete, Up, Down, Page Up, Page Down and Escape as in the reference. |
| 13 | — (defect) | While the panel is open the selection keeps its list position, so a new copy moves the highlight to another entry | Keep the selected entry by id across history changes; fall back to the same position when it is gone. |
| 14 | — (defect) | The start-up capture and the loaded history merge by id only, so the current clipboard can appear twice | Hold captures that arrive before the load finishes and apply them afterwards with the normal duplicate rule. |

## Dropped, and why

| Reference feature | Why |
|---|---|
| Encrypted storage: libsodium, libsecret, the storage key provider, Retry, "Recover Private Storage", the persistence states and their Settings row | D44, `CLW-04` |
| Migration from plaintext to encrypted storage | Nothing to migrate in Shelly |
| `clipboard-clear`, `clipboard-copy`, `clipboard-text`, `panel-open` and `panel-close` for the clipboard | `IPC-01` is the complete set |
| The live text for the reference's own text fields (`TextClipboard`, `clipboardText`) and reading sensitive text for them | Shelly's text fields are GTK and paste through GDK |
| `[shell.panel] clipboard_placement`, `clipboard_position`, `open_near_click_clipboard` | `CLW-02`, point 10 |
| `[shell.panel] list_item_background`, `floating_layer`, transparency modes, the global close-button switch | `DS-01`; D123 fixes the layer; Shelly's Panel component decides about a close button (`DS-20`) |
| `[keybinds]` remapping | Not in the requirements; the default keys are fixed |
| Widget keys `glyph`, `custom_image`, `custom_image_colorize`, and the keys every widget has | Not in §6.3 (as `audio.md`, `system-monitor.md`, `clock.md`) |
| Middle click opens the widget's settings | Not in `DS-44` |
| The control center's clipboard shortcut; the launcher's "Clipboard" panel entry; the scripting mirror of the clipboard text | Control center and plugins are non-goals; `LCH-08` |
| The UI scale applied to the panel | Shelly has no UI scale |

## Edge cases to test

Capture:
- Copy text in an app, quit the app, paste elsewhere: still pastes (`keep_from_closed_apps` on); with it off, the clipboard is empty.
- Kill an app halfway through serving a large PNG: not offered again. Halfway through text: the partial text is offered and stored (`svc.cpp:1198-1200`).
- Copy A then B quickly, quit B's owner: B is offered again, never A.
- `wl-copy --clear` with `keep_from_closed_apps` on: the last item comes straight back.
- A password manager that sets `x-kde-passwordManagerHint`: nothing in the panel, nothing in `entries/`, not offered after the manager exits. One that does not set it: stored like any copy.
- 5 MiB of text: not in history, still pasteable after its owner quits. A 40 MiB PNG: not in history, still pasteable. 250 MiB: dropped entirely.
- An offer of only `image/webp`, or only `text/html`: nothing recorded.
- An offer of text and `image/png` together (an office suite): stored as text (point 11).
- Copy spaces and line breaks only: not stored.
- Copy the same text twice: one entry. Copy A, B, A: three entries. Copy text equal to a pin: no new entry, the pin's text pastes.
- The launcher's calculator copy (`LCH-05`): appears in history.
- Start the shell with something on the clipboard that equals the newest stored entry: one entry (point 14).

History and storage:
- Activate the third entry: it moves to the top with "just now"; no duplicate from the echo. Activate a pin: it stays put.
- Pin an entry: it goes to the very front. Unpin it: top of the unpinned entries.
- `history_max_entries = 10` with 15 pins: all pins kept, ten unpinned. Lower the value while running: trimmed at once.
- Copy many screenshots: older screenshots go before older text.
- Restart: entries, order, pins and times restored; `index.json` and `entries/*.bin` are 0600, the directories 0700.
- A manifest that is not valid JSON: start-up must not crash; see Notes for what happens to it.
- History off: nothing new in `index.json`; the widget gone; the IPC toggle does nothing; back on: the old history returns.
- No data-control global (KWin): widget hidden, IPC toggle does nothing, no crash. Device `finished`: no crash.

Panel:
- Opens centred on the clicked bar's output; over IPC on the focused output; one panel at a time; Escape and a press outside close it.
- Search: "IMAGE" matches every image; a word after the first 200 bytes of a long text does not match; non-ASCII letters match regardless of case (point 7).
- Up and Down stop at the ends; Page Down moves a page; Enter copies and closes.
- Delete in the search field with entries listed: arms the delete. With no match listed: deletes a character.
- Delete a pin with confirmation off: still asks. Delete with confirmation off: immediate.
- Clear with no pins, with pins and unpinned entries, with only pins, with confirmation off and only pins (nothing happens). A clear that empties history closes the panel.
- Escape with a confirmation showing: the panel closes.
- A new copy while a confirmation is armed: the confirmation disappears; the selected entry stays selected (point 13).
- Image entries: thumbnail and preview appear without stalling the bar; a HEIC entry without a decoder shows the placeholder and still copies.
- Text with invalid UTF-8, or a multi-byte character at byte 8000: no warnings, no broken glyphs.
- 10 000 entries plus pins: opening and scrolling stay smooth.
- Auto-paste `auto`: text into a terminal (Ctrl+Shift+V), an image into an image editor (Ctrl+V); a compositor without a virtual keyboard: copied, not pasted, logged once.
- Image action with `gimp {path}`, with `satty -f -`, with `cat > /tmp/x.png`: the right bytes arrive; the export disappears when the entry is deleted (point 4).

## Notes for the port

- **Bind on GDK's connection** (`ARCH-21`), as `compositor/output_management.cpp:204-214` does (D129): a registry listener on `gdk_wayland_display_get_wl_display()`, on the main thread. Prefer ext over wlr in the same way as `globals.cpp:28-48`, including replacing a wlr manager when ext is announced later. For the seat, use GDK's own (`gdk_wayland_seat_get_wl_seat(gdk_display_get_default_seat(…))`) rather than binding a second `wl_seat`. Both XML files are already built (`protocols/meson.build:12-14`).
- **Never read a pipe synchronously.** Besides `NFR-01`, Shelly's own copies (a GTK field's Ctrl+C, an activated entry) are served by the same main loop: a blocking read of the echo would deadlock the shell. Watch the read end with `g_unix_fd_add`, read 16 KiB at a time until `EAGAIN`; write served data the same way on `G_IO_OUT`. Flush the display after `set_selection` and after creating a source.
- **The pending adoption is one idle callback** (`g_idle_add`) queued on a `NULL` selection and cancelled by a new offer: GDK dispatches a whole batch of Wayland events before idles run, which is the reference's "next tick".
- **Promote before copying.** The echo of an activated entry is absorbed by the duplicate rule only because the entry is already the newest unpinned one when the selection is set.
- **Sensitive offers need not be read at all** in Shelly: the reference reads them only for its own text fields. Checking the offered types is enough; nothing then needs zeroing.
- **`finished`:** drop the device. Re-create it when a manager is bound again; the reference also re-binds on every config reload, which Shelly need not copy.
- **Make text valid UTF-8 before it reaches GTK** (`g_utf8_make_valid`): previews, titles and the 8000-byte cut. The reference passes raw bytes to its renderer.
- **Keep the model pure and test it**, as the compositor backends do (`*_model.cpp` plus a thin driver): MIME choice, the steps of "What a finished read becomes", duplicates, pins, trimming, the preview cut, `payloadLooksComplete`, the blank-text test, and manifest parsing and writing. Port the scenarios of `tests/clipboard_service_test.cpp` (adoption, truncation, superseded backup, byte pressure, clear, password hint, pin echo) to Catch2 with a fake data-control driver.
- **History in memory holds metadata;** payloads load on demand on the worker and leave memory when the panel closes (`panel.cpp:983-985`). `ClipboardEntry::data` for the newest entries stays until its file is written.
- **A broken manifest:** the reference effectively replaces it at the next copy and sweeps the payloads (Persistence). Proposal: rename it once to `index.json.broken`, log it, and start with an empty history, leaving payload files for the sweep of the next write.
- **The list must be virtual** (`GtkListView` with a factory): up to 10 000 unpinned entries plus pins. Thumbnails decode at 40 px from the payload bytes directly; the reference base64-encodes the full payload into a data URI for every visible image row (`svc.cpp:744-763`; `panel.cpp:525-527`), which Shelly need not copy.
- **Keys reach the panel before the search field** in the reference. In GTK, a key controller on the panel in the capture phase reproduces it: Up, Down, Page Up, Page Down, Return, KP_Enter and Delete act on the list while entries are listed; Space types into the field; Escape closes (D123).
- **Click semantics:** activation happens on press, and only on the row that is already selected (`grid.cpp:744-765`). A `GtkListView` "activate" on single click would copy on the first click; select on the first press and activate on a press of the selected row instead.
- **Confirmations are inline cards above the two columns**, not dialogs, so they need no popover (`DS-20` Card, destructive Button). The reference colours them with `error_container`; Shelly has no such role, so the design pass picks from `error` and the surface tokens.
- **Auto-paste timing:** close the panel without its animation, wait until the surface is gone, then about 130 ms, then type. Create the virtual keyboard lazily with a keymap, as the reference does (`virtual_keyboard_service.cpp:102-116`).
- **Colour swatches:** the reference's `tryParseCssColor` was not read; `gdk_rgba_parse` is the nearest GTK equivalent and may accept a slightly different set of syntaxes.
- **Times** need a shared "5 min ago" formatter; notifications (M5) need the same one.
- **Settings:** add `{"widget.clipboard.", 4}` to `milestone_of()` (`schema.cpp`) so the sub-page appears with M4.
- Keep the MIT notice on ported code (`REF-21`); no Noctalia names in strings, paths or the export directory (`REF-22`).
- Not verified on Hyprland, niri or Mango: which data-control version each offers, and whether each offers `zwp_virtual_keyboard_manager_v1` (V6).

## Resolved in M4

| Point | Decision |
|---|---|
| 1, 2 | D154 |
| 3 | D156: kept, default `auto`; asked as Q33 |
| 4, 5, 6, 14 | D157 |
| 7 to 13 | D158 |
| Binding order | D155: chosen after the first list of globals (a crash otherwise; found in testing) |
