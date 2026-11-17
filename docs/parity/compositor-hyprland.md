# Parity: Hyprland compositor backend

Parity record (`REF-10`) for the Hyprland implementation of `CompositorBackend` (`ARCH-11` to `ARCH-13`) and for compositor detection for all backends (`ARCH-12`). It records how Noctalia **5.5.0** talks to Hyprland: the socket paths, every request string, every reply field that is read, every socket2 event that is handled, and how workspace, window and output state is derived from them, so that the backend can be written without opening the reference again. It serves `MON-01` to `MON-04`, `WS-10` to `WS-12`, `WS-16`, `AW-06`, `AW-07`, `BAR-15`, `IPC-02`, `BAT-03`, `PWR-11` and `SES-06`. The niri, Mango and generic backends need their own parity files; only their detection and selection is covered here. Where something was looked for and not found, the text says **NOT FOUND** and names the search.

## Files read

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, a source archive without `.git`; D31) on 2026-11-17. Citations below use the file's base name and line; this table gives the directory. A citation that starts with `:` is in the file named last before it. "In full" unless a range is given.

| File | Read | What it holds |
|---|---|---|
| `src/compositors/compositor_detect.h`, `.cpp` | in full | `CompositorKind`, detection from the environment |
| `src/compositors/compositor_platform.h`, `.cpp` | in full (2039 lines) | `CompositorPlatform`, the facade the whole shell uses; output power, focused output, log out |
| `src/compositors/compositor_runtime.h`, `.cpp` | in full | Registry that owns one runtime object per compositor |
| `src/compositors/workspace_backend.h` | in full | `Workspace`, `WorkspaceWindow`, `WorkspaceBackend`, `WorkspaceMetadataBackend` |
| `src/compositors/output_backend.h` | in full | Only `OutputLifecycleObserver` |
| `src/compositors/wayland_workspaces.h`, `.cpp` | in full | Owns every workspace backend and selects the active one |
| `src/compositors/workspace_poll_source.h` | in full | Hands the event socket to the main loop |
| `src/compositors/compositor_event_subscriptions.h`, `.cpp` | in full | Plugin event streams; the only reconnect backoff in the reference |
| `src/compositors/hyprland/hyprland_runtime.h`, `.cpp` | in full | Socket paths, request socket, event socket, line splitting |
| `src/compositors/hyprland/hyprland_event_handler.h`, `.cpp` | in full | Base class for objects that receive socket2 events |
| `src/compositors/hyprland/hyprland_workspace_backend.h`, `.cpp` | in full (1331 lines) | Workspace and window model, all workspace events, switch and focus actions |
| `src/compositors/hyprland/hyprland_output_backend.h`, `.cpp` | in full | Focused monitor, DPMS state, DPMS on/off, focus monitor, move window to monitor |
| `src/compositors/hyprland/hyprland_toplevel_mapping.h`, `.cpp` | in full | `hyprland-toplevel-mapping-v1` client: Wayland toplevel handle to window address |
| `src/compositors/hyprland/hyprland_window_id.h`, `.cpp` | in full | Window address formatting and parsing |
| `src/compositors/hyprland/hyprland_keyboard_backend.h`, `.cpp` | in full | Keyboard layout (dropped, §11.4) |
| `src/compositors/ext_workspace/ext_workspace_output_backend.cpp` | in full | Generic output power: runs `wlr-randr` |
| `src/shell/wayland/wayland_toplevels.h`, `.cpp` | in full | `wlr-foreign-toplevel-management` client; the active window |
| `src/shell/wayland/foreign_toplevels.h`, `.cpp` | in full | Wrapper that binds the wlr and ext toplevel globals |
| `src/shell/wayland/wayland_protocol_policy.h` | in full | Which compositors get `ext-foreign-toplevel-list` bound |
| `src/shell/wayland/compositor_globals.cpp` | lines 20 to 104 | Binding of ext-workspace and the Hyprland mapping global |
| `src/shell/wayland/output_management_globals.h` | in full (header only) | Read-only `wlr-output-management` client |
| `src/app/main_loop.cpp` | lines 395 to 524 | The `poll()` loop |
| `src/app/application_ipc.cpp` | lines 356 to 415, 745 to 794 | `dpms-on`, `dpms-off`, `workspace-switch`, `setOutputPower` |
| `src/shell/bar/bar.cpp` | lines 52 to 129 | Smart auto-hide: "does the active workspace have windows" |
| `src/shell/bar/widgets/active_window_widget.cpp` | lines 150 to 229 | What the widget reads from the platform |
| `src/shell/bar/widgets/workspaces_widget.cpp` | lines 120 to 249, 1474 to 1491, 1544 to 1555 | Click handler, label, focused style |
| `src/shell/bar/widget_gesture_defaults.cpp` | lines 20 to 139 | Default click and scroll actions per widget |
| `src/shell/session/session_action_runner.cpp` | lines 240 to 279 | Log out calls `requestSessionExit()` |
| `src/config/config_types.cpp` | lines 236 to 249 | The `screen_off` idle action and its resume action |
| `src/system/window_state.h`, `src/system/process.h` | in full; declarations only | `WindowMinimizeState`; process helpers |
| `lib/util/string_utils.h` | lines 39 to 60, 253 to 262 | `windowTitleSingleLine`, `containsInsensitive` |
| `lib/wayland/wayland_connection.h`, `.cpp` | `WaylandOutput`; lines 118 to 195 | Where an output's connector name comes from |
| `protocols/hyprland-toplevel-mapping-v1.xml`, `protocols/wlr-foreign-toplevel-management-unstable-v1.xml` | in full | Requests and events of the two protocols |
| `tests/hyprland_workspace_backend_test.cpp` | in full | Sample JSON for the three workspace schemas, expected ordering |
| `docs/user/compositor-settings/hyprland.mdx` | in full | User setup: Lua config, persistent workspaces, layer rules |
| `docs/user/templates/official/gtk-qt.mdx`, `docs/user/plugins/development/runtime-api.mdx` | lines 99 to 114; 456 to 460 | The only places that name Hyprland versions or the `/tmp/hypr` fallback |

**Not read:** the `niri/`, `mango/`, `sway/`, `dwl/`, `kde/`, `labwc/`, `umbriel/` backends, `ext_workspace/ext_workspace_backend.*`, `workspace_alert_service.*`, `keyboard_backend.h`, `ext_foreign_toplevels.*`, `src/system/process.cpp`, `lock_screen.cpp`, and the taskbar, dock and window switcher, which are the users of window ids and of the toplevel mapping.

**Searches** over the whole of `src/`, which the NOT FOUND statements rest on:

- `j/`, `[[BATCH]]`, `"dispatch `, `hyprctl`, `.socket`: gives the complete list of requests in §4.
- `fullscreen`, `maximize`, `maximise`, `killactive`, `closewindow`, `killwindow` (case-insensitive) and `zwlr_foreign_toplevel_handle_v1_(set_|unset_|close|activate)`: no maximise or fullscreen action exists.
- `refresh rate`, `refreshRate`, `zwlr_output_manager`, `output_management`, `keyword monitor`: no mode list and no way to set a refresh rate exists.
- `seedLayoutFromDevices`, and `refresh(` on the Hyprland runtime: both are defined and never called.

## 1. Detection

`compositors::detect()` runs once per process and caches the result in a function-local static (`compositor_detect.cpp:80-83`). "Set" below means the pointer is non-null **and** the first character is not NUL (`compositor_detect.cpp:30`).

**Step 1: variables set by the compositor**, in this order; the first one that is set wins (`compositor_detect.cpp:29-47`).

| Order | Variable | Kind | Line | Shelly backend |
|---|---|---|---|---|
| 1 | `UMBRIEL_SOCKET` | Umbriel | 30-32 | generic |
| 2 | `LABWC_PID` | Labwc | 33-35 | generic |
| 3 | `NIRI_SOCKET` | Niri | 36-38 | niri |
| 4 | `HYPRLAND_INSTANCE_SIGNATURE` | Hyprland | 39-41 | hyprland |
| 5 | `SWAYSOCK` | Sway | 42-44 | generic |
| 6 | `MANGO_INSTANCE_SIGNATURE` | Mango | 45-47 | mango |

**Step 2: the desktop hint.** The non-empty values of `XDG_CURRENT_DESKTOP`, `XDG_SESSION_DESKTOP` and `DESKTOP_SESSION`, in that order, are joined with `:` (`compositor_detect.cpp:12-26`). The hint is searched for these substrings, case-insensitively (both sides lower-cased, `string_utils.h:253-262`), in this order (`compositor_detect.cpp:50-75`):

| Order | Substring | Kind | Line | Shelly backend |
|---|---|---|---|---|
| 1 | `umbriel` | Umbriel | 51 | generic |
| 2 | `niri` | Niri | 54 | niri |
| 3 | `hypr` | Hyprland | 57 | hyprland |
| 4 | `sway` | Sway | 60 | generic |
| 5 | `mango` | Mango | 63 | mango |
| 6 | `dwl` | Dwl | 66 | generic |
| 7 | `labwc` | Labwc | 69 | generic |
| 8 | `kde` or `plasma` | Kde | 72 | generic |
| — | nothing matched | Unknown | 75 | generic |

The enum is `Unknown = 0, Niri, Hyprland, Sway, Mango, Labwc, Dwl, Kde, Umbriel` (`compositor_detect.h:8-18`). Stable lower-case ids are `niri`, `hyprland`, `sway`, `mango`, `dwl`, `labwc`, `kde`, `umbriel`, `unknown` (`compositor_detect.cpp:109-131`).

**What the kind selects in the reference:**

- **Workspace source** (`wayland_workspaces.cpp:106-187`). Every backend object is created on every compositor (`wayland_workspaces.cpp:23-63`); one becomes active.
  - Hyprland: the Hyprland IPC backend, when its event socket connects (`:135-140`). Otherwise the fallback chain.
  - Mango: the Mango socket backend (`:141-146`). Otherwise a warning and the fallback chain without Mango and dwl; if that fails too, no backend (`:146-151`).
  - Niri and Unknown: straight to the fallback chain (`:177-182`). Niri also gets a second, "metadata" backend over its own IPC (`compositor_platform.cpp:415-416`).
  - Fallback chain, first that is available: ext-workspace, Hyprland IPC, Mango IPC, dwl-ipc, sway IPC; else none (`wayland_workspaces.cpp:110-132`, `:182-186`).
- **Output power** (`compositor_platform.cpp:349-389`): Hyprland, niri, sway, Mango and Umbriel use their own IPC. Dwl, Labwc, Kde and Unknown run `wlr-randr --on` or `wlr-randr --off`, synchronously with a 500 ms limit (`ext_workspace_output_backend.cpp:9-11`).
- **Focused output** (`compositor_platform.cpp:391-410`): Hyprland, niri, sway and Umbriel have a backend. Mango and dwl answer from their workspace IPC (`:775-784`). Unknown has none.
- **Log out**: §7.6.

**Shelly:** keep the order of both tables in full and map the kinds Shelly has no backend for to `generic`, as in the last column. Dropping the rows instead would change the answer in mixed environments: with `LABWC_PID` and a stale `NIRI_SOCKET` both set, the reference says labwc.

## 2. The backend interface in the reference

The reference has no single `CompositorBackend`. It has layers, and Shelly's interface has to be assembled from them:

| Layer | Where | Role |
|---|---|---|
| `CompositorPlatform` | `compositor_platform.h:60-278` | The facade. Widgets and services call only this. |
| `WaylandWorkspaces` | `wayland_workspaces.h:20-86` | Owns all `WorkspaceBackend`s, forwards to the active one. |
| `WorkspaceBackend` | `workspace_backend.h:61-106` | Per-compositor workspace list, window list, switch, focus. |
| `compositors::WorkspaceMetadataBackend` | `workspace_backend.h:142-185` | Optional second source: niri, Umbriel, labwc. **None for Hyprland** (`compositor_platform.cpp:419-425`). Carries overview state. |
| `FocusedOutputBackend`, `OutputPowerBackend` | `compositor_platform.cpp:55-68` | Private to the `.cpp`. |
| `OutputLifecycleObserver` | `output_backend.h:5-10` | The whole of `output_backend.h`: `onOutputAdded(wl_output*)`, `onOutputRemoved(wl_output*)`. There is no output interface with modes. |
| `HyprlandRuntime`, `HyprlandEventHandler` | `hyprland_runtime.h:18-51`, `hyprland_event_handler.h:9-20` | Sockets, and fan-out of events to the three Hyprland backends. |
| `ForeignToplevels`, `WaylandToplevels` | `foreign_toplevels.h:22-67`, `wayland_toplevels.h:65-157` | The active window, from a Wayland protocol (§9). |

### 2.1 Data structures

**`Workspace`** (`workspace_backend.h:19-27`). There is no output field and no "focused" field; see §6.4.

| Field | Type | Meaning | Hyprland backend |
|---|---|---|---|
| `id` | `std::string` | Opaque key, passed back to `activate()` | The identity key of §6.2 (`hyprland_workspace_backend.cpp:1315`) |
| `name` | `std::string` | Display name | `name` from `j/workspaces`; may be empty for a persistent rule |
| `coordinates` | `std::vector<std::uint32_t>` | Position, for ordering | One element: `number - 1` for a numbered workspace, else the ordinal of §6.7 (`:1312-1317`) |
| `index` | `std::uint32_t`, default 0 | 1-based index on backends that have one | Never set; stays 0 (`:1314-1321`) |
| `active` | `bool` | Shown on its monitor | §6.4 |
| `urgent` | `bool` | Has an urgent window | §8 |
| `occupied` | `bool` | Has at least one window | §6.5 |

**`WorkspaceWindow`** (`workspace_backend.h:29-38`), the element of the window list:

| Field | Type | Meaning on Hyprland |
|---|---|---|
| `windowId` | `std::string` | Window address as lower-case hex **without** `0x` (`hyprland_workspace_backend.cpp:173`, `hyprland_window_id.cpp:8`) |
| `workspaceKey` | `std::string` | The workspace key; for a legacy workspace with a negative id, its **name** instead (`:174`, `:1324-1331`) |
| `appId` | `std::string` | `class`, else `initialClass` (§4.5) |
| `title` | `std::string` | `title`, made single-line |
| `x`, `y` | `std::int32_t` | `at[0]`, `at[1]` |
| `outputName` | `std::string` | Always empty (`:179`) |
| `minimizeState` | `std::optional<WindowMinimizeState>` | Never set. `WindowMinimizeState` is `{bool minimized; bool minimizable;}` (`window_state.h:5-10`) |

`WorkspaceWindowAssignment` (`workspace_backend.h:40-48`) is the same without `outputName`; it is what the facade returns (`compositor_platform.cpp:1589-1604`).

**`ActiveToplevel`** (`wayland_toplevels.h:33-38`), the active window:

| Field | Type | Meaning |
|---|---|---|
| `title` | `std::string` | Title, single-line |
| `appId` | `std::string` | The protocol's `app_id` |
| `identifier` | `std::string` | `appId + ":" + title` (`wayland_toplevels.cpp:115`); only for change detection |
| `handle` | `zwlr_foreign_toplevel_handle_v1*` | Used to close or activate it |

`ToplevelInfo` (`wayland_toplevels.h:40-53`: `title`, `appId`, `identifier`, `order`, `handle`, `extHandle`, `outputAnnounced`, `exactIdentity`, `minimizeState`) and `WlrToplevelSnapshot` (`:55-63`) serve the taskbar and dock; Shelly does not need them.

**Private state of the Hyprland backend** (`hyprland_workspace_backend.h:77-103`, `:135-143`):

| Struct | Fields |
|---|---|
| `WorkspaceIdentity` | `key`, `selector`, `address` (strings); `kind` (`Numbered`, `Named`, `Special`); `number` (`optional<uint32_t>`); `legacyId` (`optional<int>`) |
| `WorkspaceState` | `identity`; `name`; `monitor` (connector name); `active`, `urgent`, `occupied`; `ordinal` (`size_t`) |
| `ToplevelState` | `workspaceKey`; `appId`; `title`; `urgent`; `x`, `y` |
| Members | `m_workspaces` (vector); `m_toplevels` (map from `uint64_t` address); `m_activeWorkspaceByMonitor` and `m_openSpecialWorkspaceByMonitor` (monitor name to workspace key); `m_focusedWindowId`; `m_nextOrdinal`; `m_ipcSchema` |

### 2.2 `WorkspaceBackend` (`workspace_backend.h:61-106`)

| Method | Returns | Meaning | Hyprland |
|---|---|---|---|
| `backendName() const` | `const char*` | Name for logs | `"hyprland-ipc"` (`hyprland_workspace_backend.h:32`) |
| `isAvailable() const noexcept` | `bool` | Usable now | Event socket is connected (`hyprland_workspace_backend.cpp:39`, `hyprland_runtime.cpp:53`) |
| `setChangeCallback(std::function<void()>)` | — | Called after any state change | `:41` |
| `activate(const std::string& id)` | — | Switch to workspace | §7.1 |
| `activateForOutput(wl_output*, const std::string& id)`, `activateForOutput(wl_output*, const Workspace&)` | — | Switch, on a given output | Output ignored; both call `activate(id)` (`:63-67`) |
| `all() const` | `std::vector<Workspace>` | Every workspace, sorted | Without special workspaces (`:69-86`) |
| `forOutput(wl_output*) const` | `std::vector<Workspace>` | Workspaces of one output, sorted | `monitor == connector name`, without special; empty when the name cannot be resolved (`:88-109`) |
| `appIdsByWorkspace(wl_output*) const` | map from workspace key to app ids | For workspace icons | `:111-144` |
| `workspaceWindows(wl_output*) const` | `std::vector<WorkspaceWindow>` | Window list; `nullptr` means all outputs | Sorted by workspace key, x, y, window id (`:146-196`) |
| `openOverlayWorkspaceKeys(wl_output*) const` | `std::vector<std::string>` | Overlay workspaces open on the output | Open special workspaces (`:199-216`) |
| `focusWindow(const std::string& windowId)` | — | Focus a window by id | §7.4 |
| `taskbarAssignmentMode()`, `assignTaskbarWindows(...)`, `focusedExtToplevelIdentifier()`, `publishesExtToplevelIdentity()` | — | Taskbar and capture helpers | Not overridden |
| `cleanup()` | — | Drop the connection | Calls the runtime's `cleanup()` (`:253`) |
| `pollFd() const noexcept` | `int` | Descriptor for the main loop, or -1 | The event socket (`:255`) |
| `pollEvents() const noexcept` | `short` | Default `POLLIN`, `POLLHUP` and `POLLERR` | Not overridden |
| `pollTimeoutMs() const noexcept` | `int` | Timed wake-up; default -1 (none) | Not overridden |
| `dispatchPoll(short revents)` | — | Descriptor is ready | `:257` |

Mix-ins: `WorkspaceOutputNameResolver::setOutputNameResolver(std::function<std::string(wl_output*)>)` (`workspace_backend.h:126-132`) and `WorkspaceSocketConnector::connectSocket()` returning `bool` (`:134-138`). Public extras on the Hyprland class: `focusedWindowId()`, `syncFromCompositor()`, `reconcileFromCompositor()` (`hyprland_workspace_backend.h:43-51`).

### 2.3 `WorkspaceMetadataBackend` (`workspace_backend.h:142-185`)

Not implemented for Hyprland, so on Hyprland the facade's `tracksOverviewState()` and `hasOverviewState()` are false (`compositor_platform.cpp:1870-1876`). Trap: the base `isOverviewOpen()` returns **true** (`workspace_backend.h:183`), and so does the facade when there is no state (`compositor_platform.cpp:1878-1883`). Callers test `hasOverviewState()` first (`bar.cpp:125`). Its other virtuals (`apply`, `workspaceKeys`, `workspaceWindows`, `focusedWindowId`, `focusWindowById`, `closeWindowById`, `windowMinimizeState`, `minimizeWindowById`) belong in the niri parity file.

### 2.4 `FocusedOutputBackend` and `OutputPowerBackend` (`compositor_platform.cpp:55-68`)

| Method | Returns | Hyprland |
|---|---|---|
| `focusedOutputName() const` | `std::optional<std::string>` | `hyprland_output_backend.cpp:49-66` |
| `outputPowerStates() const` | `std::unordered_map<std::string, bool>`, monitor name to "is on" | `:91-112` |
| `setOutputPowerChangeCallback(cb)` | — | No-op: the Hyprland backend has no such method (`compositor_platform.cpp:274-278`) |
| `OutputPowerBackend::setOutputPower(WaylandConnection&, bool on) const` | `bool` | `hyprland_output_backend.cpp:116-124` |
| `OutputPowerBackend::isPerOutputTargeted() const noexcept` | `bool` | false; true only for Mango (`compositor_platform.cpp:369-375`) |

### 2.5 The facade, mapped onto `ARCH-11`

In this table `.h` and `.cpp` stand for `compositor_platform.h` and `compositor_platform.cpp`.

| `ARCH-11` capability | Facade method | Lines |
|---|---|---|
| Workspaces | `workspaces()`, `workspaces(wl_output*)` | `compositor_platform.h:176-177`; `.cpp:1439-1467` |
| Change notification | `setWorkspaceChangeCallback(cb)`: fires only when a snapshot of workspaces, window assignments and focused window id differs from the last one | `.h:168`; `.cpp:1342-1366`, `:1960-2038` |
| Switch to workspace | `activateWorkspace(id)`, `(wl_output*, id)`, `(wl_output*, const Workspace&)` | `.h:170-172`; `.cpp:1375-1391` |
| Active window | `activeToplevel()`, `activeToplevelOutput()`, `setToplevelChangeCallback(cb)` | `.h:116-117`, `:149`; `.cpp:847-915`, `:1166-1168` |
| Close a window | `closeToplevel(zwlr_foreign_toplevel_handle_v1*)` | `.h:137`; `.cpp:1146` |
| Toggle maximize | **NOT FOUND** (§7.2) | — |
| Focus a window | `focusCompositorWindow(windowId, warpPointer)` | `.h:139`; `.cpp:1646-1665` |
| Windows per workspace | `workspaceWindowAssignments(wl_output*)` | `.h:180`; `.cpp:1572-1605` |
| Focused output | `focusedInteractiveOutput()`, `preferredInteractiveOutput()` | `.h:101-104`; `.cpp:769-834` |
| Output list | `outputs()`: `std::vector<WaylandOutput>` built from `wl_output`, not from compositor IPC | `.h:81`; `wayland_connection.h:40-67` |
| Modes, refresh rate | **NOT FOUND** (§7.7) | — |
| Output power | `setOutputPower(bool)`, `shouldSuppressLockTransition()` | `.h:209-211`; `.cpp:1821-1862` |
| Log out | `requestSessionExit()` | `.h:208`; `.cpp:1771-1819` |
| Overview state | `tracksOverviewState()`, `hasOverviewState()`, `isOverviewOpen()`, `closeOverview()` | `.h:214-218`; `.cpp:1870-1896` |

**Output names.** The backend is given a resolver from `wl_output*` to connector name (`compositor_platform.cpp:634`, `:1948-1958`). The connector name is the string of the `wl_output.name` event (`wayland_connection.cpp:122-130`); the xdg-output name is ignored (`:184`). Hyprland's `monitor` and `name` strings are compared to it with `==`. In the other direction a Hyprland monitor name becomes a `wl_output` when it equals the connector name **or** the output's description (`compositor_platform.cpp:1933-1946`).

## 3. Sockets

### 3.1 Paths

`hyprland_runtime.cpp:250-277`:

1. `HYPRLAND_INSTANCE_SIGNATURE` unset or empty: no paths; the backend is unavailable (`:252-255`).
2. If `XDG_RUNTIME_DIR` is set and non-empty: directory = `$XDG_RUNTIME_DIR/hypr/<signature>` (`:257-261`).
3. If that is not an existing directory, or `XDG_RUNTIME_DIR` was not set: directory = `/tmp/hypr/<signature>` (`:263-266`). The user documentation calls this the location "on older releases" (`runtime-api.mdx:460`).
4. If that is not a directory either: no paths (`:268-271`).
5. Request socket = directory + `/.socket.sock`. Event socket = directory + `/.socket2.sock` (`:273-276`).

The test is for the **directory**; the socket files are not checked. Paths are resolved once, when the runtime is constructed (`:49-52`, `:244-248`). `refresh()` would resolve them again (`:237-242`) but nothing calls it. A path of `sizeof(sun_path)` bytes or more is refused (`:88-92`, `:152-156`).

### 3.2 Event socket (socket2)

Connect, `hyprland_runtime.cpp:73-108`:

- Fails at once when the event path is empty (`:74-76`).
- Calls `cleanup()` first (`:78`), which wipes all handler state (below).
- `socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0)`, then a **blocking** `connect()`, then `O_NONBLOCK` is set (`:80-104`).
- Nothing is ever written to this socket.
- The workspace backend follows a successful connect with a full snapshot (`hyprland_workspace_backend.cpp:31-37`, §4.7).

Read, `hyprland_runtime.cpp:308-350`: `recv` with `MSG_DONTWAIT` into a 4096-byte stack buffer, in a loop until `EAGAIN`; bytes are appended to a `std::vector<char>` with **no size limit**; the buffer is cut at each `\n`; empty lines are skipped. `EINTR` is retried.

Disconnect, two paths that differ:

| Trigger | What happens | Lines |
|---|---|---|
| The poll reports `POLLERR`, `POLLHUP` or `POLLNVAL` | Warning, `cleanup()`, then `notifyChanged()` on every handler | `hyprland_runtime.cpp:110-121` |
| `recv` returns 0, or fails with another error | `cleanup()` only; **no change notification** | `:320-333` |

`cleanup()` closes the descriptor, clears the read buffer and calls `notifyCleanup()` on every handler (`:127-136`). What that clears:

- Workspace backend: workspaces, windows, active workspace per monitor, open special workspace per monitor, focused window id, the ordinal counter, and the detected schema (back to `Unknown`) (`hyprland_workspace_backend.cpp:243-251`).
- Output backend: the cached focused output (`hyprland_output_backend.cpp:86-89`).
- Keyboard backend: its layout names (`hyprland_keyboard_backend.cpp:39-42`).

Not cleared: the socket paths and the cached answer to "is the config Lua" (§4.1).

### 3.3 Reconnect

**There is no reconnect timer, interval or backoff for this socket.** After `cleanup()` the descriptor is -1 (`hyprland_runtime.h:34`) and the backend asks for no timed wake-up (`workspace_backend.h:104`), so the main loop never comes back to it.

The only reconnect is lazy. `ensureSnapshotFresh()` (`hyprland_workspace_backend.cpp:281-300`) runs at the top of `appIdsByWorkspace`, `workspaceWindows` and `openOverlayWorkspaceKeys` (`:113`, `:147`, `:200`) and begins with "if not connected, try `connectSocket()`; if that fails, return". So an attempt is made whenever anything asks for the window list; `all()` and `forOutput()` never trigger one. On the `POLLHUP` path the change notification makes the facade rebuild its snapshot, which asks for the window list, so one attempt follows the disconnect immediately (`compositor_platform.cpp:1346-1348`, `:1585-1587`).

`ensureSnapshotFresh()` has a second effect: while connected, an **empty** window map causes a `j/clients` request on every call, and an empty workspace list a `j/workspaces` request (`hyprland_workspace_backend.cpp:287-295`). With no windows open, every query of the window list is a blocking request.

The reference does have a real reconnect policy, but only for plugin event streams, which are separate connections to the same `.socket2.sock` (`compositor_event_subscriptions.cpp:175-186`): first retry after 1 s, doubling, capped at 30 s (`:24-25`, `:265-268`); back to 1 s once a message has arrived on the new connection (`:393-397`); a line buffer above 1 MiB forces a reconnect (`:26`, `:279-283`).

**Shelly:** `ARCH-13` needs a timer the reference does not have. The plugin stream's numbers (1 s, doubling, 30 s cap, reset on first event, 1 MiB line cap) are the only ones in the reference and are proposed here; see §11.6.

### 3.4 Request socket

One new connection per command, `hyprland_runtime.cpp:138-222`:

1. Returns nothing when the request path or the command is empty (`:140-142`).
2. `socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)` (`:144`).
3. One deadline of **500 ms** from here covers connect, write and read together (`kRequestTimeout`, `:24`, `:159`).
4. `connect()`; on `EINPROGRESS` wait for `POLLOUT` until the deadline, then check `SO_ERROR` (`:160-173`).
5. Write the command bytes exactly as given: **no newline, no NUL terminator**. `send` with `MSG_NOSIGNAL`, waiting for `POLLOUT` before each call (`:175-192`).
6. `shutdown(fd, SHUT_WR)` (`:194`).
7. Read until `recv` returns 0, 4096 bytes at a time, waiting for `POLLIN` before each call; a `POLLHUP` counts as readable (`:39`, `:196-218`).
8. Close. The whole reply is returned as one string. Any error or the deadline gives "no reply", logged at debug level. There is no retry.

`requestJson()` parses the reply; an empty reply or a parse error gives "no reply", with a warning (`:224-235`).

A request needs only the request socket. But `activate()`, `focusedOutputName()`, `focusOutput()` and `moveWindowToOutput()` first check that the **event** socket is connected (`hyprland_workspace_backend.cpp:44`, `hyprland_output_backend.cpp:51`, `:127`, `:144`); `focusWindow()`, `setOutputPower()` and log out do not.

## 4. Requests

This is the complete list. `[[BATCH]]` is **not used**, and no `hyprctl` process is ever started.

| Request | Sent when | Reply |
|---|---|---|
| `j/status` | §4.1 | JSON object |
| `j/workspaces` | §4.7 | JSON array, §4.2 |
| `j/workspacerules` | Straight after every `j/workspaces` that parsed (`hyprland_workspace_backend.cpp:376`) | JSON array, §4.3 |
| `j/monitors` | §4.7; and for the focused output and DPMS state | JSON array, §4.4 |
| `j/clients` | §4.7 | JSON array, §4.5 |
| `j/devices` | Never: its only caller is dead code (`hyprland_keyboard_backend.cpp:46-68`) | — |
| `switchxkblayout all next` | Keyboard layout cycle (`hyprland_keyboard_backend.cpp:14`); dropped | Any reply is success |
| `dispatch …` | §7 | §7 |

### 4.1 `j/status`

Sent once from the runtime's constructor (`hyprland_runtime.cpp:49-52`), and again from `configIsLua()` for as long as no answer has been received (`:55-61`). The reply is parsed without exceptions; the config is "Lua" exactly when the reply is an object whose string field `configProvider` equals `"lua"` (`:286-287`). Any other reply, including one that is not JSON, means "not Lua". No reply leaves the answer unknown, treated as "not Lua" for that call (`:60`, `:279-285`). Once answered it is never asked again: not on reconnect, not on `configreloaded`.

| Field | Type | Use |
|---|---|---|
| `configProvider` | string | `"lua"` selects the Lua dispatch syntax of §7 |

### 4.2 `j/workspaces`

| Field | Type | Use |
|---|---|---|
| `id` | integer | Identity, by schema (§6.1) |
| `address` | string | Identity, by schema |
| `type` | string | Identity, by schema: `numbered`, `named`, `normal`, `special` |
| `name` | string | Display name (`hyprland_workspace_backend.cpp:351-353`); also the identity of a legacy named workspace |
| `monitor` | string | Connector name of the output it is on (`:354-356`) |

Nothing else is read. In particular the window count is **not** taken from this reply (§6.5).

### 4.3 `j/workspacerules`

An entry is skipped unless it is an object (`hyprland_workspace_backend.cpp:379`).

| Field | Type | Default | Use |
|---|---|---|---|
| `enabled` | bool | true | false: skip the rule (`:379`) |
| `workspaceString` | string | `""` | Which workspace. Accepted: a positive integer, or `name:<x>` with a non-empty `<x>`. Everything else (selectors such as `r[1-5]`, `special:…`) is skipped (`:383-398`) |
| `defaultName` | string | `""` | Display name, §6.3 (`:422-430`) |
| `persistent` | bool | false | true: the workspace is listed even when it does not exist (`:432-435`) |
| `monitor` | string | `""` | Output of a persistent workspace that does not exist yet (`:442`) |

### 4.4 `j/monitors`

Workspace backend, `hyprland_workspace_backend.cpp:488-530`. An entry without a non-empty `name` is skipped.

| Field | Type | Use |
|---|---|---|
| `name` | string | Monitor name; the map key |
| `activeWorkspace` | object | Parsed as a workspace identity (§6.2); gives the active workspace of this monitor. A malformed one aborts the refresh and keeps the old maps (`:508-516`) |
| `specialWorkspace` | object | Parsed as an identity; recorded only when its kind is Special. Absent, or not special, means none is open (`:518-525`) |

Output backend:

| Field | Type | Use |
|---|---|---|
| `focused` | bool | The first entry with `focused` true and a non-empty trimmed `name` is the focused monitor (`hyprland_output_backend.cpp:15-42`) |
| `name` | string | Monitor name |
| `dpmsStatus` | bool | true: the monitor is powered on. Entries without a boolean are left out (`:91-112`) |

The focused monitor is fetched once on first use and then kept current by events (§5). The DPMS state is fetched on **every** call of `outputPowerStates()`.

### 4.5 `j/clients`

`hyprland_workspace_backend.cpp:532-608`. A non-object entry, or one without a parsable address, is skipped. No entry is filtered out on any other field: `mapped`, `hidden`, `floating` and `pinned` are not looked at.

| Field | Type | Use |
|---|---|---|
| `address` | string, hex with or without `0x`; or an unsigned number | The window's identity, a `uint64_t` (`:550-562`) |
| `workspace` | object | Parsed as an identity; its key is the window's workspace. Absent: key `"-1"` in the legacy schema, `""` otherwise. A malformed one aborts the whole refresh and keeps the old window map (`:565-574`) |
| `class` | string | App id (`:575`) |
| `initialClass` | string | App id when `class` is empty (`:576-578`) |
| `title` | string | Title, through `windowTitleSingleLine` (§5.3) (`:579`) |
| `at` | array of at least 2 integers | x and y (`:580-583`) |
| `urgent` | bool, optional | Urgent flag; when absent, the flag the window already had is kept (`:585-596`) |
| `focused` | bool, optional | true: this is the focused window. When no entry has it, the previous focused window id is kept (`:543`, `:601-603`) |

The reference trusts the types of `class`, `initialClass`, `title` and the elements of `at`: a wrong type throws inside the JSON library and is not caught here.

### 4.6 Sample replies

Abridged from what the reference's test feeds its backend (`hyprland_workspace_backend_test.cpp:34-39`, `:99-106`, `:151-158`, `:51-57`): `j/workspaces` in the legacy, typed and normal schemas, then a legacy `j/monitors` with a special workspace open.

```json
[{"id": -1338, "name": "Grave", "monitor": "WAYLAND-1"},
 {"id": 8, "name": "8", "monitor": "WAYLAND-1"},
 {"id": -99, "name": "special:special", "monitor": "WAYLAND-1"}]

[{"address": "8", "type": "named", "name": "Named Eight", "monitor": "WAYLAND-1"},
 {"address": "8", "type": "numbered", "name": "Eight", "monitor": "WAYLAND-1"},
 {"address": "special:scratch", "type": "special", "name": "Scratch", "monitor": "WAYLAND-1"}]

[{"address": "8", "type": "normal", "name": "Named Eight", "monitor": "WAYLAND-1"},
 {"address": "8", "id": 8, "type": "normal", "name": "Eight", "monitor": "WAYLAND-1"}]

[{"name": "WAYLAND-1",
  "activeWorkspace": {"id": 8, "name": "8"},
  "specialWorkspace": {"id": -99, "name": "special:special"}}]
```

### 4.7 When the snapshot requests are sent

"Full snapshot" is `refreshSnapshot()` (`hyprland_workspace_backend.cpp:259-267`): `j/workspaces` and `j/workspacerules`; if that was rejected (§6.1), stop with the old state untouched and no notification; otherwise `j/monitors`, `j/clients`, recompute flags, notify.

| Trigger | Requests | Lines |
|---|---|---|
| Event socket connected | Full snapshot | `:31-37` |
| A `wl_output` was added | Full snapshot | `wayland_workspaces.cpp:189-198` |
| The ext-workspace protocol reported a change | `j/workspaces` and `j/workspacerules`; only if the list changed, also `j/monitors` and `j/clients` | `wayland_workspaces.cpp:214-225`; `hyprland_workspace_backend.cpp:271-279` |
| Window list queried while empty | §3.3 | `hyprland_workspace_backend.cpp:281-300` |
| A socket2 event | §5.2 | |

The ext-workspace row is a workaround, marked `FIXME` in the source (`wayland_workspaces.cpp:215-217`, `hyprland_workspace_backend.h:49-50`): Hyprland emits no socket2 event when a workspace's id is changed (the source cites Hyprland discussion 15527), so the reference takes any change reported by its ext-workspace client as the cue to re-read the list. It binds `ext_workspace_manager_v1` whenever the global exists (`compositor_globals.cpp:25-37`) and, while the Hyprland backend is active, uses it for nothing but this trigger.

## 5. Events

### 5.1 Framing and arguments

Each line is `NAME>>DATA`. It is split at the **first** `>>`; a line without `>>` is dropped (`hyprland_runtime.cpp:294-302`). The event is then offered to every registered handler in turn: workspace backend, output backend, keyboard backend (`:303-305`).

Arguments are split by `parseEventArgs(data, count)` (`hyprland_workspace_backend.cpp:1257-1276`):

```cpp
std::size_t start = 0;
for (std::size_t i = 0; i + 1 < count; ++i) {     // at most count-1 splits
  const auto split = data.find(',', start);
  if (split == std::string_view::npos) break;
  args.push_back(data.substr(start, split - start));
  start = split + 1;
}
if (start <= data.size()) args.push_back(data.substr(start));   // the rest, commas included
while (args.size() < count) args.emplace_back();                // pad with empty strings
```

So **the last field keeps its commas**, and missing fields are empty. A window title, always the last field, may contain commas. A comma inside an earlier field (a workspace name, a class) shifts everything after it; the reference does not guard against that.

A window address in an event is hex, with or without `0x`; the whole field must parse (`:1212-1227`).

A "workspace selector" field is turned into an identity by `parseEventWorkspaceIdentity(selector, displayName)` (`:1142-1210`):

- Legacy schema: the selector must be an integer, possibly negative. If a known workspace has that key, its stored identity is used. Otherwise one is built: id 0 or above is Numbered; a negative id takes `displayName` as its name, and is Special when that is `special` or starts with `special:`, else Named.
- Other schemas: `name:<x>` with non-empty `<x>` is Named and the key is the whole selector; `special` or `special:<x>` is Special; anything else must be a positive integer and is Numbered.
- An empty selector, an unknown schema or a failed parse gives nothing, and the handler falls back to a full snapshot.

### 5.2 Events handled

Workspace backend, `hyprland_workspace_backend.cpp:693-949`. "Notify" is the change callback. "Recompute" is §6.4 to §6.5 and §8.

| Event | Payload, as parsed | State change | Requests | Lines |
|---|---|---|---|---|
| `configreloaded` | ignored | Full snapshot | all four | 695-698 |
| `activewindowv2` | `ADDRESS` (split as 3 fields, only the first used) | Address unparsable, empty or 0: clear the focused window id; notify only if it was set. Otherwise set it, refresh windows, recompute, notify | `j/clients`, unless cleared | 700-717 |
| `focusedmonv2` | `MONNAME,WORKSPACE` | Selector unparsable: full snapshot. Otherwise that monitor's active workspace becomes this one; urgency of the workspace's windows is cleared; recompute; notify. Ignored if either field is empty | none | 719-728, 951-959 |
| `workspacev2` | `WORKSPACE,NAME` | Selector unparsable: full snapshot. Otherwise re-read which workspace is active on each monitor; clear urgency of this workspace's windows; recompute; notify | `j/monitors` | 730-739, 961-966 |
| `activespecial`, `activespecialv2` | not parsed | Re-read monitors; recompute; notify | `j/monitors` | 741-749 |
| `createworkspacev2` | `WORKSPACE,NAME` | Selector unparsable or name empty: full snapshot. Otherwise add the workspace (no monitor yet, next ordinal) or rename the existing one; then re-read the list; recompute; notify | `j/workspaces`, `j/workspacerules` | 751-773 |
| `destroyworkspacev2` | `WORKSPACE,NAME` | Selector unparsable: full snapshot. Otherwise remove the workspace and every window on it; re-read monitors; recompute; notify | `j/monitors` | 775-796 |
| `renameworkspace` | `ID,NEWNAME` | Schema not legacy: full snapshot. Legacy: ignored if the id is not an integer or the name is empty; unknown id: re-read the list, recompute, notify; else set the name, recompute, notify | legacy: none, or `j/workspaces` and `j/workspacerules` | 798-824 |
| `changeworkspaceid` | `OLDID,NEWID` or `OLDID,NEWID,NAME` | **Speculative**: Hyprland does not send it yet (`FIXME`, 827-830). Both ids must be positive integers, else full snapshot. Rewrites the key in the workspace, the active map and the windows; any doubt gives a full snapshot | usually none | 826-840, 640-691 |
| `moveworkspacev2` | `WORKSPACE,NAME,MONNAME` | Selector unparsable: full snapshot. Workspace known and monitor non-empty: set its monitor, recompute, notify. Otherwise nothing | none | 842-857 |
| `openwindow` | `ADDRESS,WORKSPACENAME,CLASS,TITLE` | Ignored if the address is unparsable or the workspace name is empty. Re-read monitors. Legacy schema only: when a workspace with that **name** is known, insert the window with that class and title first. Then, in every case, re-read windows; recompute; notify | `j/monitors`, `j/clients` | 861-892 |
| `closewindow` | `ADDRESS` | Remove the window; re-read monitors; recompute; notify. The focused window id is not touched | `j/monitors` | 894-905 |
| `movewindowv2` | `ADDRESS,WORKSPACE,NAME` | Address or selector unparsable: re-read windows, recompute, notify. Otherwise move the window, re-read monitors and windows, recompute, notify | `j/clients`, usually `j/monitors` | 907-923 |
| `urgent` | `ADDRESS` | §8 | `j/clients` only for an unknown window | 925-948 |

The monitor snapshot is refreshed on window open, close and move because a special workspace can open or close on those without a `workspacev2` (comment, 859-860).

Output backend, `hyprland_output_backend.cpp:68-84`:

| Event | Payload | Effect |
|---|---|---|
| `focusedmonv2` | `MONNAME,WORKSPACE` | The focused monitor is the text before the first comma, trimmed. Empty: forget it, so the next query asks `j/monitors` |
| any name starting with `monitoradded` or `monitorremoved` | ignored | Forget the focused monitor; the next query asks `j/monitors` |

Keyboard backend (dropped): `activelayout` with payload `KEYBOARD,LAYOUT`, split at the first comma (`hyprland_keyboard_backend.cpp:70-90`).

### 5.3 Events not handled, and titles

No handler exists for the v1 names: `workspace`, `focusedmon`, `activewindow`, `createworkspace`, `destroyworkspace`, `moveworkspace`, `movewindow`. Nor for `fullscreen`, `windowtitle`, `windowtitlev2`, or anything else not in §5.2. They are read and discarded. Monitor hotplug reaches the workspace model through `wl_output` (§4.7), not through `monitoradded`.

Consequences:

- A title change produces no update of the IPC window list. Titles there are refreshed only when `j/clients` is next read. The bar's active-window title does not come from this list (§9), so it is unaffected.
- Titles are read from JSON, so commas, `>>` and newlines in them are harmless. `windowTitleSingleLine` (`string_utils.h:39-60`) turns every run of whitespace, newlines and tabs included, into one space and drops leading and trailing whitespace. The title field of `openwindow` is used only in the legacy schema, and only survives when the `j/clients` read that follows fails.

### 5.4 Debouncing and coalescing

None. Every event runs its requests synchronously, one after another, before the next line is looked at. The only reduction is at the facade, which compares snapshots and drops notifications that change nothing (`compositor_platform.cpp:1346-1358`).

## 6. Workspace model

### 6.1 Three reply schemas

Hyprland has changed how `j/workspaces` identifies a workspace. The reference supports three shapes and detects which one it is talking to (`hyprland_workspace_backend.h:57-63`).

| Schema | A workspace object has | Version note in the source |
|---|---|---|
| `LegacyId` | An integer `id`; **no** `address`; **no** `type` | "Hyprland v0.56.2 and older" (`hyprland_workspace_backend.h:59`) |
| `TypedIdentity` | String `address` and `type` in `numbered`, `named`, `special`; **no** `id` | NOT FOUND |
| `NormalIdentity` | String `address` and `type` in `normal`, `special`; a numbered one also has an integer `id` | NOT FOUND |

Detection, `detectIpcSchema` (`hyprland_workspace_backend.cpp:1002-1022`): for each schema in that order, test whether **every** object of the array parses under it. Exactly one schema must pass. None, or more than one, is a rejection. (An array holding only `special` objects passes both of the newer schemas and is therefore rejected.)

A refresh of the workspace list is **rejected**, leaving all state as it was, when (`:302-323`, `:343-347`): there is no reply or it is not an array; detection fails; the array is empty and no schema is known yet; the schema differs from the one already established on this connection; or any object fails to parse. The schema is forgotten only on disconnect.

### 6.2 Identity: id, key and selector

`parseJsonWorkspaceIdentity` (`hyprland_workspace_backend.cpp:1024-1136`) gives each workspace a **key** (what Shelly's workspace id should be; unique, also used to join windows and monitors to workspaces) and a **selector** (what is sent to the dispatcher).

| Schema | Condition | Kind | Key | Selector | Number |
|---|---|---|---|---|---|
| Legacy | `id` > 0 | Numbered | the id as decimal text | same | the id |
| Legacy | `id` = 0 | Numbered | `0` | `0` | none |
| Legacy | `id` < 0, `name` is `special` or starts with `special:` | Special | the id, for example `-99` | the name | none |
| Legacy | `id` < 0, any other `name` | Named | the id, for example `-1337` | `name:` + name; empty when the name is empty | none |
| Typed | `type` = `numbered`; `address` a positive integer | Numbered | the address | same | the address |
| Typed | `type` = `named` | Named | `name:` + address | same as key | none |
| Typed, Normal | `type` = `special` | Special | the address, for example `special:scratch` | same | none |
| Normal | `type` = `normal`, no `id` | Named | `name:` + address | same as key | none |
| Normal | `type` = `normal`, `id` a positive integer of at most 32 bits whose decimal text equals `address` | Numbered | the address | same | the id |

Anything else fails to parse: an empty `address`, a `numbered` address that is not a positive integer, an `id` on a typed or special object, an `id` that disagrees with the address.

The `name:` prefix on keys exists because a named workspace and a numbered one can share an address: `8` and `name:8` are different workspaces (`hyprland_workspace_backend_test.cpp:97-98`).

Legacy negative ids come in an order unrelated to the names (`hyprland_workspace_backend_test.cpp:32-33`) and "are not valid absolute dispatcher targets" (`hyprland_workspace_backend.cpp:52`); a legacy named workspace is therefore always addressed by `name:` + name.

- **Name**: the `name` field. For a numbered workspace that has a rule with a `defaultName`, the default name replaces a name that is empty or equal to the number (`hyprland_workspace_backend.cpp:423-430`). When the widget labels by name, it falls back to the id for an empty name (`workspaces_widget.cpp:1485-1487`).
- **Output**: the `monitor` field, updated by `moveworkspacev2`. A workspace created by `createworkspacev2` has no monitor until the list is re-read, which the same handler does.

### 6.3 Persistent workspaces

A rule with `persistent` true whose workspace is not in the reply is **added to the list** as an empty workspace (`hyprland_workspace_backend.cpp:432-453`), so that it shows while it does not exist (`hyprland.mdx:56-68` tells users to set this up).

| | Numbered rule | `name:<x>` rule |
|---|---|---|
| Key | the number | `name:<x>`; in the legacy schema `-1` |
| Selector | the number | `name:<x>` |
| Name | `defaultName`, possibly empty | `<x>`; in the newer schemas `defaultName` when it is set |
| Monitor | the rule's `monitor`, possibly empty | same |

A persistent workspace with an empty `monitor` appears in `all()` but in no output's list, and is never active.

### 6.4 Active per monitor, and focused

- `m_activeWorkspaceByMonitor` maps a monitor name to the key of the workspace it shows. It is filled from `activeWorkspace` in `j/monitors` and updated directly by `focusedmonv2`.
- `active` = the workspace has a monitor, and that monitor's entry equals its key (`hyprland_workspace_backend.cpp:625-630`). So **every monitor has one active workspace at the same time**; `active` does not mean "has input focus".
- The reference never stores a "globally focused" workspace. Where it matters, the UI derives it: the focused style applies to an active workspace when the bar's output is the focused output (`workspaces_widget.cpp:1548-1550`).
- The focused output is `preferredInteractiveOutput()` (`compositor_platform.cpp:769-834`), first hit wins: the Hyprland focused monitor (§4.4, §5.2), resolved to a `wl_output`; the output of the active toplevel (§9); the output of the surface with keyboard focus; the output the pointer was on within the last 1200 ms; the first ready output.

**Shelly:** `ARCH-11`'s "focused" is `active` on the focused monitor; `WS-14`'s "focused" state on a bar is that workspace, and an active workspace on another monitor is a separate case to decide (§11.6).

### 6.5 Occupied

Counted from the window map, not from the `windows` field of `j/workspaces`: a workspace is occupied when at least one window of `j/clients` has its key (`hyprland_workspace_backend.cpp:610-624`). Every window counts, whatever its state.

For `BAR-15` the reference asks a different question, "does the active workspace of this output have a window": it takes the active workspace of the output and looks for a window assignment whose key equals the workspace's id or name (`bar.cpp:77-122`); the bar stays visible when there is none.

### 6.6 Special workspaces

- Special workspaces (legacy: negative id and a name of `special` or `special:…`; otherwise `type` = `special`) are **left out** of `all()` and `forOutput()` (`hyprland_workspace_backend.cpp:73`, `:96`).
- Hyprland keeps the regular workspace `active` while a special one covers the monitor (comment, `:198`); the reference does not change that.
- Which special workspace is open is known only from `specialWorkspace` in `j/monitors`, per monitor. It is exposed through `openOverlayWorkspaceKeys()` and used by the window switcher only (`window_switcher.cpp:432`).
- Windows on a special workspace stay in the window list, under the special workspace's key (legacy: its name).
- Toggling a special workspace that already has windows moves no window; `activespecial` and `activespecialv2` are the only signal, hence the monitor re-read (comment, `:742-744`).

Other negative ids: in the legacy schema every negative id that is not special is a named workspace. `activate()` refuses an id that parses as a negative integer and is not a known key (`:51-53`).

### 6.7 Sorting

Each workspace gets an **ordinal** when first seen, from a counter that only grows and is reset on disconnect; it survives list refreshes (`hyprland_workspace_backend.cpp:325-338`, `:358-363`). In the legacy schema the ordinal of a negative-id workspace is remembered under `name:` + name, not under its id.

Order, `workspaceOrderLess` (`:1283-1309`):

1. If both have a legacy id: ascending by that id. Named workspaces (negative) therefore come first, most negative first, then the numbered ones.
2. Otherwise by kind: Named, then Numbered, then Special.
3. Two Named: **higher ordinal first** (newest first), then by key.
4. Two Numbered: ascending by number, then by key.

The test expects `name:alpha, name:8, 2, 8, 10` for the newer schemas and `-1338, -1337, 8` for the legacy one (`hyprland_workspace_backend_test.cpp:469`, `:397`).

## 7. Actions

Two dispatch syntaxes exist; the choice is `configIsLua()` (§4.1). "hyprlang" is the classic config.

### 7.1 Switch to a workspace

`activate(id)`, `hyprland_workspace_backend.cpp:43-61`:

1. Do nothing if `id` is empty or the event socket is not connected.
2. If a workspace with key `id` is known, the target is its **selector** (§6.2).
3. Otherwise, if `id` parses as a negative integer: do nothing.
4. Otherwise the target is `id` itself, unchanged.
5. Send, and ignore the reply.

| Case | hyprlang | Lua |
|---|---|---|
| Numbered, known or not (an empty or not yet existing workspace 7) | `dispatch workspace 7` | `dispatch hl.dsp.focus({workspace = "7"})` |
| Named `web` | `dispatch workspace name:web` | `dispatch hl.dsp.focus({workspace = "name:web"})` |

There is no separate "create" step: an id that is not known is sent as it is. The output argument of the facade is not used on Hyprland.

Scrolling over the widget runs the reference's `workspace-switch prev` / `next` (`widget_gesture_defaults.cpp:77-79`): the list is that output's workspaces in sorted order; it moves one step from the active one and **stops at the ends**; with no active one, `next` goes to the first and `prev` to the last (`application_ipc.cpp:376-415`). The reference has no fixed mode and no wraparound; `WS-10` to `WS-12` are Shelly's.

### 7.2 Toggle maximize, and the fullscreen fallback

**NOT FOUND.** The reference has no such action on any compositor. The active-window widget has no click action: `widget_gesture_defaults.cpp:99-123` lists none for it, and `active_window_widget.cpp` contains no click or gesture handler (searched for `click` and `gesture`). No `fullscreen` dispatcher is sent, and the toplevel client never calls `set_maximized` or `set_fullscreen` (searches in "Files read"). `AW-06` is new code.

What the reference does contain that bears on it:

- The vendored protocol offers `set_maximized`, `unset_maximized`, `set_fullscreen(output)`, `unset_fullscreen` and `close` on a toplevel handle, and reports the states `maximized` (0), `minimized` (1), `activated` (2), `fullscreen` (3) (`wlr-foreign-toplevel-management-unstable-v1.xml:63-103`).
- The client already parses the state array but keeps only `activated`, `minimized` and `fullscreen` (`wayland_toplevels.cpp:229-267`); a toggle needs `maximized` as well.

Whether Hyprland honours `set_maximized`, and which dispatcher would do it instead, is not answered by the reference. See §11.6.

### 7.3 Close the active window

Not a Hyprland command. The reference closes a window with the protocol request `zwlr_foreign_toplevel_handle_v1_close(handle)` (`wayland_toplevels.cpp:438-443`), exposed by the facade as `closeToplevel(handle)` (`compositor_platform.cpp:1146`). No `killactive` or `closewindow` dispatcher is sent anywhere. The reference uses it for the taskbar's middle click (`widget_gesture_defaults.cpp:133-134`), never for the active window; for `AW-06` the handle to pass is `ActiveToplevel::handle` (§2.1).

### 7.4 Focus a window

`focusWindow(windowId)`, `hyprland_workspace_backend.cpp:225-241`. The id is normalised to lower-case hex without `0x` (`hyprland_window_id.cpp:10-15`); an invalid one is ignored. Two requests, replies ignored, no check that the event socket is connected:

| | hyprlang | Lua |
|---|---|---|
| 1 | `dispatch focuswindow address:0x<hex>` | `dispatch hl.dsp.focus({window = "address:0x<hex>"})` |
| 2 | `dispatch alterzorder top,address:0x<hex>` | `dispatch hl.dsp.window.alter_zorder({mode = "top", window = "address:0x<hex>"})` |

The facade's `warpPointer` argument has no effect on Hyprland (`compositor_platform.cpp:1659-1664`). Shelly has no taskbar, so nothing in the requirements calls this.

### 7.5 Output power (`PWR-11`)

`setOutputPower(runtime, on)`, `hyprland_output_backend.cpp:116-124`:

| | hyprlang | Lua |
|---|---|---|
| On | `dispatch dpms on` | `dispatch hl.dsp.dpms({ action = "enable"})` |
| Off | `dispatch dpms off` | `dispatch hl.dsp.dpms({ action = "disable"})` |

- No monitor argument: all outputs at once.
- Success is a reply that, trimmed of whitespace, equals `ok`. Anything else, or no reply, is failure.
- The state is read back from `dpmsStatus` in `j/monitors` (§4.4).
- **Turning back on is the shell's job.** The reference pairs its `screen_off` idle action with a "screen on" resume action (`config_types.cpp:243-248`, `application_ipc.cpp:786-789`), so it sends the "on" command itself when activity resumes.
- Turning off is not sent at once: the reference first calls the lock screen's `prepareForOutputPowerOff` and sends the command from its callback (`application_ipc.cpp:752-773`). `lock_screen.cpp` was not read; that belongs to the lock screen and idle parity files.

### 7.6 Log out (`SES-06`)

`requestSessionExit()`, `compositor_platform.cpp:1771-1819`, in this order:

1. If `uwsm` is on `PATH` and `uwsm check is-active compositor-only` exits 0 (run synchronously, limit 2000 ms): start `uwsm stop` detached and return (`:1775-1780`).
2. Hyprland: `dispatch exit`, or `dispatch hl.dsp.exit()` with a Lua config. Success is any reply. It returns here either way; a failed request does **not** fall through to step 3 (`:1783-1789`).
3. Fallback (`:160-176`, `:1818`), reached only by the kinds that leave the `switch`: dwl, KDE and Unknown always, labwc and Umbriel when their own command fails. In order, the first that can be started: `loginctl terminate-session $XDG_SESSION_ID` (when the variable is set); `systemctl --user stop graphical-session.target`; `loginctl terminate-user $USER` (when the variable is set).

For the other backends the same function has: niri, the IPC action `{"Quit":{"skip_confirmation":true}}` (`:1794-1797`); Mango, the command `mmsg dispatch quit` (`:1798-1799`). Both return their result directly, like Hyprland. Unknown: step 3 only.

### 7.7 Outputs, modes and refresh rate (`BAT-03`)

**NOT FOUND.** The reference never lists modes and never sets one:

- Its output list comes from `wl_output` (name, description, size, scale, transform; `wayland_connection.h:40-67`).
- Its `wlr-output-management` client is read-only and keeps only make, model, serial, scale and transform (`output_management_globals.h:13-14`).
- From `j/monitors` it reads only the five fields of §4.4.

The protocol XML is vendored (`protocols/wlr-output-management-unstable-v1.xml`). `BAT-03` on Hyprland is new code; see §11.6.

### 7.8 Other commands in the reference

Not needed by `ARCH-11`; listed so the request list is complete (`hyprland_output_backend.cpp:126-164`). Both need the event socket connected; success is any reply.

| Purpose | hyprlang | Lua |
|---|---|---|
| Focus a monitor before launching an app | `dispatch focusmonitor <name>` | `dispatch hl.dsp.focus({ monitor = "<name>" })` |
| Move a window to a monitor | `dispatch movetoworkspacesilent mon:<name>,address:0x<hex>` | `dispatch hl.dsp.window.move({ monitor = "<name>", window = "address:0x<hex>", follow = false })` |

## 8. Urgency

Urgency is a flag on a **window**; a workspace is urgent when any window on it is (`hyprland_workspace_backend.cpp:610-624`).

**Set:**

- The `urgent` event with a window address (`:925-948`). Known window: its flag is set. Unknown window: a placeholder is inserted with the flag set and `j/clients` is read; the placeholder's flag carries over to the real entry unless the reply has its own boolean `urgent`.
- A boolean `urgent` field in `j/clients`, when present (`:585-590`).

**Cleared:**

- `workspacev2`: every window on the workspace that was switched to (`:961-966`).
- `focusedmonv2`: every window on the workspace named in the event (`:951-959`).
- A boolean `urgent` false in a later `j/clients` reply.
- The window closing, or a disconnect.

**Not cleared** by `activewindowv2`: focusing the urgent window itself does nothing unless the `j/clients` read that follows carries `urgent`. A window that becomes urgent on a workspace that is already active stays urgent until that workspace is activated again. When `urgent` is absent from `j/clients`, the flag survives every refresh (`:592-596`).

This serves `WS-16`: the indicator is drawn in the urgent colour while the flag is set, nothing more.

## 9. Active window

On Hyprland the active window does **not** come from Hyprland IPC. `activeToplevel()` falls through its KDE, Mango and dwl cases to the `wlr-foreign-toplevel-management` client (`compositor_platform.cpp:847-894`, `foreign_toplevels.cpp:57`). The manager is bound at version 3 or the server's, whichever is lower (`foreign_toplevels.cpp:13`, `:23-30`).

| Item | Source | Lines |
|---|---|---|
| App id | The protocol's `app_id` event, unchanged. The reference never chooses between `class` and `initialClass` here; that choice exists only for the IPC window list (§4.5) | `wayland_toplevels.cpp:219-227` |
| Title | The `title` event, made single-line | `:209-217` |
| Which is active | The handle whose state array contained `activated` at its last `done` | `:186-207`, `:229-267` |
| Monitor | The output of its most recent `output_enter`; on `output_leave`, the previous one still entered, else none | `:275-284`, `:445-473` |

Details:

- When a `state` event marks a handle activated, every other handle is un-marked at once (`wayland_toplevels.cpp:251-260`). The "current" pointer changes only on `done`.
- When the current handle stops being activated, or closes, the current one becomes the activated handle that changed most recently, or none (`wayland_toplevels.cpp:168-184`, `:196-200`, `:498-513`).
- **No window focused:** `activeToplevel()` returns nothing (`wayland_toplevels.cpp:104-110`). The widget then shows its empty-state text, or hides (`active_window_widget.cpp:173-179`, `:189-190`). An active window with an empty title shows its app id as the title (`:184-186`).
- **The monitor can be unknown.** "Some compositors omit output_enter for toplevels that predate the bind (observed on Hyprland)" (`wayland_toplevels.cpp:290-291`). The reference then treats the window as being on every output (`:286-293`). It does not use the `monitor` field of `j/clients`.
- The reference's widget shows the same, global active window on every bar; in the lines read there is no filter by the bar's output (`active_window_widget.cpp:155-187`).
- The change callback fires when presence, title, app id or handle of the active window changes (`wayland_toplevels.cpp:475-496`).

Hyprland IPC knows the focused window separately: `activewindowv2` and `focused` in `j/clients` feed `focusedWindowId()` (`hyprland_workspace_backend.cpp:218-223`), a hex address. It is used by the taskbar and window switcher. Joining it to a toplevel handle needs the `hyprland-toplevel-mapping-v1` protocol, which returns the 64-bit address of a handle as two 32-bit halves (`hyprland-toplevel-mapping-v1.xml:60-109`, `hyprland_toplevel_mapping.cpp:292`).

**Shelly:** the active window on Hyprland is the generic foreign-toplevel code (`ARCH-12`, `ARCH-21`), shared with the generic backend. `AW-07` matches the reference.

## 10. Threading and I/O

- **One thread.** All of the above runs on the main thread. There is no worker and no lock.
- **The loop** is the reference's own `poll()` loop (`main_loop.cpp:399-507`). The event socket is one descriptor in it, with `POLLIN`, `POLLHUP` and `POLLERR` (`workspace_poll_source.h:6-21`, `compositor_platform.cpp:1393-1404`, `workspace_backend.h:103`).
- **Event socket:** non-blocking reads; the connect itself is blocking (§3.2).
- **Request socket:** the descriptor is non-blocking, but each request is driven to completion inside the call with its own `poll()`, so it **blocks the main loop for up to 500 ms** (§3.4). One event can make several: `configreloaded` makes four, up to 2 s.
- **Log out** blocks for up to 2 s on the `uwsm` probe (§7.6).

What Shelly must change for `NFR-01` and `ARCH-13`:

1. **Event stream as a GLib source.** Connect with `GSocketClient` to a `GUnixSocketAddress`, asynchronously, and read lines asynchronously (or attach a `GSource` to the socket and keep the reference's buffer-and-split code). Do not assume a line is valid UTF-8: the reference treats lines as bytes. Cap the line buffer; the reference's core path has no cap.
2. **Requests asynchronous.** Connect, write all bytes, shut down the write side, read to end of stream; one `GCancellable` and one 500 ms timeout over the whole exchange. Keep the framing of §3.4 exactly.
3. **Ordering.** The reference's handlers are "event, then request, then state, then notify" in one synchronous step. With asynchronous replies this needs explicit sequencing: process events in arrival order; let a handler mark what must be re-read (workspaces, monitors, windows) rather than start a request; run one refresh at a time; start another if something was marked meanwhile; apply a reply only if it is not older than what was already applied. This also gives the coalescing the reference lacks: a burst of `openwindow` events becomes one `j/clients`.
4. **Local edits before the re-read** (window removed on `closewindow`, active workspace set on `focusedmonv2`, urgency cleared) should stay immediate, as in the reference; they keep the UI correct while a reply is pending.
5. **Reconnect on a timer** (§3.3). On disconnect: clear the state listed in §3.2 and notify, so the UI shows no workspaces instead of stale ones (`NFR-04`). On connect: full snapshot.
6. **Always notify on disconnect.** The reference skips the notification on the end-of-stream path (§3.2).
7. **Pure parsing in `core`-testable code.** Identity parsing, schema detection, argument splitting, sorting and flag computation take text and JSON and need no socket; the samples of §4.6 and the expectations of §6.7 are ready-made test data.

## 11. Notes for the port

### 11.1 Hyprland version differences the code handles

| Difference | How it is handled | Version information in the reference |
|---|---|---|
| Socket directory | `$XDG_RUNTIME_DIR/hypr/<sig>`, else `/tmp/hypr/<sig>` (§3.1) | "older releases" (`runtime-api.mdx:460`) |
| Config language | `j/status`, `configProvider` = `lua` selects `hl.dsp.*` dispatch calls; otherwise classic dispatchers (§4.1, §7) | `hyprland.conf` "0.54.* and earlier", `hyprland.lua` "0.55.* and later" (`gtk-qt.mdx:104`, `:110`). The Hyprland user page is written for Lua only (`hyprland.mdx:11`) |
| Workspace identity | Three schemas, detected from the reply (§6.1) | Legacy is "v0.56.2 and older" (`hyprland_workspace_backend.h:59`); the other two: NOT FOUND |
| `renameworkspace` payload | Parsed only in the legacy schema; otherwise a full snapshot, because the newer payload is "a raw address, which is ambiguous when numbered and named workspaces share the same address" (`hyprland_workspace_backend.cpp:798-803`) | — |
| Workspace id change | No socket2 event yet; ext-workspace workaround and a speculative `changeworkspaceid` handler (§4.7, §5.2) | Hyprland discussion 15527 |
| `specialWorkspace` in `j/monitors` | Absent, or present but not special, both mean "none open" (§4.4) | — |
| `urgent` and `focused` in `j/clients` | Both optional (§4.5) | — |

The minimum Hyprland version is **NOT FOUND**. The code needs the v2 events (`workspacev2`, `focusedmonv2`, `activewindowv2`, `createworkspacev2`, `destroyworkspacev2`, `moveworkspacev2`, `movewindowv2`); a Hyprland that sends only the v1 names would leave the model static between snapshots.

### 11.2 Pitfalls

1. **Only v2 events** (§5.3). If Shelly handled the v1 names as well, a Hyprland that sends both for one change would be processed twice.
2. **Keys are strings, not integers.** `8`, `name:8`, `-1337` and `special:scratch` are all valid keys. Do not store a workspace id as a number.
3. **Legacy named workspaces** are switched to by `name:<name>`, never by their negative id.
4. **Reject, do not guess.** A reply that mixes schemas, or changes schema on a live connection, is dropped and the last good state kept; the reference's test checks this (`hyprland_workspace_backend_test.cpp:616-627`).
5. **`active` is per monitor** (§6.4). With two monitors, two workspaces are active.
6. **Occupancy comes from `j/clients`** (§6.5), and persistent workspaces from `j/workspacerules` (§6.3). Reading only `j/workspaces` gives neither.
7. **A special workspace hides nothing in the model**: the workspace under it stays active (§6.6).
8. **The request has no terminator**, and the reply ends at end of stream (§3.4).
9. **`dpms` success is the literal reply `ok`**; switching workspaces and focusing ignore the reply; log out only needs a reply.
10. **The Lua answer is cached for the life of the process** (§4.1). It is not asked again on `configreloaded` or after a reconnect.
11. **`isOverviewOpen()` is true when overview is unsupported** (§2.3). Test `hasOverviewState()` first. Hyprland reports no overview state; `BAR-15`'s overview clause applies to niri only.
12. **Urgency is not cleared by focusing the window** (§8).
13. **A comma in a workspace name or window class** shifts the later fields of `openwindow` and `moveworkspacev2` (§5.1); in the other events the name is the last field and is safe. `openwindow` recovers, because it re-reads `j/clients`. `moveworkspacev2` does not: it stores a wrong monitor name, and the workspace drops out of every output's list until the workspace list is next re-read.
14. **`moveworkspacev2` does not re-read monitors**: the active workspace of the two monitors involved is stale until another event arrives (`hyprland_workspace_backend.cpp:842-857`).
15. **`closewindow` leaves the focused window id** pointing at the closed window until the next `activewindowv2` (`:894-905`).
16. **Legacy quirk:** every persistent `name:` rule whose workspace does not exist gets the same key `-1` (`:412`), and a window without a workspace also has key `-1` (`:573`), so such a workspace can show as occupied. Give each a distinct key (`name:<x>`) in Shelly.
17. **The monitor of the active window may be unknown** on Hyprland for windows that were open before the shell started (§9).
18. **A rule's `monitor` is compared as a plain connector name.** Whether Hyprland reports `desc:` forms there is not answered by the reference.
19. **The window-list key translation** (legacy named workspaces appear under their name, §2.1) exists for the reference's taskbar. Shelly should use the key everywhere and not port it.

### 11.3 Not in the reference

| Wanted by | Looked for | Result |
|---|---|---|
| `AW-06` toggle maximize, fullscreen fallback | §7.2 | NOT FOUND |
| `AW-06` close through Hyprland IPC | §7.3 | NOT FOUND; closing is a Wayland request |
| `BAT-03` modes and refresh rate | §7.7 | NOT FOUND |
| `ARCH-13` reconnect interval for the core socket | §3.3 | NOT FOUND; only the plugin stream has one |
| `[[BATCH]]` requests | §4 | Not used |
| Overview state on Hyprland | §2.3 | None |
| Minimum Hyprland version; which versions use which newer schema | §11.1 | NOT FOUND |

### 11.4 Dropped, and why

| Reference feature | Why |
|---|---|
| `hyprland-toplevel-mapping-v1`, window ids joined to toplevels, `focusWindow`, `focusedWindowId()`, window positions (`at`) | They serve the taskbar, dock and window switcher, which Shelly does not have (`SCOPE-01`) |
| `appIdsByWorkspace`, icons in workspace indicators | Not in `WS-01` to `WS-17` |
| `openOverlayWorkspaceKeys` | Used only by the window switcher |
| Keyboard layout backend (`activelayout`, `switchxkblayout all next`) | Shelly has no keyboard-layout feature (`OSD-03`) |
| `focusmonitor` before launching, `movetoworkspacesilent` | Not in `ARCH-11` |
| Plugin event subscriptions | Shelly has no plugins |
| Workspace alerts overlaid on workspaces | A reference IPC feature; not in Shelly's IPC list |
| Sway, labwc, dwl, KDE and Umbriel backends | Detected, then served by `generic` (§1) |
| `wlr-randr` for generic output power | `ARCH-12` names the protocol instead (already in `REFERENCE.md`) |

### 11.5 Edge cases to test

- Hyprland not running, or `HYPRLAND_INSTANCE_SIGNATURE` set with no socket directory: backend unavailable, no crash, generic fallback or disabled UI.
- Sockets under `/tmp/hypr/<sig>` only.
- Hyprland restarted while the shell runs: state cleared, UI empty, then restored after reconnect.
- Each of the three schemas; a reply mixing two; a schema change on a live connection; an array of special workspaces only.
- Named workspaces: legacy (negative id) and newer (`name:` key); a named and a numbered workspace with the same address.
- Switch to a workspace that does not exist; to a persistent one that does not exist; to a named one.
- Persistent rule with and without `monitor`, with and without `defaultName`; a disabled rule; a selector rule such as `r[1-5]`.
- Special workspace opened, closed, and toggled while it already has windows: the regular list and the active workspace do not change.
- Two monitors: one active workspace each; focus moving between them; a workspace moved to the other monitor.
- Urgent window on a workspace that is not shown, then switching to it; urgent window on the workspace that is shown.
- Window title with commas, with `>>`, with a newline; workspace name with a comma.
- No window focused: `activewindowv2` with an empty payload and with address 0.
- Empty workspace: `occupied` false; last window closed.
- `dpms off` and `on` with a hyprlang and with a Lua config; reply other than `ok`.
- Log out with and without `uwsm`.
- A request that never answers: the main loop stays responsive, the request ends after 500 ms.
- A very long line on the event socket.

### 11.6 Open points

These need a decision before the code (`SCOPE-03`); they are reported with this file and are not yet in `docs/OPEN_QUESTIONS.md`.

1. **Maximize on Hyprland (`AW-06`).** Nothing to port. Candidates: the protocol requests `set_maximized` / `unset_maximized` with the `maximized` state for the toggle, and `set_fullscreen` / `unset_fullscreen` as the fallback, all on the active window's handle; or a Hyprland dispatcher. The dispatcher names are not in the reference and must be taken from Hyprland's own documentation, for both the hyprlang and the Lua syntax, and tried on a running Hyprland.
2. **Refresh rate on Hyprland (`BAT-03`).** Nothing to port. Candidates: `wlr-output-management` (XML vendored; shared with the generic backend), or Hyprland IPC. Which fields of `j/monitors` list the modes, and which command sets one without writing the config, are not in the reference.
3. **Reconnect policy (`ARCH-13`).** Proposed: the plugin stream's numbers, 1 s doubling to 30 s, reset on the first event.
4. **Lua configs.** Keeping both dispatch syntaxes is the reference's behaviour and is assumed here. It doubles every dispatcher Shelly adds for points 1 and 2.
5. **The ext-workspace workaround** for workspace id changes (§4.7). Port it (the Hyprland backend then also listens to `ext-workspace-v1`), or accept a stale id until the next event.
6. **`WS-10` Fixed mode with two monitors.** Hyprland's numbered workspaces are global and each lives on one monitor. The reference has no fixed mode, so it does not say what bar 2 shows for workspaces 1 to N that live on monitor 1, or what a click on one does.
7. **`WS-14` on a monitor without focus.** Its active workspace is `active` but not focused (§6.4). The reference draws it in the occupied colour when the widget's `focusedOutputOnly` option is on, and in the focused colour otherwise (`workspaces_widget.cpp:1548-1555`); Shelly has no such setting.
8. **Active window per output (`ARCH-11` "output", `MON-02`).** The reference shows the global active window on every bar and may not know its monitor (§9).

## Resolved in M1

Open points of 11.6: maximize (D63), reconnect policy (D60), both dispatch syntaxes kept (`hyprland::dispatch_workspace`), the ext-workspace workaround kept (D62), Fixed mode across two monitors (D64, D65). Modes and refresh rate wait for `BAT-03` (M3). The event handling is a coalesced full refresh rather than the reference's per-event requests (D62).
