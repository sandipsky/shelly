# Parity: generic compositor backend (Wayland protocols)

Parity record (`REF-10`) for the generic implementation of `CompositorBackend` (`ARCH-11`, `ARCH-12`, `ARCH-21`): what Noctalia **5.5.0** does with `ext-workspace-v1`, `wlr-foreign-toplevel-management`, `ext-foreign-toplevel-list` and `wlr-output-management`, how it binds those globals, how the protocol XML becomes code, and what happens on a compositor it does not recognise. Two things in `ARCH-12` have **no counterpart in the reference**: `wlr-output-power-management` (the reference runs `wlr-randr`) and any use of output modes (the reference reads none and sets none). Maximise and fullscreen requests are not used either.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0) on 2026-11-17. All `path:line` citations are relative to that checkout, except:

- **`ext-workspace-v1.xml`** is not in the reference; it comes from the system `wayland-protocols` package. Line numbers for it refer to `/usr/share/wayland-protocols/staging/ext-workspace/ext-workspace-v1.xml` of **wayland-protocols 1.47**, the version installed in the WSL build environment.
- Statements marked **[NOT IN REFERENCE]** are about protocol requests the reference never sends, or about GTK. They are there because the requirements need them; each says where it comes from.

## Files read

| File | Read | What it holds |
|---|---|---|
| `src/compositors/ext_workspace/ext_workspace_backend.h`, `.cpp` | in full | `ext-workspace-v1` client |
| `src/compositors/ext_workspace/ext_workspace_output_backend.h`, `.cpp` | in full | Generic output power (`wlr-randr`) |
| `src/compositors/wayland_workspaces.h`, `.cpp` | in full | Backend selection and fallback order |
| `src/compositors/workspace_backend.h`, `output_backend.h` | in full | `Workspace`, backend interfaces |
| `src/compositors/compositor_platform.h`, `.cpp` | in full | Per-compositor wiring, fallbacks, log out |
| `src/compositors/compositor_detect.h`, `.cpp` | in full | Detection |
| `src/compositors/labwc/labwc_workspace_backend.cpp` | in full | The only occupancy heuristic built on these protocols (labwc only) |
| `src/shell/wayland/foreign_toplevels.h`, `.cpp` | in full | Binds both toplevel protocols and chooses between them |
| `src/shell/wayland/wayland_toplevels.h`, `.cpp` | in full | `wlr-foreign-toplevel-management` client |
| `src/shell/wayland/ext_foreign_toplevels.h`, `.cpp` | in full | `ext-foreign-toplevel-list` client |
| `src/shell/wayland/wayland_protocol_policy.h` | in full | When the ext list is bound |
| `src/shell/wayland/output_management_globals.h`, `.cpp` | in full | `wlr-output-management` client |
| `src/shell/wayland/compositor_globals.h`, `.cpp` | in full | Binds the workspace managers |
| `lib/wayland/wayland_connection.cpp` | lines 40 to 200, 900 to 1200 | Registry, `wl_output`, extension mechanism |
| `lib/wayland/wayland_connection.h`, `wayland_extension.h` | relevant parts; in full | Same |
| `protocols/wlr-foreign-toplevel-management-unstable-v1.xml` | every interface, request, event and enum entry | |
| `protocols/wlr-output-management-unstable-v1.xml` | every interface, request, event; descriptions of the manager, mode and configuration | |
| `meson.build` | lines 68, 290 to 425 | `wayland-scanner` rules |
| `src/shell/bar/bar.cpp` | lines 40 to 130 | Smart auto-hide |
| `src/shell/bar/widgets/workspaces_widget.cpp`, `active_window_widget.cpp` | relevant parts; in full | How missing data shows |
| `tests/wayland_toplevels_identity_test.cpp` | in full | Behaviour of the two toplevel clients |

**Not read:** `lib/meson.build` (the connection library generates its own protocol code there), the KDE virtual-desktop backend, `output_probe.cpp`.

## 1. What the reference does on an unrecognised compositor

A compositor is `Unknown` when none of `UMBRIEL_SOCKET`, `LABWC_PID`, `NIRI_SOCKET`, `HYPRLAND_INSTANCE_SIGNATURE`, `SWAYSOCK`, `MANGO_INSTANCE_SIGNATURE` is set and the desktop hint (`XDG_CURRENT_DESKTOP:XDG_SESSION_DESKTOP:DESKTOP_SESSION`) contains none of `umbriel`, `niri`, `hypr`, `sway`, `mango`, `dwl`, `labwc`, `kde`, `plasma` (`src/compositors/compositor_detect.cpp:28-76`). There is no dedicated "generic backend" class; the generic path is what remains:

| Capability | Reference on `Unknown` | Evidence |
|---|---|---|
| Workspaces | First available of: `ext-workspace-v1`, a Hyprland socket, the Mango socket, `dwl-ipc`, a Sway socket. None → no backend, logged as `workspace backend=none` | `src/compositors/wayland_workspaces.cpp:110-132`, `:177-187`, `:361-364` |
| Workspace index, occupied, overview | Nothing. No metadata backend exists for `Unknown` | `src/compositors/compositor_platform.cpp:412-430` |
| Active window | The activated `wlr-foreign-toplevel` handle | `compositor_platform.cpp:893` |
| Active window's output | The output that handle last entered | `compositor_platform.cpp:914` |
| Focused output | No IPC source. In order: the active toplevel's output; the output of the shell surface holding keyboard focus; the pointer's output if it moved within 1200 ms; else none. Callers that must have one take the first ready output | `compositor_platform.cpp:769-834`; default age in `compositor_platform.h:101` |
| Output power | Runs `wlr-randr --off` / `wlr-randr --on`, synchronously, 500 ms timeout | `compositor_platform.cpp:345-347`, `:382-386`; `src/compositors/ext_workspace/ext_workspace_output_backend.cpp:9-11` |
| Output modes, refresh rate | **NOT FOUND** (§7) | |
| Log out | `uwsm stop` if uwsm manages the session; else `loginctl terminate-session $XDG_SESSION_ID`; else `systemctl --user stop graphical-session.target`; else `loginctl terminate-user $USER` | `compositor_platform.cpp:1771-1819`, `:160-176` |
| Keyboard layout | The seat's xkb group | `compositor_platform.cpp:432-452`, `:1746-1755` |
| Minimise state | From `wlr-foreign-toplevel` (labwc and `Unknown` only) | `compositor_platform.cpp:92-97` |

The same protocol clients also run on the recognised compositors: on niri the workspace list **is** the ext-workspace list, and on niri, Hyprland and the rest the active window **is** the wlr toplevel (`compositor-niri.md` §1).

## 2. Protocol XML and `wayland-scanner`

The reference finds the scanner and the system protocol directory once (`meson.build:68`, `:298-299`):

```meson
wayland_protos_dep  = dependency('wayland-protocols')
wayland_scanner    = find_program('wayland-scanner')
wayland_protos_dir = wayland_protos_dep.get_variable('pkgdatadir')
```

and then generates one header and one C source per protocol (`meson.build:385-401`):

```meson
  _h = custom_target(_name + '-client-header',
    input:   _xml,
    output:  _name + '-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  _c = custom_target(_name + '-client-source',
    input:   _xml,
    output:  _name + '-client-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
    depends: _h,  # ensure .h exists before this .c is compiled (it #includes it)
  )
  _protocol_sources += _c
  _protocol_headers += _h
```

So: `client-header` for the header, `private-code` for the source, names `<protocol>-client-protocol.h` and `.c`, the source depending on the header. The generated `.c` is compiled as C (`meson.build:403-404`).

| Protocol | Where the XML comes from | Line |
|---|---|---|
| `ext-workspace-v1` | system: `<pkgdatadir>/staging/ext-workspace/ext-workspace-v1.xml` | `meson.build:346-347` |
| `ext-foreign-toplevel-list-v1` | system: `staging/ext-foreign-toplevel-list/ext-foreign-toplevel-list-v1.xml` | `:348-349` |
| `ext-data-control-v1`, `ext-session-lock-v1`, `ext-idle-notify-v1`, `ext-background-effect-v1`, `ext-image-capture-source-v1`, `ext-image-copy-capture-v1` | system, under `staging/` | `:344-359` |
| `idle-inhibit-unstable-v1` | system, under `unstable/idle-inhibit/` | `:360-361` |
| `wlr-foreign-toplevel-management-unstable-v1` | repository: `protocols/` | `:370-371` |
| `wlr-output-management-unstable-v1` | repository: `protocols/` | `:382-383` |
| `wlr-gamma-control-unstable-v1`, `wlr-data-control-unstable-v1`, `wlr-screencopy-unstable-v1`, `virtual-keyboard-unstable-v1`, `dwl-ipc-unstable-v2`, `org-kde-plasma-virtual-desktop`, `hyprland-focus-grab-v1`, `hyprland-toplevel-mapping-v1` | repository: `protocols/` | `:364-381` |
| `wlr-layer-shell-unstable-v1` | repository, with a special rule: the header is passed through `sed s/namespace/name_space/g` because `namespace` is a C++ keyword | `:403-422` |

- The `wayland-protocols` dependency has **no minimum version** (`meson.build:68`); a package too old to contain `staging/ext-workspace/` fails at build time.
- There is **no `wlr-output-power-management` XML** in `protocols/`, and no reference to it anywhere in the tree (searched for `output_power` and `zwlr_output_power`).
- The three headers this file is about are included directly from C++ with no renaming (`ext_workspace_backend.cpp:4`, `wayland_toplevels.cpp:6`, `output_management_globals.cpp:3`).

## 3. Registry and binding

The reference owns its Wayland connection (`wl_display_connect(nullptr)`, `lib/wayland/wayland_connection.cpp:604`) and has one registry listener (`:44-47`, `:580-590`).

- **Extensions.** Globals the connection does not bind itself are handled by `WaylandExtension` objects: `onGlobal(registry, name, interface, version)` for every announced global, `onGlobalRemove(name)`, `releaseGlobals()` (`lib/wayland/wayland_extension.h:8-25`). The connection keeps a list of every advertised global and **replays it** to an extension created later (`wayland_connection.cpp:991-1013`; `wayland_connection.h:158-169`).
- **Version clamping.** Each bind uses `min(advertised, highest version the code knows)`:

| Global | Bound at | Minimum accepted | Evidence |
|---|---|---|---|
| `ext_workspace_manager_v1` | min(v, **1**) | any | `src/shell/wayland/compositor_globals.cpp:13`, `:25-37` |
| `zwlr_foreign_toplevel_manager_v1` | min(v, **3**) | any | `src/shell/wayland/foreign_toplevels.cpp:13`, `:23-31` |
| `ext_foreign_toplevel_list_v1` | min(v, **1**) | any, subject to §6 | `foreign_toplevels.cpp:14`, `:33-43` |
| `zwlr_output_manager_v1` | min(v, **4**) | **3**; below that it is not bound | `src/shell/wayland/output_management_globals.cpp:12-13`, `:59-72` |
| `wl_output` | min(v, **4**) | any | `wayland_connection.cpp:41`, `:1144-1146` |
| `zdwl_ipc_manager_v2` | **2, not clamped** | | `compositor_globals.cpp:15`, `:53-57` |

- **Ownership.** `CompositorGlobals` hands a bound workspace manager to a callback, which takes ownership; with no callback installed it destroys the manager at once, "so install the callbacks before connect()" (`compositor_globals.h:13-15`, `.cpp:31-35`).
- **Start-up.** `OutputManagementGlobals` is created before `connect()` so head data arrives in the first roundtrip (`src/app/application_services.cpp:829-838`). `connect()` does two blocking roundtrips: registry, then output discovery (`wayland_connection.cpp:608-620`). The workspace backend is chosen afterwards (`application_services.cpp:854`).
- **Removal of a global.** `handleGlobalRemove` drops the entry from the advertised list, calls `onGlobalRemove` on every extension, and tears down a removed `wl_output` (`wayland_connection.cpp:1015-1050`). **No extension overrides `onGlobalRemove`**: a manager global that disappears is not noticed through the registry. Each protocol's own `finished` event is handled instead (§4.6, §5.1, §7).
- **Shutdown.** `releaseGlobals()` on every extension in reverse order, before the display is disconnected (`wayland_connection.cpp:1181-1185`).

## 4. `ext-workspace-v1`

Interfaces: `ext_workspace_manager_v1`, `ext_workspace_group_handle_v1`, `ext_workspace_handle_v1`, all version 1 (`ext-workspace-v1.xml:30`, `:128`, `:234`).

### 4.1 Events

| Object | Event | Arguments | What the reference does | Evidence (`ext_workspace_backend.cpp`) |
|---|---|---|---|---|
| manager | `workspace_group` | new group handle | Append `{handle, outputs: [], workspaces: []}`; add the group listener | `:293-299` |
| manager | `workspace` | new workspace handle | Insert the handle with an empty `Workspace`; add the workspace listener | `:348-354` |
| manager | `done` | — | Fire the change callback | `:413-417` |
| manager | `finished` | — | Forget the manager, clear both tables (§4.6) | `:419-423` |
| group | `capabilities` | bitfield | **Ignored** | `:12` |
| group | `output_enter` | `wl_output` | Append to the group's outputs (no duplicate check) | `:308-315` |
| group | `output_leave` | `wl_output` | Remove from the group's outputs | `:317-324` |
| group | `workspace_enter` | workspace handle | Append to the group's workspaces | `:326-335` |
| group | `workspace_leave` | workspace handle | Remove from the group's workspaces | `:337-346` |
| group | `removed` | — | Drop the group; destroy the handle | `:301-306` |
| workspace | `id` | string | Store (`null` → empty) | `:356-361` |
| workspace | `name` | string | Store (`null` → empty) | `:363-368` |
| workspace | `coordinates` | array of `uint32` | Replace the stored vector | `:370-382` |
| workspace | `state` | bitfield | `active` = bit 1, `urgent` = bit 2. If either changed, store and **fire the change callback at once** | `:384-404` |
| workspace | `capabilities` | bitfield | **Ignored** | `:59` |
| workspace | `removed` | — | Erase the workspace; destroy the handle | `:406-411` |

State bits (`ext-workspace-v1.xml:313-315`): `active` = 1, `urgent` = 2, `hidden` = 4. **The reference ignores `hidden`**, although the protocol says clients "should not display such workspaces" (`:315-320`).

### 4.2 Mapping to the workspace model

The reference's `Workspace` is `{id, name, coordinates, index, active, urgent, occupied}` (`src/compositors/workspace_backend.h:19-27`).

| Model field (`ARCH-11`) | Source | Note |
|---|---|---|
| id | `id` event | May never be sent: the protocol sends it only for workspaces "likely stable across multiple sessions" and says ids "shouldn't be displayed" (`ext-workspace-v1.xml:254-269`). Then it is the empty string |
| name | `name` event | **A workspace with an empty name is left out of every list** (`ext_workspace_backend.cpp:254`, `:262`, `:284`) |
| output | The group: a workspace belongs to the outputs of every group that lists it | `:272-279` |
| focused | State bit `active` | Means "active in its group". Several workspaces can be active at once |
| urgent | State bit `urgent` | |
| hidden | Not modelled | |
| index | **Never set**: stays 0 | `workspace_backend.h:23` |
| occupied | **Never set**: stays false | `workspace_backend.h:26` |

- **`forOutput(output)`** (`:272-291`): the workspaces of every group whose output list contains that `wl_output`, then sorted. A null output yields nothing.
- **`all()`** (`:244-270`): every named workspace, grouped ones first, without duplicates, then sorted.
- **Order:** `std::ranges::sort` by the `coordinates` vector, compared lexicographically (`:268`, `:289`). Not a stable sort: workspaces with equal or missing coordinates come out in an unspecified order. Arrival order is not kept. The protocol allows a compositor to send no coordinates (`ext-workspace-v1.xml:284-304`).
- **Occupied.** The protocol carries no window information. On an unrecognised compositor nothing fills `occupied`. Only for labwc does the reference derive it, from `wlr-foreign-toplevel` handles: the activated window is bound to the active workspace, every other window keeps the workspace it was last seen on, a new window is assumed to be on the active one, and rebinding is skipped while two workspaces report active (`src/compositors/labwc/labwc_workspace_backend.cpp:69-180`; wired in `compositor_platform.cpp:426-427`, `:616-627`). It is a heuristic for a compositor that keeps hidden windows mapped; the reference does not use it elsewhere.
- **Label** in the widget, default source `Id`: `index` if > 0; else the leading digits of the id, else of the name, when they form a number > 0; else the name; else position + 1 (`src/shell/bar/widgets/workspaces_widget.cpp:1472-1487`, `:1524-1546`). With `index` always 0 here, a workspace named "3" or "3: web" is labelled 3 and any other is labelled with its name.
- **Smart auto-hide** on an unrecognised compositor: with no window assignments the test ends at `occupied`, which is always false, so the bar is always kept visible (`src/shell/bar/bar.cpp:93-129`).

### 4.3 `done` batching

- `done` fires the change callback (`:413-417`). Changes to `id`, `name`, `coordinates`, group membership and group outputs are announced only then; no other event notifies for them.
- **A `state` change notifies immediately, before `done`** (`:392-403`). A consumer can therefore see a half-applied switch: two active workspaces, or none. The workspaces widget defends itself: when it already shows something and the new list has no active workspace, it skips the update (`workspaces_widget.cpp:234-238`).
- Nothing is double-buffered: events write straight into the live tables.

### 4.4 Activation

Always `ext_workspace_handle_v1.activate` followed by `ext_workspace_manager_v1.commit` (`ext-workspace-v1.xml:386`, `:77-88`: requests take effect only at commit). Three entry points:

- **By id** (`:114-128`): the first workspace in the table whose id equals the argument. The table is a hash map, so with duplicate or empty ids the choice is arbitrary.
- **By output and id** (`:130-155`): the same, restricted to groups containing the output; if none matches, by id alone.
- **By output and `Workspace`** (`:157-220`), used by the widget click (`workspaces_widget.cpp:149-155`) and by previous/next (`src/app/application_ipc.cpp:376-415`). Requires a non-null output. In each group containing the output it tries, in order:
  1. same id **and** same name **and** same coordinates (trailing zeros stripped before comparing, `:97-103`);
  2. same non-empty id;
  3. same first coordinate ("coordinate fallback").

  If no group matches and the id is not empty: by id alone.

No request other than `activate` and `commit` is sent while running. `deactivate`, `assign` and `remove` are never used.

### 4.5 A workspace that does not exist

**The reference never creates a workspace.** `ext_workspace_group_handle_v1.create_workspace` does not appear anywhere in the tree (searched `*.cpp` and `*.h`), and the capability events that say whether it is allowed are ignored (§4.1). The reference shows and activates only what the compositor reports.

**[NOT IN REFERENCE]** The protocol has `create_workspace(workspace: string)` on a group, allowed when the group's capability bit `create_workspace` (1) is set, with "no guarantee that the compositor will create a new workspace, or that the created workspace will have the provided name" (`ext-workspace-v1.xml:144`, `:212-221`). Workspace capability bits: `activate` 1, `deactivate` 2, `remove` 4, `assign` 8 (`:337-340`).

### 4.6 `finished` and shutdown

- `finished`: the reference sets its manager pointer to null and clears both tables. **It does not destroy the group, workspace or manager proxies** (`:419-423`). The backend then reports unavailable.
- Shutdown: destroy every workspace handle and group handle, send `stop`, destroy the manager (`:222-242`).
- A removed workspace is not taken out of the groups' workspace lists; later lookups skip handles missing from the table (`:406-411`, `:282-287`). The protocol requires `workspace_leave` before `removed` (`ext-workspace-v1.xml:362-373`).

## 5. `wlr-foreign-toplevel-management`

Interfaces `zwlr_foreign_toplevel_manager_v1` and `zwlr_foreign_toplevel_handle_v1`, protocol version 3 (`protocols/wlr-foreign-toplevel-management-unstable-v1.xml:28`, `:44`), bound at min(advertised, 3).

### 5.1 Events

| Object | Event | What the reference does | Evidence (`wayland_toplevels.cpp`) |
|---|---|---|---|
| manager | `toplevel(handle)` | Insert a state record with a creation-order counter; add the handle listener | `:150-159` |
| manager | `finished` | Destroy the manager proxy. Existing handles are kept | `:161-166` |
| handle | `title(string)` | Store **at once**, flattened to one line; mark dirty; bump the generation counter | `:209-217` |
| handle | `app_id(string)` | Store at once; dirty; bump | `:219-227` |
| handle | `output_enter(wl_output)` | Remember that an output was ever announced; add to the handle's output list if new; make it the handle's current output | `:445-458` |
| handle | `output_leave(wl_output)` | Remove from the list; if it was the current output, the current output becomes the last one still in the list, or none | `:460-473` |
| handle | `state(array)` | §5.2 | `:229-267` |
| handle | `done` | §5.3 | `:186-207` |
| handle | `closed` | Destroy the handle, erase the record; if it was the active one, pick again (§5.3); always notify | `:168-184` |
| handle | `parent(handle)` | **Ignored** | `:54-56` |

Titles are flattened: any run of whitespace, newlines included, becomes one space (`lib/util/string_utils.h:39-60`).

### 5.2 The state array

The array holds `uint32` values, one per state that is set (`xml:72-80`): `maximized` = 0, `minimized` = 1, `activated` = 2, `fullscreen` = 3 (since version 2).

```cpp
// wayland_toplevels.cpp:235-266, simplified
const auto* v = static_cast<const std::uint32_t*>(state->data);
for (std::size_t i = 0; i < state->size / sizeof(std::uint32_t); ++i) {
  if (v[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED)  activated  = true;
  else if (v[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED)  minimized  = true;
  else if (v[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN) fullscreen = true;
}
if (activated)                       // only one toplevel may be activated
  for (auto& [other, st] : handles)
    if (other != handle && st.activated) { st.activated = false; st.dirty = true; st.generation = ++gen; }
```

- **`maximized` is not read.** The reference has no notion of a maximised window.
- A missing value means the state is off: an empty array clears everything.
- `activated` and `fullscreen` take effect at once; `minimized` is held until `done`.
- When a handle reports `activated`, every other handle is un-activated immediately, without waiting for that handle's own `state` event.

### 5.3 Choosing the active toplevel

One pointer, `m_currentHandle`, changes only in `done` and `closed`:

- `done` on a handle that is activated → it becomes current.
- `done` on the current handle when it is no longer activated → current becomes the activated handle with the **highest generation** (most recently changed), or none (`:498-513`).
- `closed` on the current handle → the same search.

`current()` returns `{title, appId, identifier: appId + ":" + title, handle}` or nothing (`:104-118`). `currentOutput()` is that handle's current output, possibly null (`:275-284`).

- The change callback fires on `done` when the active window's title, app id, identifier or handle differs from before; otherwise once if the handle had any change (`:186-207`, `:475-496`).
- Because title and app id are stored at once but notified at `done`, a reader between the two sees the new text early. `done` is the only safe point to read.
- **No activated toplevel means no active window.** The widget then shows its empty state (`src/shell/bar/widgets/active_window_widget.cpp:166-190`). An empty title is replaced by the app id (`:181-186`).
- A toplevel that never sent `output_enter` matches every output filter; one that entered and then left all outputs matches none. The reference notes "some compositors omit output_enter for toplevels that predate the bind (observed on Hyprland)" (`:286-293`).

### 5.4 Requests

| Request | Used by the reference | Evidence |
|---|---|---|
| `handle.activate(seat)` | Yes, with the shell's own `wl_seat`; only for a handle still in the table and a non-null seat | `wayland_toplevels.cpp:431-436`; `foreign_toplevels.cpp:116-118` |
| `handle.close` | Yes (taskbar, dock, window switcher) | `wayland_toplevels.cpp:438-443` |
| `handle.set_minimized` | Yes (labwc and `Unknown` only) | `wayland_toplevels.cpp:423-429`; `compositor_platform.cpp:1092-1104` |
| `handle.destroy` | On `closed` and at shutdown | `:91`, `:172` |
| `manager.stop` | At shutdown, followed by destroying the proxy without waiting for `finished` | `:97-101` |
| `handle.set_maximized`, `unset_maximized` | **No** | searched the tree for `zwlr_foreign_toplevel_handle_v1_(set_\|unset_)`: only `set_minimized` |
| `handle.set_fullscreen(output)`, `unset_fullscreen` | **No** | same |
| `handle.unset_minimized`, `set_rectangle` | **No** | same |

**[NOT IN REFERENCE]** What `AW-06` needs, from the XML: `set_maximized` and `unset_maximized` exist from version 1 (`xml:63-64`); `set_fullscreen(output, may be null)` and `unset_fullscreen` from version 2 (`xml:99-103`); `close` (`xml:85`). There is no "toggle": the client reads the `maximized` or `fullscreen` state value and sends the opposite request. The protocol has no capability event saying whether the compositor honours maximise.

## 6. `ext-foreign-toplevel-list`

- **Bound** at version 1 on niri, Hyprland, KDE, Umbriel, labwc, Mango, Sway and `Unknown`, that is everywhere except plain dwl (`src/shell/wayland/wayland_protocol_policy.h:7-16`; `foreign_toplevels.cpp:33-43`).
- Binding it performs a **blocking `wl_display_roundtrip`** from inside the registry handler, to have the initial list at once (`ext_foreign_toplevels.cpp:57-62`, `:82-89`).
- Events: list `toplevel(handle)`, `finished`; handle `closed`, `done`, `title`, `app_id`, `identifier` (`ext_foreign_toplevels.cpp:12-51`). Here the properties **are** double-buffered: they go to a pending record and are copied to the committed one at `done`; a handle is invisible until its first `done` (`:256-288`; `tests/wayland_toplevels_identity_test.cpp:125-165`).
- The protocol gives title, app id and a compositor-assigned identifier. It has **no state** (no activated, maximised or minimised), no outputs and no requests on a toplevel.

**How the two are combined** (`foreign_toplevels.h:19-21`): both stay bound; the wlr manager supplies everything stateful; the ext list supplies the exact identifier that compositor IPC can be joined on (window ids on niri and Umbriel, `compositor_platform.cpp:1034-1038`) and the handles needed for window capture.

- The active window always comes from the wlr manager (`foreign_toplevels.cpp:57`, `:65`).
- App and window queries use the wlr manager, except on KDE without one, where the ext list answers (`foreign_toplevels.cpp:69-94`).
- Nothing merges the two lists by title for the active window.

## 7. `wlr-output-management`

Bound at min(advertised, 4), only when the compositor offers at least version 3, because the `release` requests for heads and modes need it (`output_management_globals.cpp:59-72`; XML `:335`, `:406`).

**It is used read-only, and only for output metadata.** The class comment: "Read-only wlr-output-management client. Publishes each head's make, model, serial, scale and transform as output metadata on the connection, applied to the wl_output with the same connector name" (`output_management_globals.h:13-14`).

| Object | Event | What the reference does | Evidence (`output_management_globals.cpp`) |
|---|---|---|---|
| manager | `head(head)` | Track the head; add the head listener | `:45-50`, `:83-89` |
| manager | `done(serial)` | **Discards the serial.** Copies the collected metadata onto the matching outputs | `:51`, `:91`; `lib/wayland/wayland_connection.cpp:915-948` |
| manager | `finished` | Release heads and modes, destroy the manager | `:52`, `:93-97` |
| head | `name` | Store as the connector name (the join key) | `:26`, `:99-103` |
| head | `make`, `model`, `serial_number` | Store | `:38-41`, `:105-121` |
| head | `scale` (fixed), `transform` | Store | `:33-36`, `:131-141` |
| head | `mode(mode)` | Track the mode object so it can be released; add a listener | `:29`, `:123-129` |
| head | `finished` | Forget and release the head | `:37`, `:143-150` |
| head | `description`, `physical_size`, `enabled`, `current_mode`, `position`, `adaptive_sync` | **Ignored** | `:27-28`, `:30-32`, `:42` |
| mode | `size`, `refresh`, `preferred` | **Ignored** | `:18-20` |
| mode | `finished` | Release the mode | `:21`, `:152-156` |

- Every listener slot is filled, even for ignored events: "libwayland aborts on an event with a null listener slot, even one we don't need" (`:24`).
- **No configuration is ever created.** `create_configuration`, `enable_head`, `set_mode`, `apply`, `test` and `stop` are not called anywhere (searched for `create_configuration`, `zwlr_output_configuration`, `set_mode`, `set_custom_mode`).
- So the reference has **no list of modes, no current mode and no way to change a refresh rate**, on any compositor. `wl_output.mode`'s refresh value is thrown away too (`wayland_connection.cpp:86-97`). `BAT-03` row 4 is new code.
- If the global is missing or older than version 3, outputs simply lack make, model and serial; nothing else changes (`:62-65`).

**[NOT IN REFERENCE]** What setting a mode involves, from the XML the reference carries:

- A mode object reports `size(width, height)` in hardware units and `refresh` in **mHz**; `refresh` is sent only for a fixed-rate mode (`xml:371-388`). The head's `current_mode(mode)` names the active one (`xml:218-224`); `enabled` is 0 or non-zero (`xml:207-216`).
- `manager.done(serial)` closes each batch; the serial must be passed to `create_configuration(serial)` (`xml:82-106`).
- "It is a protocol error to omit a head in a configuration": every head must be given either `enable_head(head)` (which returns a head-configuration object) or `disable_head(head)` (`xml:416-454`).
- On the head-configuration object: `set_mode(mode)` for one of that head's own mode objects, or `set_custom_mode(width, height, refresh mHz)`; setting both, or one property twice, is a protocol error (`xml:534-567`).
- Then `apply`; exactly one of `succeeded`, `failed`, `cancelled` follows; destroy the configuration afterwards. `cancelled` means the serial is stale: take the newer serial and try again (`xml:456-529`).

## 8. Output power

- The reference **shells out**: `wlr-randr --off` or `wlr-randr --on`, run synchronously with a 500 ms timeout; success is exit status 0 within the timeout (`ext_workspace_output_backend.cpp:9-11`; `src/system/process.h:25`). No `--output` argument is passed. This is the path for dwl, labwc, KDE and `Unknown` (`compositor_platform.cpp:382-386`).
- If the program is missing or fails, the request fails; there is no second route.
- The last requested state is remembered; a failed "off" is still remembered as off (`compositor_platform.cpp:1821-1834`).
- Screens are turned back on by the reference itself when idle ends (`src/config/config_types.cpp:243-248`; `src/app/application_ipc.cpp:786-789`).
- `wlr-output-power-management` is not used (§2).

## 9. When a global is missing

| Missing | Effect in the reference | Evidence |
|---|---|---|
| `ext_workspace_manager_v1` | The ext backend is unavailable; the fallback chain of §1 continues; with nothing left the workspace list is empty and the workspaces widget hides itself | `ext_workspace_backend.h:16`; `wayland_workspaces.cpp:110-132`; `workspaces_widget.cpp:240-245` |
| `zwlr_foreign_toplevel_manager_v1` | No handles, so no active window; the active window widget shows its empty text or hides | `foreign_toplevels.h:33`; `active_window_widget.cpp:173-190` |
| `ext_foreign_toplevel_list_v1` | Exact window identity is off; nothing Shelly needs | `foreign_toplevels.h:34` |
| `zwlr_output_manager_v1` (or version < 3) | No make, model or serial on outputs | §7 |
| `wlr-randr` program | Output power fails | §8 |

Nothing aborts. Which globals were found is logged once at start-up (`application_services.cpp:839-853`).

## 10. Outputs

- `wl_output` is bound at min(advertised, 4). The connector name comes from the `wl_output.name` event (version 4) and the description from `wl_output.description` (`wayland_connection.cpp:122-155`). Every string comparison with a compositor's output name (niri `output`, Mango monitor `name`, wlr head `name`) uses that connector name (`compositor_platform.cpp:1933-1958`).
- Protocol events identify an output by its `wl_output` object; the reference compares pointers with the `wl_output` it bound itself (`ext_workspace_backend.cpp:275`, `wayland_toplevels.cpp:286-293`).
- On hot-unplug the output is removed from the connection's list and its proxies destroyed (`wayland_connection.cpp:1023-1049`). The group and toplevel tables are not purged of that pointer; they rely on the compositor's `output_leave`.

## 11. Threading and I/O

- Everything runs on the main thread: registry and protocol events are dispatched from the reference's `poll()` loop (`src/app/main_loop.cpp:394-507`). No locks.
- Blocking calls on that thread: the two start-up roundtrips (§3), the roundtrip when the ext toplevel list is bound (§6), and `wlr-randr` for up to 500 ms (§8).
- The protocol clients themselves never block and never poll.

## 12. Dropped, and why

| Reference feature | Why |
|---|---|
| `ext-foreign-toplevel-list` client | Its purpose is the taskbar, dock, window switcher and window capture, all non-goals (§1.3 of the requirements). It adds nothing to the active window |
| `handle.activate(seat)`, `set_minimized`, minimise tracking, creation order, app-id matching, "internal app" lookup by title | Taskbar and dock |
| Fallback from `Unknown` to a Hyprland, Mango, Sway socket or `dwl-ipc` | Shelly picks the backend by detection (`ARCH-12`); the generic backend is the protocols only |
| labwc occupancy heuristic, KDE virtual desktops, output probe | Not target compositors (§1.4) |
| Output metadata (make, model, serial) from `wlr-output-management` | No consumer in Shelly; the protocol is needed for modes instead |
| `wlr-randr` for output power | `ARCH-12` names `wlr-output-power-management` |

## 13. Edge cases to test

- A compositor with none of the globals: bar and settings work, dependent UI is disabled with a reason (`ARCH-12`, `SET-15`).
- `ext-workspace` with no `id` events, with no `coordinates`, with duplicate names on two outputs.
- A workspace reported `hidden`.
- A switch that arrives as "old inactive" then "new active" in two `state` events before `done`.
- Two groups, one per output; an output moving between groups (`output_leave` then `output_enter`, one `done`).
- Output unplugged while it is in a group and while a toplevel is on it.
- No toplevel activated (empty workspace, or focus on a layer surface).
- Two toplevels with the same title and app id.
- A toplevel that never sends `output_enter`.
- `finished` on a manager, then the global reappearing (compositor restarting a protocol).
- `apply` answered with `cancelled` after a hot-plug.

## Notes for the port

1. **Bind on GDK's connection** (`ARCH-21`): `gdk_wayland_display_get_wl_display()`, one `wl_registry` of Shelly's own, listeners dispatched by GDK's main loop on the main thread. The reference owns its connection, so three of its habits must not be copied: the blocking `wl_display_roundtrip` in the ext-list bind (§6), relying on start-up roundtrips to have data before the first frame (§3), and binding `wl_output` itself. Shelly's backends must work with "nothing known yet" and fill in when events arrive (`NFR-03`).
2. **Compare outputs with GDK's proxies.** **[NOT IN REFERENCE]** Do not bind `wl_output` a second time. `gdk_wayland_monitor_get_wl_output()` returns the proxy GDK bound, which is the pointer `output_enter` events will carry as long as Shelly has no proxy of its own for that output. Tolerate a null `wl_output` in handlers (an event can refer to an output whose proxy GDK has already destroyed); the reference does not check. Verify both points on a real compositor with two monitors.
3. **Keep the clamps** of §3. Binding higher than the code was written for makes libwayland abort on an unknown event.
4. **Fill every listener slot**, including ignored events (§7).
5. **Handle `finished` and destroy what it invalidates.** The reference leaks the ext-workspace proxies (§4.6). Shelly should destroy them, mark the capability missing (`NFR-04`), and bind again if the global is announced again; the reference never re-binds because nothing handles `global_remove` for managers.
6. **Treat `done` as the commit point.** Buffer `state` with the other workspace events and notify at `done`; that removes the half-applied switch of §4.3 at the source. For toplevels, read title and app id at `done` (§5.3).
7. **Honour `hidden`.** The reference ignores a state the protocol tells clients not to display. Skipping hidden workspaces is a small, protocol-mandated correction; note it in `docs/DECISIONS.md`.
8. **Sort stably.** Order by coordinates with arrival order as the tie-break, so compositors that send no coordinates still get a steady order.
9. **Identify a workspace by its handle**, not by `id`, which may be absent, and not by name, which is "neither stable nor unique" (`ext-workspace-v1.xml:273-280`). The reference's three-step matching in §4.4 exists because its widget passes a copied `Workspace` back; a model that keeps the handle needs none of it.
10. **`occupied` is unavailable on the generic backend.** Nothing in these protocols says which workspace a window is on. Consequences to raise with the owner rather than guess: `WS-14`'s "occupied" state never appears, and Smart auto-hide (`BAR-15`) cannot work (the reference's ends up always visible, §4.2). `ARCH-12` says a missing capability disables the dependent UI.
11. **`WS-10` Fixed mode and `WS-11` "including an empty one"** have no counterpart: the reference shows what exists. `create_workspace` is in the protocol behind a capability bit and without guarantees (§4.5). Whether to use it, and what a Fixed indicator with no workspace behind it does, is an open question.
12. **`AW-06` is new code** (§5.4): read `maximized` (0) and `fullscreen` (3) from the state array, send `set_`/`unset_maximized`. There is no way to learn that a compositor ignores maximise, so the "falls back to fullscreen where the compositor has no maximize" clause cannot be detected on the generic backend; decide a fixed behaviour. Right click is `close`.
13. **Refresh rate is new code** (§7): keep, per head, the name, enabled flag, mode objects with size and refresh, the current mode and the latest `done` serial. "Distinct refresh rates at the current resolution" = modes with the current mode's width and height, de-duplicated by refresh. To apply: one configuration naming **every** head, `set_mode` on the one head, `apply`, wait for the result, and on `cancelled` try again with the newer serial. Whether a head enabled without setting anything keeps its current properties must be verified on a real compositor before relying on it.
14. **Output power is new code.** `wlr-output-power-management-unstable-v1.xml` must be added to Shelly's `protocols/` from the wlr-protocols project; the reference does not carry it. Its interface was not read for this file. Decide whether `wlr-randr` remains as a fallback; the reference's exact invocation is in §8.
15. **Build.** Copy the rule of §2: `wayland-scanner client-header` and `private-code`, C sources, header as a dependency of the source. Take `ext-workspace-v1.xml` from the system `wayland-protocols` (set a minimum version that contains it; 1.47 in the build environment does) and the `wlr-*` files from `protocols/`. The vendored XML files carry their own licence headers: keep them and list them in `THIRD_PARTY_NOTICES.md` (`REF-21`).
16. **Log out on the generic backend** follows §1; the `uwsm` branch belongs to the Session parity file.

## Resolved in M1

Built on GDK's own connection (`ARCH-21`), without the reference's blocking roundtrips: ext-workspace-v1 (hidden workspaces skipped, every reported workspace counted as occupied, D66) and wlr-foreign-toplevel-management v3, whose `maximized` state and `set_maximized` requests Shelly uses for `AW-06` (D63). ext-foreign-toplevel-list and wlr-output-management are not bound yet: nothing in M1 needs them.
