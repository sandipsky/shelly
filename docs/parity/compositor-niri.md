# Parity: niri compositor backend

Parity record (`REF-10`) for the niri implementation of `CompositorBackend` (`ARCH-11` to `ARCH-13`): workspaces per output (`MON-02`, `WS-10` to `WS-12`), active window (`AW-06`), overview state (`BAR-15`), output power (`PWR-11`), output modes (`BAT-03`) and log out (`SES-06`). It describes what Noctalia **5.5.0** does on niri: the IPC socket, the event stream, every event and request it uses, and how that state is joined with two Wayland protocols. The most important finding is in §1: the reference does **not** drive niri through its IPC alone, and several things the requirements ask for (switching workspace over IPC, maximise, fullscreen, modes, refresh rate) are **not in the reference at all**.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0) on 2026-11-17. All `path:line` citations are relative to that checkout.

Facts marked **[UPSTREAM]** are not from the reference. They come from niri's own repository (branch `main`, fetched 2026-11-17 through a summarising fetch tool, so they are not verbatim quotes): `niri-ipc/src/lib.rs`, `niri-ipc/src/socket.rs`, `docs/wiki/IPC.md`, `src/protocols/ext_workspace.rs`. No niri is installed on the development machine (`docs/OPEN_QUESTIONS.md`, P1), so none of them has been tried. **Check each [UPSTREAM] fact against the installed niri** (`niri msg --json …`, or `socat STDIO "$NIRI_SOCKET"`) before relying on it.

## Files read

| File | Read | What it holds |
|---|---|---|
| `src/compositors/niri/niri_runtime.h`, `.cpp` | in full | Socket path, one-shot requests, the persistent event stream, reconnect, line framing |
| `src/compositors/niri/niri_event_handler.h`, `.cpp` | in full | Base class: handlers register with the runtime and receive every event |
| `src/compositors/niri/niri_workspace_backend.h`, `.cpp` | in full | Workspace metadata (index, occupancy), windows, focused window id, overview state, focus and close by id |
| `src/compositors/niri/niri_output_backend.h`, `.cpp` | in full | Focused output from events; monitor power |
| `src/compositors/niri/niri_keyboard_backend.h`, `.cpp` | in full | Keyboard layouts (not needed by Shelly) |
| `src/compositors/workspace_backend.h`, `output_backend.h` | in full | `Workspace`, `WorkspaceBackend`, `WorkspaceMetadataBackend` interfaces |
| `src/compositors/wayland_workspaces.cpp`, `.h` | in full | Which workspace backend is active on which compositor |
| `src/compositors/compositor_platform.cpp`, `.h` | in full | How the pieces are combined; log out; overview; power |
| `src/compositors/compositor_detect.cpp`, `.h` | in full | Detection |
| `src/compositors/compositor_event_subscriptions.cpp` | in full | Plugin event subscriptions: a second way of reading the event stream (not ported) |
| `src/compositors/ext_workspace/ext_workspace_backend.cpp` | in full | The workspace list niri actually gets in the reference (see `compositor-generic.md`) |
| `src/shell/wayland/wayland_toplevels.cpp`, `foreign_toplevels.cpp` | in full | The active window niri actually gets in the reference (see `compositor-generic.md`) |
| `src/shell/bar/bar.cpp` | lines 40 to 130 | Smart auto-hide and overview |
| `src/shell/bar/widgets/workspaces_widget.cpp` | lines 40 to 350, 1472 to 1504 | Labels, click |
| `src/shell/bar/widgets/active_window_widget.cpp` | in full | Active window widget (it has no click actions) |
| `src/shell/overview/overview_launcher_capture.cpp` | lines 168 to 217 | Other niri actions sent by the reference |
| `src/shell/session/session_action_runner.cpp` | lines 150 to 284 | Log out runs on a worker thread |
| `src/app/application_ipc.cpp` | lines 362 to 415, 752 to 799 | `dpms-on/off`, workspace switch, idle screen off and on |
| `tests/niri_workspace_backend_test.cpp` | in full | Sample event payloads and a sample request |
| `docs/user/compositor-settings/niri.mdx` | in full | User-facing niri configuration |

**Not read:** the Hyprland, Sway, KDE, labwc and Umbriel backends.

## 1. Where each piece of state comes from

On niri the reference uses **three** sources. The niri IPC is a *metadata* backend laid over two Wayland protocols; it is not the workspace backend.

| Capability (`ARCH-11`) | Source in the reference | Evidence |
|---|---|---|
| Workspace list, name, per-output grouping, order, **active** flag, **urgent** flag | `ext-workspace-v1` | `Niri` falls through to `tryFallback`, whose first choice is the ext backend: `src/compositors/wayland_workspaces.cpp:177-184`, `:110-114` |
| Switch to a workspace | `ext_workspace_handle_v1.activate` + `ext_workspace_manager_v1.commit` | `src/compositors/compositor_platform.cpp:1375-1391`, `src/compositors/ext_workspace/ext_workspace_backend.cpp:114-220` |
| Workspace **index** (label) and **occupied** | niri IPC, written onto the ext list by `NiriWorkspaceBackend::apply()` | `src/compositors/compositor_platform.cpp:412-416`, `:1454-1459`; `src/compositors/niri/niri_workspace_backend.cpp:133-203` |
| Active window: title, app id, output | `wlr-foreign-toplevel-management` (the activated handle) | `src/compositors/compositor_platform.cpp:847-894`, `:896-915` |
| Focused output | niri IPC (`NiriOutputBackend`) | `src/compositors/compositor_platform.cpp:396-397`, `:794-803` |
| Overview open or closed | niri IPC | `src/compositors/niri/niri_workspace_backend.cpp:353-367`, `:430-459` |
| Focused window id; focus or close a window by id (taskbar, dock, switcher) | niri IPC | `src/compositors/niri/niri_workspace_backend.cpp:302-331` |
| Output power | niri IPC | `src/compositors/niri/niri_output_backend.cpp:116-122` |
| Log out | niri IPC | `src/compositors/compositor_platform.cpp:1794-1797` |
| Keyboard layout | niri IPC | `src/compositors/niri/niri_keyboard_backend.cpp` |
| Close a window (taskbar and dock only; the active window widget has no close) | `zwlr_foreign_toplevel_handle_v1.close` when a wlr handle exists, else IPC `CloseWindow` by id | `src/compositors/compositor_platform.cpp:1146-1160` |
| Toggle maximise, toggle fullscreen | **NOT FOUND** (§7.3) | |
| Output modes, set refresh rate | **NOT FOUND** (§10) | |

What niri publishes through `ext-workspace-v1` **[UPSTREAM]** (`src/protocols/ext_workspace.rs`): one group per output; `name` is the workspace name, or the 1-based index as text for an unnamed workspace; `id` is sent only for named workspaces and equals the name; `coordinates` is `[0, zero-based index]`; state bit `active` means "active on its monitor" (not "has keyboard focus"), `urgent` follows the workspace; `hidden` is never set; `create_workspace` is accepted and ignored; global version 1.

## 2. Detection and socket

- niri is detected when `NIRI_SOCKET` is set and non-empty. It is checked third, after `UMBRIEL_SOCKET` and `LABWC_PID` (`src/compositors/compositor_detect.cpp:30-38`). Failing that, when `XDG_CURRENT_DESKTOP:XDG_SESSION_DESKTOP:DESKTOP_SESSION` contains `niri`, case-insensitively (`:12-26`, `:54-56`). The result is cached for the life of the process (`:80-83`).
- **Socket path:** the value of `$NIRI_SOCKET`, used as is. There is no fallback path and no directory scan (`src/compositors/niri/niri_runtime.cpp:403-409`). The path is read once and cached; `refresh()` re-reads it but only the test calls it (`:165-169`).
- If the variable is empty (detected by the desktop hint only), `available()` is false: no event stream, every request fails, `apply()` does nothing (`:57-60`, `:92-94`; `niri_workspace_backend.cpp:134`). The ext-workspace and foreign-toplevel parts still work.
- A path of 108 bytes or more (`sizeof(sun_path)`) is rejected (`niri_runtime.cpp:103-106`, `:256-261`).
- Socket type: `AF_UNIX`, `SOCK_STREAM | SOCK_CLOEXEC` (`:96`, `:248`).

## 3. Framing

One JSON document per line, both ways, terminated by `\n`.

- A request is the JSON text followed by one `\n` (`niri_runtime.cpp:82-88`; the stream request is the constant at `niri_runtime.h:16`).
- Incoming data is split on `\n`. A trailing `\r` is stripped; empty lines are skipped; each line is parsed on its own (`niri_runtime.cpp:342-365`).
- A reply is `{"Ok": …}` or `{"Err": …}`. The reference tests only for the presence of the key `Ok` (`:76-79`). **[UPSTREAM]** `Reply = Result<Response, String>`: success is `{"Ok":<response>}`, failure is `{"Err":"<message>"}`; a request with nothing to return answers `{"Ok":"Handled"}`.
- An event is an object with **exactly one key**, the event name, whose value is the payload: `{"<EventName>": <payload>}` (`:388-394`).

## 4. Connections

The reference keeps **one persistent connection** for events and opens **a new short-lived connection for every request or action**.

### 4.1 One-shot requests

`NiriRuntime::request()` (`niri_runtime.cpp:90-163`):

1. `socket()`, `connect()` (blocking).
2. Write the whole request, retrying on `EINTR`.
3. Read 4096 bytes at a time until the buffer holds a `\n` or the peer closes.
4. Close. Keep the text before the first `\n`.
5. Empty → `NoResponse`. Not JSON → `InvalidJson`. Otherwise `Replied`.

The write side is not shut down. There is **no timeout**: a niri that accepts and never answers blocks the caller for ever.

`requestOk(request, acceptNoResponse)` (`:71-80`): `NoResponse` returns `acceptNoResponse`; otherwise true only if the reply is an object containing `Ok`. `requestAction(action, acceptNoResponse)` wraps the action as `{"Action": <action>}` and adds `\n` (`:82-88`).

### 4.2 Event stream

`NiriRuntime::connectIfNeeded()` (`niri_runtime.cpp:237-286`):

1. `socket()`, blocking `connect()`.
2. Write exactly these 14 bytes (`niri_runtime.h:16`):

   ```
   "EventStream"\n
   ```

   The double quotes are part of the request: it is the JSON string `"EventStream"`.
3. Only then set `O_NONBLOCK`.
4. Clear the read buffer, clear the reconnect timer, reset the backoff to 2 s.

**Handshake reply.** niri answers with one line before the first event. The reference does not wait for it or inspect it: any line that is an object containing `Ok` is dropped, at any time (`niri_runtime.cpp:380-382`). **[UPSTREAM]** the line is `{"Ok":"Handled"}`. A line containing `Err` closes the socket and schedules a reconnect (`:383-387`).

**Initial state.** The reference relies on niri sending full snapshots right after the handshake (`niri_output_backend.cpp:49-50`). **[UPSTREAM]** the stream is "designed to give you the complete current state up-front, then follow up with updates"; updates are usually but not always atomic (a window may name a workspace that is already gone).

**Reading** (`niri_runtime.cpp:308-340`): read until `EAGAIN`, appending to a buffer, then parse complete lines. If the buffer passes **1 MiB** (`kReadBufferMaxBytes`, `:24`, `:314-319`) the socket is closed and a reconnect scheduled. `read() == 0` or any error other than `EINTR`/`EAGAIN` does the same.

**Dispatch** (`:367-395`): a line that is not valid JSON is logged and skipped; a non-object is skipped; an object with a number of keys other than one is skipped; otherwise `(key, value)` goes to every registered handler in registration order (`:192-198`). There are three handlers on niri: `NiriWorkspaceBackend`, `NiriOutputBackend`, `NiriKeyboardBackend` (`compositor_platform.cpp:397`, `:416`, `:436`).

### 4.3 Reconnect

- `POLLERR | POLLHUP | POLLNVAL`, end of file, a read error, an `Err` line or an oversized buffer → close, then retry after a backoff (`niri_runtime.cpp:220-235`, `:288-306`).
- Backoff: **2 s, doubling, capped at 30 s** (`:22-23`, `:301-306`). It is reset to 2 s as soon as a connect and the write of the request succeed, not when the first event arrives (`:283`).
- The loop is driven by the poll timeout: no socket and no timer → 0 (try now); otherwise the milliseconds left (`:208-218`).
- **State is not cleared when the stream drops.** `handleStreamReset()` runs only from `cleanup()` at shutdown (`:173-178`, `:200-206`). After a drop the cached workspaces, windows, focus and overview stay as they were until the new stream's snapshots replace them.

## 5. Events

Shapes: the field lists are **[UPSTREAM]** (`niri-ipc` `Event`, `Workspace`, `Window`); "Read" lists what the reference actually reads. Sample values for `id`, `idx`, `name`, `output`, `app_id` are from `tests/niri_workspace_backend_test.cpp:47-88`.

### 5.1 Handled

**`WorkspacesChanged`** — full replacement of the workspace set.

```json
{"WorkspacesChanged":{"workspaces":[
  {"id":1,"idx":1,"name":"development","output":"DP-1","is_urgent":false,"is_active":true,"is_focused":true,"active_window_id":41},
  {"id":2,"idx":2,"name":null,"output":"DP-1","is_urgent":false,"is_active":false,"is_focused":false,"active_window_id":null}
]}}
```

| Field | Type [UPSTREAM] | Read by the reference |
|---|---|---|
| `id` | u64, unique, stable while the workspace lives | yes |
| `idx` | u8, index on its monitor; changes when workspaces are moved or reordered | yes |
| `name` | string or null | yes (null → empty) |
| `output` | string (connector name) or null | yes (null → empty) |
| `is_focused` | bool | only by `NiriOutputBackend` |
| `is_active` | bool, active on its output | **no** |
| `is_urgent` | bool | **no** |
| `active_window_id` | u64 or null | **no** |

- `NiriWorkspaceBackend` (`niri_workspace_backend.cpp:383-402`, `:612-629`): builds a new `id → {id, idx, name, output}` map. An entry is skipped unless it is an object with non-negative integer `id` and `idx`. `idx` is narrowed to `uint8_t`. If the new map equals the old one, nothing is reported. The payload may also be a bare array (`:63-72`).
- `NiriOutputBackend` (`niri_output_backend.cpp:51-83`): requires the object form with a `workspaces` array. Rebuilds `id → output` (output trimmed; entries with no output are skipped). For each workspace with `is_focused: true` it sets the focused output. If none is focused, the previous focused output is **kept**.

**`WorkspaceActivated`** — `{"WorkspaceActivated":{"id":2,"focused":true}}` (`id` u64, `focused` bool: "whether this workspace also became focused" [UPSTREAM]).

- Handled only by `NiriOutputBackend` (`niri_output_backend.cpp:87-106`): when `focused` is true, the focused output becomes the cached output of workspace `id`. With `focused: false` nothing happens.
- `NiriWorkspaceBackend` ignores it: which workspace is active comes from `ext-workspace-v1`.

**`WindowsChanged`** — full replacement of the window set.

```json
{"WindowsChanged":{"windows":[
  {"id":41,"title":"t","app_id":"com.mitchellh.ghostty","pid":1234,"workspace_id":1,"is_focused":true,"is_floating":false,"is_urgent":false,
   "layout":{"pos_in_scrolling_layout":[1,1]}}
]}}
```

Read: `id`, `workspace_id`, `app_id` (falling back to `class` when `app_id` is empty), `title`, `layout.pos_in_scrolling_layout[0..1]`, `is_focused` (`niri_workspace_backend.cpp:631-689`). Not read: `pid`, `is_floating`, `is_urgent`, `focus_timestamp`, the rest of `layout`.

Handler (`:404-428`): parse every window; the focused window id becomes the `id` of the **first** entry with `is_focused: true`, or none (`:592-610`); replace the map; recount occupancy only if membership changed (same ids, same `workspace_id` and `app_id`, `:691-706`). Reports a change only when membership or focus changed: a title-only change is stored silently.

**`WindowOpenedOrChanged`** — `{"WindowOpenedOrChanged":{"window":{ …one window object… }}}`.

Handler (`:461-503`): the payload may be `{"window":{…}}` or a bare window object carrying `id` (`:74-85`). `is_focused: true` makes this the focused window; `is_focused: false` clears the focus only if this window held it. Fields are merged onto the existing entry (§5.3). Reports when membership, layout position or focus changed.

**`WindowClosed`** — `{"WindowClosed":{"id":42}}`.

Handler (`:553-573`): accepts a bare number, `{"id":…}` or `{"window_id":…}`. Erases the window, clears the focused id if it was this window, recounts occupancy. An unknown id is ignored.

**`WindowFocusChanged`** — `{"WindowFocusChanged":{"id":42}}` or `{"WindowFocusChanged":{"id":null}}`.

Handler (`:575-590`): sets or clears the focused window id; accepts a bare number or null as well. "All other windows are no longer focused" [UPSTREAM]: the event is the only notice the previously focused window gets.

**`WindowLayoutsChanged`** — `{"WindowLayoutsChanged":{"changes":[[41,{"pos_in_scrolling_layout":[2,1]}]]}}` (array of `[id, layout]` pairs).

Handler (`:505-551`): updates the stored column and row of known windows. Used only to order taskbar entries. Shelly has no use for it.

**`OverviewOpenedOrClosed`** — `{"OverviewOpenedOrClosed":{"is_open":true}}`.

Handler (`:353-357`, `:430-459`): see §9. The reference also accepts `OverviewOpened` and `OverviewClosed` as event names (`:358-367`); they are not in upstream's current event list.

**`KeyboardLayoutsChanged`**, **`KeyboardLayoutSwitched`** — `{"KeyboardLayoutsChanged":{"keyboard_layouts":{"names":[…],"current_idx":0}}}`, `{"KeyboardLayoutSwitched":{"idx":1}}`.

`NiriKeyboardBackend` ignores the payload and fires its change callback (`niri_keyboard_backend.cpp:90-97`); the state is then fetched with a blocking `"KeyboardLayouts"` request (`:68-78`). Not needed by Shelly (`OSD-03` drops the keyboard-layout kind; there is no layout widget).

### 5.2 Received and ignored

No handler matches these, so they fall through (`niri_workspace_backend.cpp:347-381`):

| Event [UPSTREAM] | Payload [UPSTREAM] | Consequence |
|---|---|---|
| `WorkspaceUrgencyChanged` | `{"id":u64,"urgent":bool}` | Urgency comes from `ext-workspace-v1` instead (§13) |
| `WorkspaceActiveWindowChanged` | `{"workspace_id":u64,"active_window_id":u64\|null}` | Unused |
| `WindowUrgencyChanged` | `{"id":u64,"urgent":bool}` | Unused |
| `WindowFocusTimestampChanged` | `{"id":u64,"focus_timestamp":…}` | Unused |
| `ConfigLoaded`, `ScreenshotCaptured`, `CastsChanged`, `CastStartedOrChanged`, `CastStopped`, `TouchpadToggled` | | Unused |

### 5.3 Parsing rules worth copying

- **Unsigned ids** (`:16-27`): accept an unsigned number, or a signed integer ≥ 0. Anything else is "absent".
- **Optional strings** (`:55-61`): a missing key, `null` or a non-string is the empty string.
- **`workspace_id: null` keeps the last known workspace** (`:653-660`). niri sends null while a window is being moved interactively; treating it as "no workspace" would make the workspace look empty. A window first seen with null has no workspace and is not counted.
- **Titles are flattened to one line** (`:671-674`; `lib/util/string_utils.h:39-60`): every run of whitespace, including newlines and tabs, becomes one space; leading whitespace is dropped.
- **Overview payload** (`:430-449`, `:87-108`): a bool; or the strings `open`, `opened`, `true` (open) and `closed`, `false` (closed); or an object with `is_open`, then `isOpen`, then `open`, each a bool or one of those strings. Upstream sends only `{"is_open":bool}`.

```cpp
// Merge rule for a window object (niri_workspace_backend.cpp:647-689), simplified.
if (j.contains("workspace_id"))
  if (auto id = optUnsigned(j, "workspace_id")) st.workspaceId = id;   // null: keep the old one
if (j.contains("app_id") || j.contains("class")) {
  st.appId = optString(j, "app_id");
  if (st.appId.empty()) st.appId = optString(j, "class");
}
if (j.contains("title")) st.title = singleLine(optString(j, "title"));
```

## 6. Workspace model

niri workspaces belong to an output; each output has its own `idx` sequence. The reference's `Workspace` is `{id, name, coordinates, index, active, urgent, occupied}` (`src/compositors/workspace_backend.h:19-27`).

| Aspect | What the reference uses | Evidence |
|---|---|---|
| Which workspaces an output shows | The ext-workspace groups that contain that `wl_output` | `ext_workspace_backend.cpp:272-291` |
| Order | Sort by ext `coordinates` (on niri `[0, index]`), so by niri's index | `ext_workspace_backend.cpp:289` |
| `id`, `name` | From ext-workspace. On niri: `id` set only for named workspaces [UPSTREAM] | `ext_workspace_backend.cpp:356-368` |
| Focused (`active`) | ext state bit `active`: the workspace shown on its output. **Not** IPC `is_active` or `is_focused` | `ext_workspace_backend.cpp:384-397` |
| Urgent | ext state bit `urgent`. **Not** IPC `is_urgent` | same |
| `index` | IPC `idx`, copied when > 0 | `niri_workspace_backend.cpp:192-196` |
| Occupied | IPC: at least one window whose `workspace_id` is this workspace's `id` | `niri_workspace_backend.cpp:197`, `:752-760` |
| Label | With the default label source `Id`: `index` if > 0; else the leading digits of the id, else of the name, when they form a number > 0; else the name; else position + 1. With `Name`: the name, else the id | `src/shell/bar/widgets/workspaces_widget.cpp:1472-1487`, `:1524-1546`; `workspaces_widget.h:39` |
| Which output has focus | IPC `is_focused` / `WorkspaceActivated.focused` → output name → `wl_output` by connector name or description | `niri_output_backend.cpp`, `compositor_platform.cpp:1933-1946` |

### The join between ext workspaces and IPC workspaces

`NiriWorkspaceBackend::apply(workspaces, outputName)` (`niri_workspace_backend.cpp:133-203`) is needed only because the list and the metadata come from different sources. It does nothing unless the socket is available and both lists are non-empty. IPC workspaces for the output (all, when the name is empty) are sorted by `idx`, then `id` (`:205-224`). Each ext workspace takes the first unused candidate matching, in this order:

1. ext `id` parsed as a whole unsigned number equals IPC `id`;
2. ext `name` is non-empty and equals IPC `name`;
3. the leading digits of ext `id`, else of ext `name`, as a number > 0, equal IPC `idx`.

Then, only when an output name was given, each still-unmatched ext workspace takes the next unused candidate in order. Matched: `index = idx` (if > 0), `occupied` from the count. Unmatched: `index = 0`, `occupied = false`.

The output name is the `wl_output.name` of the bar's output (`compositor_platform.cpp:1948-1958`), compared with IPC `output` by string equality.

### Switching workspace

Click (`workspaces_widget.cpp:149-155`) and `workspace-switch next|prev` (`src/app/application_ipc.cpp:376-415`, which stops at the ends: no wraparound) both end in `ext_workspace_handle_v1.activate` + `commit`. **The reference never sends a `FocusWorkspace` action to niri.** It can only switch to a workspace the compositor currently reports. It has no notion of "workspace N that does not exist yet"; niri always keeps one empty workspace at the end of each output, which is how an empty workspace is reachable.

## 7. Requests and actions

### 7.1 Sent by the reference

Each line below is the exact request, followed by `\n`. `nlohmann::json::dump()` writes compact JSON with object keys in alphabetical order.

| Purpose | Request | Reply handling | Evidence |
|---|---|---|---|
| Start the event stream | `"EventStream"` | §4.2 | `niri_runtime.h:16` |
| Power monitors off | `{"Action":{"PowerOffMonitors":{}}}` | `Ok` required | `niri_output_backend.cpp:116-122` |
| Power monitors on | `{"Action":{"PowerOnMonitors":{}}}` | `Ok` required | same |
| Quit niri | `{"Action":{"Quit":{"skip_confirmation":true}}}` | `Ok`, **or no reply at all** | `compositor_platform.cpp:1794-1797` |
| Close a window by id | `{"Action":{"CloseWindow":{"id":42}}}` | `Ok` required | `niri_workspace_backend.cpp:321-331`; `tests/niri_workspace_backend_test.cpp:127` |
| Focus a window by id | `{"Action":{"FocusWindow":{"id":42}}}` | `Ok` required | `niri_workspace_backend.cpp:302-312` |
| Toggle the overview | `{"Action":{"ToggleOverview":{}}}` | `Ok` required | `compositor_platform.cpp:1885-1896` |
| Overview navigation | `{"Action":{"FocusColumnLeft":{}}}`, `FocusColumnRight`, `FocusWorkspaceUp`, `FocusWorkspaceDown` | `Ok` required | `src/shell/overview/overview_launcher_capture.cpp:172-217` |
| Next keyboard layout | `{"Action":{"SwitchLayout":{"layout":"Next"}}}` | `Ok` required | `niri_keyboard_backend.cpp:57-66` |
| Keyboard layouts | `"KeyboardLayouts"` | `{"Ok":{"KeyboardLayouts":{"names":[…],"current_idx":0}}}` | `niri_keyboard_backend.cpp:10-48`, `:73` |

The window id in `CloseWindow` and `FocusWindow` must parse completely as an unsigned decimal, or nothing is sent (`niri_workspace_backend.cpp:712-723`).

### 7.2 Does an action use a second connection?

Yes, always. Every row above except the first opens its own connection, writes one line, reads one line and closes (§4.1). The event-stream connection is never written to after the initial request.

### 7.3 NOT FOUND in the reference

Searched `src/` for `FocusWorkspace`, `MaximizeColumn`, `FullscreenWindow`, `"Outputs"`, `"Output"`, `"Workspaces"`, `"Windows"`, `FocusedWindow`, `FocusedOutput` and, case-insensitively, `maximi[sz]e`: no niri request of that kind exists. `FocusWorkspaceUp/Down` appear only for overview navigation. The reference's active window widget has no click handler at all (`src/shell/bar/widgets/active_window_widget.cpp`). `AW-06` and `WS-11` on niri are therefore new code. What niri offers **[UPSTREAM]**:

| Purpose | Request [UPSTREAM] | Note |
|---|---|---|
| Focus workspace by id | `{"Action":{"FocusWorkspace":{"reference":{"Id":8}}}}` | Verbatim from niri's IPC wiki page. `Id` is the `id` of §5.1 |
| Focus workspace by index | `{"Action":{"FocusWorkspace":{"reference":{"Index":2}}}}` | Verbatim from the wiki. `Index` is a u8. Which output's sequence it refers to, and what happens for an index past the last workspace, were not checked |
| Focus workspace by name | `{"Action":{"FocusWorkspace":{"reference":{"Name":"development"}}}}` | From the `WorkspaceReferenceArg` enum |
| Maximise the focused column | `{"Action":{"MaximizeColumn":{}}}` | No fields. Whether it toggles was not checked |
| Maximise a window to the screen edges | `{"Action":{"MaximizeWindowToEdges":{"id":null}}}` | Present on `main`; may be missing from an older niri, which then answers `{"Err":…}` |
| Toggle fullscreen | `{"Action":{"FullscreenWindow":{"id":null}}}` | `id` is `Option<u64>`: `null` = the focused window. Send the key explicitly |
| Close the focused window | `{"Action":{"CloseWindow":{"id":null}}}` | The reference only uses the form with an id |
| Reply to all of these | `{"Ok":"Handled"}` or `{"Err":"…"}` | |

## 8. Active window

- **Title and app id** come from the activated `zwlr_foreign_toplevel_handle_v1`, not from niri's IPC (`compositor_platform.cpp:847-894`; details in `compositor-generic.md` §5). The identifier is `appId + ":" + title`.
- **Output** of the active window: the `wl_output` that handle last entered (`compositor_platform.cpp:896-915`).
- **Empty title:** the widget shows the app id instead (`active_window_widget.cpp:181-186`).
- The IPC window table (§5) feeds only the focused window **id** (`niri_workspace_backend.cpp:314-319`; `compositor_platform.cpp:1289-1301`), used by the taskbar, dock and window switcher.
- The same data is available from IPC alone: the window whose `id` equals the focused id gives `app_id` and `title`; its `workspace_id` gives a workspace whose `output` is the output.

## 9. Overview

- State: unknown until the first `OverviewOpenedOrClosed`; then open or closed (`niri_workspace_backend.h:31-32`, `.cpp:455-458`). A separate callback fires only on a real change, or on the first value (`:455`).
- `canTrackOverviewState()` is true whenever the socket path is known (`:123`).
- On reset at shutdown the state returns to unknown; if the overview was open, the callback fires (`:335-345`).
- Callers must test "known **and** open": the platform's `isOverviewOpen()` answers **true** while the state is unknown (`compositor_platform.cpp:1878-1883`).
- **Smart auto-hide** (`BAR-15`): the bar stays visible while `hasOverviewState() && isOverviewOpen()`; otherwise it is visible exactly when the active workspace on that output has no windows (`src/shell/bar/bar.cpp:124-129`). An overview change schedules a re-evaluation (`src/app/application_ui.cpp:713-717`).
- "Has windows" (`bar.cpp:93-122`): take the workspace with `active` set; it has windows if any non-minimised window assignment names it by id, name or index (`bar.cpp:77-91`). On niri the assignments are the IPC windows, keyed by the workspace's name, else `idx`, else `id` (`niri_workspace_backend.cpp:267-300`, `:739-750`). With no assignments at all it falls back to `occupied`.
- Closing the overview from the shell: `ToggleOverview`, sent only when the overview is known to be open (`compositor_platform.cpp:1885-1896`).
- Dropped (not in Shelly's requirements): `niri_overview_type_to_launch_enabled`, `niri_overview_close_on_launch_enabled` and the key capture behind them (`docs/user/compositor-settings/niri.mdx:73-95`).

## 10. Outputs, modes, refresh rate

**NOT FOUND.** The reference never asks niri for its outputs and never sets a mode. Searched `src/` for `"Outputs"`, `"Output"`, `refresh_rate`, `refreshRate`, `set_mode`, `create_configuration`, `wlr-randr` (the last appears only for generic output power). Output names come from `wl_output.name` (`lib/wayland/wayland_connection.cpp:122-139`); `wl_output.mode`'s refresh value is discarded (`:86-97`). `BAT-03` row 4 is new code on every compositor.

What niri offers **[UPSTREAM]**:

- Request `"Outputs"` → `{"Ok":{"Outputs":{"<name>":{…}}}}`, a map keyed by output name. Each output: `name`, `make`, `model`, `serial` (string|null), `physical_size` ([w,h]|null), `modes` (array), `current_mode` (index into `modes`, or null), `is_custom_mode`, `vrr_supported`, `vrr_enabled`, `logical` ({`x`,`y`,`width`,`height`,`scale`,`transform`}|null), `max_bpc`.
- A mode: `{"width":u16,"height":u16,"refresh_rate":u32,"is_preferred":bool}`. **`refresh_rate` is in millihertz.**
- Set a mode: `{"Output":{"output":"<name>","action":{"Mode":{"mode":{"Specific":{"width":2560,"height":1440,"refresh":143.912}}}}}}`; automatic: `{"Output":{"output":"<name>","action":{"Mode":{"mode":"Automatic"}}}}`. The enums carry no serde renaming, so this is serde's default external tagging. **`refresh` here is a float and its unit is not stated in the source** (the doc comment is only "Refresh rate."); niri's config syntax `mode "2560x1440@143.912"` suggests hertz. Confirm with `niri msg output <name> mode <WxH@R>` and `niri msg --json outputs` before coding.
- Reply: `{"Ok":{"OutputConfigChanged":"Applied"}}` or `{"Ok":{"OutputConfigChanged":"OutputWasMissing"}}`.
- Whether such a change is temporary (not written to niri's config), as `BAT-03` requires, was not confirmed from the fetched sources.
- No event in the fetched event list announces a mode change; after setting a mode, ask for `"Outputs"` again.

## 11. Output power

- Off: `{"Action":{"PowerOffMonitors":{}}}`. On: `{"Action":{"PowerOnMonitors":{}}}`. Both act on all monitors; there is no per-output form in the reference (`niri_output_backend.cpp:116-122`).
- The platform remembers the last requested state; a failed "off" is still remembered as off, since some outputs may have gone dark (`compositor_platform.cpp:1821-1834`).
- **Who turns the screens back on:** the reference itself. Its idle behaviour `screen_off` pairs the idle action `ScreenOff` with the resume action `ScreenOn` (`src/config/config_types.cpp:243-248`; `src/app/application_ipc.cpp:786-789`), so on activity it sends `PowerOnMonitors`. It does not rely on niri waking the monitors by itself.
- Before powering off, the reference lets the lock screen prepare a frame and cancels a pending power-off if a newer request arrives (`application_ipc.cpp:752-773`). That belongs to the lock-screen parity file.

## 12. Log out

`CompositorPlatform::requestSessionExit()` (`compositor_platform.cpp:1771-1819`):

1. If the command `uwsm` exists and `uwsm check is-active compositor-only` exits 0 within **2000 ms**: run `uwsm stop` detached and return.
2. Otherwise, on niri: `{"Action":{"Quit":{"skip_confirmation":true}}}`, counting **no reply** as success, because niri may exit before answering. `skip_confirmation: true` suppresses niri's own confirmation dialog; the session panel is the confirmation.
3. On niri there is no further fallback: the result of step 2 is returned directly. The `loginctl`/`systemctl` fallback (`:160-176`) is reached only by compositors whose case ends in `break`.

It runs on a detached worker thread (`src/shell/session/session_action_runner.cpp:211-221`, `:263-266`), after the user's logout hook.

## 13. Urgency

- The reference takes a workspace's urgent flag from the `ext-workspace-v1` state bit (`ext_workspace_backend.cpp:390-397`). niri's `is_urgent`, `WorkspaceUrgencyChanged` and `WindowUrgencyChanged` are not read (§5.2).
- On top of that it ORs in user-set "workspace alerts" (`compositor_platform.cpp:1448-1450`; `src/compositors/workspace_alert_service.h:13-23`), an IPC feature Shelly does not have.
- An urgent workspace is only drawn in the urgent colour; nothing flashes (`docs/parity/REFERENCE.md`, D34).

## 14. Threading and I/O

- The reference is single-threaded around its own `poll()` loop (`src/app/main_loop.cpp:394-507`). The event socket is one poll source (`src/compositors/workspace_poll_source.h`; `compositor_platform.cpp:1393-1437`); reconnect timing is the poll timeout.
- The event socket is non-blocking, but **connecting it and writing the stream request are blocking**, on the main thread (§4.2).
- **Every one-shot request blocks the main thread** with no timeout (§4.1). The one exception is log out, which runs on a worker thread.
- `NiriRuntime::request()` is `const` and shares only the cached socket path with the main thread.
- Change notification: each handler returns whether anything changed; the backend then calls one callback. The platform wraps it and drops notifications where a snapshot of all outputs' workspaces, window assignments and the focused window id is unchanged (`compositor_platform.cpp:1342-1366`, `:1960-2038`).

## 15. Dropped, and why

| Reference feature | Why |
|---|---|
| Keyboard layouts (`NiriKeyboardBackend`, `SwitchLayout`, `"KeyboardLayouts"`) | No layout widget (§1.3 of the requirements); `OSD-03` drops the layout OSD |
| `FocusWindow`, `CloseWindow` by id, window layout positions, app ids per workspace | Taskbar, dock and window switcher are non-goals (§1.3) |
| Plugin event subscriptions (`compositor_event_subscriptions.cpp`): a second stream connection per subscriber, 1 s to 30 s backoff, a synthetic `reset` event | Plugins are a non-goal (§1.3) |
| Overview type-to-launch, close-on-launch, `ToggleOverview`, overview navigation actions | Not in the requirements |
| Workspace alerts | Not in the requirements |
| `uwsm` branch of log out | Kept or dropped with the Session parity file (`SES-06`), not here |

## 16. Edge cases to test

- `NIRI_SOCKET` unset but the desktop hint says niri: no socket features, no crash.
- niri restarted while Shelly runs: reconnect within the backoff; state replaced by the new snapshots (`ARCH-13`).
- A window dragged between workspaces: `workspace_id` goes null and comes back; the source workspace must not flicker to "empty".
- Two outputs: each bar shows only its output's workspaces, in index order; focus moving between outputs.
- A named workspace and an unnamed one on the same output.
- Workspaces reordered or moved to another output: `idx` and `output` change, `id` does not.
- The last window on a workspace closes: occupied clears; niri may remove the workspace in the same burst.
- Focus on a layer surface (Shelly's own launcher): what `WindowFocusChanged` reports, and what the active window widget should show.
- Overview opened and closed with Smart auto-hide on.
- `Quit` with no reply. An unknown action answering `{"Err":…}`.
- A very large first `WindowsChanged` line.

## Notes for the port

1. **Decide the source of truth first.** The reference joins `ext-workspace-v1`, `wlr-foreign-toplevel` and IPC, and needs the three-step matching of §6 to do it. Everything `ARCH-11` asks for is in the event stream alone: workspaces with `id`, `idx`, `name`, `output`, `is_active`, `is_focused`, `is_urgent`; windows with `app_id`, `title`, `is_focused`, `workspace_id`; the overview. An IPC-only niri backend has no join and no dependence on niri's protocol support, but it is a deliberate departure from the reference's structure and uses fields the reference never reads (`is_active`, `is_urgent`). Record the choice in `docs/DECISIONS.md` either way.
2. **"Focused" has two meanings.** The reference's `active` is "shown on its output" (ext state; IPC `is_active` has the same meaning [UPSTREAM]), which is what a per-output widget needs (`MON-02`). IPC `is_focused` is true for one workspace in the whole session. Do not map `ARCH-11`'s "focused" to `is_focused` or every bar but one shows no focused workspace.
3. **`WS-10` Fixed mode has no counterpart.** The reference shows the workspaces niri reports; niri creates and removes them as windows come and go and keeps one empty at the end. "Workspaces 1…N always" and "click an empty one in Fixed mode" (`WS-11`) need a rule for an index niri does not currently have. `FocusWorkspace` by `Index` exists [UPSTREAM] but its behaviour past the end is unverified. This is an open question for the owner, not something to guess.
4. **`AW-06`, `WS-11` over IPC and `BAT-03` are new code** (§7.3, §10). The requests listed there are from upstream, untested. niri's "maximise" is a column operation; the requirement's fallback to fullscreen should not be needed, but which of `MaximizeColumn` and `MaximizeWindowToEdges` the owner means is a decision.
5. **No blocking I/O on the main loop** (`NFR-01`). Replace both `connect()` calls, the handshake write and every one-shot request with GIO async socket calls (or a worker thread), and give requests a timeout. The reference's blocking pattern must not be copied.
6. **GLib instead of the poll loop.** The event socket becomes a `GSource` (or a `GDataInputStream` read line by line); the backoff becomes a GLib timeout. Keep the 2 s → 30 s doubling, the 1 MiB line cap and the "exactly one key" rule.
7. **Clear or mark state stale on disconnect.** The reference keeps stale state until the new snapshots arrive (§4.3). For `NFR-04` Shelly should at least mark the backend unavailable so dependent UI can disable itself, and must not treat a missing `OverviewOpenedOrClosed` as "open".
8. **Tolerant parsing is cheap; keep it.** Unsigned-or-non-negative ids, null-as-empty strings, null `workspace_id` keeping the old value, single-line titles.
9. **Output matching is by name.** IPC `output` is the connector name; in GTK compare with `gdk_monitor_get_connector()`.
10. **A JSON parser is a new dependency.** The reference uses nlohmann/json (`meson.build:89`); §8 of the requirements lists none. Whatever is chosen must be recorded in `docs/DECISIONS.md`.
11. **Log out** may return no reply; treat end-of-file without a line as success for `Quit` only.
12. **Tests** (`TEST-01`): the parsing and the workspace model need no display. The reference's own test drives the backend with literal payloads and a fake listening socket (`tests/niri_workspace_backend_test.cpp`); the same approach fits Catch2.

## Resolved in M1

Shelly reads niri through its IPC alone (D61), switches with `FocusWorkspace` by id, maximizes with `MaximizeColumn` (D63, Q13), and reaches a Fixed slot past the last workspace through niri's trailing empty one (D64). Modes and refresh rate wait for `BAT-03` (M3).
