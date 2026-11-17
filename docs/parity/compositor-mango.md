# Parity: Mango (MangoWM) compositor backend

Parity record (`REF-10`) for the Mango implementation of `CompositorBackend` (`ARCH-11` to `ARCH-13`): tags as workspaces per output (`MON-02`, `WS-10` to `WS-12`), active window (`AW-06`), output power (`PWR-11`), output modes (`BAT-03`) and log out (`SES-06`). It describes what Noctalia **5.5.0** does on Mango: its Unix-socket IPC, every command and reply the reference uses and how each is parsed. In 5.5.0 Mango is driven **only through its socket**; the `dwl-ipc` Wayland protocol is deliberately not used on Mango (§1, §15). Maximise, fullscreen, closing the active window, modes and refresh rate are **not in the reference**.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0) on 2026-11-17. All `path:line` citations are relative to that checkout.

Facts marked **[UPSTREAM]** are not from the reference. They come from Mango's own repository (`mangowm/mango`, branch `main`, files `docs/ipc.md` and `docs/bindings/keys.md`, fetched 2026-11-17 through a summarising fetch tool, so they are not verbatim). Mango is not installed on the development machine (`docs/OPEN_QUESTIONS.md`, P1); nothing here has been tried. **Check each [UPSTREAM] fact against the installed Mango** (`mmsg get …`, `mmsg watch …`, `mmsg dispatch …`) before relying on it.

The reference's code is the only description of the JSON shapes: upstream's `ipc.md` documents the commands but not the replies. Fields the reference does not read are therefore **unknown**, not absent.

## Files read

| File | Read | What it holds |
|---|---|---|
| `src/compositors/mango/mango_runtime.h`, `.cpp` | in full | Socket path, one-shot request, `dispatch` |
| `src/compositors/mango/mango_workspace_backend.h`, `.cpp` | in full | Watch stream, monitors, tags, clients, switching, reconnect |
| `src/compositors/mango/mango_output_backend.h`, `.cpp` | in full | Monitor power |
| `src/compositors/mango/mango_keyboard_backend.h`, `.cpp` | in full | Keyboard layout (not needed by Shelly) |
| `src/compositors/dwl/dwl_workspace_backend.h`, `.cpp` | in full | The `dwl-ipc` backend (not used on Mango) |
| `protocols/dwl-ipc-unstable-v2.xml` | in full | The `dwl-ipc` protocol |
| `src/compositors/wayland_workspaces.cpp`, `.h` | in full | Backend selection; release of `dwl-ipc` on Mango |
| `src/compositors/compositor_platform.cpp`, `.h` | in full | Active window, focused output, power, log out |
| `src/compositors/compositor_detect.cpp`, `.h` | in full | Detection |
| `src/shell/wayland/compositor_globals.cpp` | in full | Binding of the `dwl-ipc` global |
| `src/shell/wayland/wayland_toplevels.cpp` | in full | Matching the IPC's focused client to a toplevel handle |
| `src/shell/bar/bar.cpp` | lines 40 to 130 | Smart auto-hide |
| `docs/user/compositor-settings/mango.mdx` | in full | User-facing Mango configuration (no IPC content) |

## 1. Detection and transport

- **Detection.** Mango is detected when `MANGO_INSTANCE_SIGNATURE` is set and non-empty. It is the sixth variable checked, after `UMBRIEL_SOCKET`, `LABWC_PID`, `NIRI_SOCKET`, `HYPRLAND_INSTANCE_SIGNATURE` and `SWAYSOCK` (`src/compositors/compositor_detect.cpp:30-47`). Failing all of those, when `XDG_CURRENT_DESKTOP:XDG_SESSION_DESKTOP:DESKTOP_SESSION` contains `mango`, case-insensitively; `mango` is tested before `dwl` (`:12-26`, `:63-68`). The result is cached for the process (`:80-83`).
- **Transport.** The Unix socket, always. At start-up the Mango backend tries to connect (`src/compositors/wayland_workspaces.cpp:141-145`).
- **If the socket cannot be used** the reference logs `Mango detected but MANGO_INSTANCE_SIGNATURE socket IPC is missing or unusable` and falls back, in this order, to `ext-workspace-v1`, a Hyprland socket, a Sway socket. Neither the Mango socket nor `dwl-ipc` is tried again (`wayland_workspaces.cpp:146-151`, `:110-132`). If nothing is available there is no workspace backend.
- **`dwl-ipc` on Mango.** When the `zdwl_ipc_manager_v2` global is announced and the compositor is Mango, the reference releases the manager at once: "Mango exposes dwl-ipc for legacy clients; workspace state comes from Mango socket IPC only" (`wayland_workspaces.cpp:79-90`). So `dwl-ipc` is used for a plain dwl (desktop hint contains `dwl`) and as a late fallback on unrecognised compositors, never on Mango (`:152-157`, `:123-126`).
- **No metadata backend, no focused-output backend, no overview tracking** exist for Mango (`src/compositors/compositor_platform.cpp:405`, `:421`); the Mango backend supplies everything itself.

## 2. Socket and framing

- **Path:** the value of `$MANGO_INSTANCE_SIGNATURE` **is** the socket path. It is accepted only if `stat()` says it is a socket (`src/compositors/mango/mango_runtime.cpp:13-18`, `:132-138`). **[UPSTREAM]** confirms the variable holds the socket path. The path is resolved once and cached (`:126-130`); nothing calls `refresh()`.
- **Type:** `AF_UNIX`, `SOCK_STREAM | SOCK_CLOEXEC` (`:38`). A path of 108 bytes or more is rejected (`:45-48`).
- **Request framing:** the command as plain text followed by one `\n`. Requests are **not JSON** (`:56-57`). Sent with `send(…, MSG_NOSIGNAL)` (`:60`).
- **Reply framing:** one JSON document on one line. The reference reads until it has a `\n` or the peer closes, keeps the text before the first `\n`, and parses it (`:71-106`). An empty reply, a read error or invalid JSON is "no answer".
- **Watch framing:** one JSON document per line, pushed by Mango for as long as the connection stays open (`src/compositors/mango/mango_workspace_backend.cpp:354-389`).

## 3. Connections

| Connection | Lifetime | Used for |
|---|---|---|
| Watch | Persistent, one | `watch all-monitors`; read-only after the first line |
| Request | A new connection per command, closed after one reply line | `get …`, `dispatch …` |

A `dispatch` or `get` never goes over the watch connection (`mango_runtime.cpp:32-107`).

## 4. Commands the reference sends

Each is the exact text, followed by `\n`.

| Command | Reply the reference expects | Evidence |
|---|---|---|
| `watch all-monitors` | A stream of lines, §5 | `mango_workspace_backend.cpp:324` |
| `get all-clients` | `{"clients":[…]}`, §6 | `mango_workspace_backend.cpp:420-440` |
| `get keyboardlayout` | `{"layout":"<name>"}` | `src/compositors/mango/mango_keyboard_backend.cpp:19-29` |
| `dispatch view,<N>` | `{"success":true}` | `mango_workspace_backend.cpp:133` |
| `dispatch viewcrossmon,<N>,<monitor>` | `{"success":true}` | `mango_workspace_backend.cpp:130`, `:139` |
| `dispatch focusid client,<id>` | `{"success":true}` | `mango_workspace_backend.cpp:225-229` |
| `dispatch sleep_monitor,<monitor>` | `{"success":true}` | `src/compositors/mango/mango_output_backend.cpp:23` |
| `dispatch wakeup_monitor,<monitor>` | `{"success":true}` | same |
| `dispatch switch_keyboard_layout` | `{"success":true}` | `mango_keyboard_backend.cpp:9` |

`MangoRuntime::dispatch(command)` sends `"dispatch " + command` and returns true only when the reply is a JSON object whose `success` is the boolean `true` (`mango_runtime.cpp:109-118`). Any other field of the reply is unknown. What a failed dispatch looks like (`{"success":false}`, an error text, or nothing) is **NOT FOUND**: the reference treats everything else as failure.

One command is run as a **program**, not over the socket: `mmsg dispatch quit` (§12).

**[UPSTREAM]** general form: `dispatch <func_name>,[args...] [client,<id>]`; the optional `client,<id>` targets a client by id, and without it the command acts on the current client. Documented `get` targets include `all-monitors`, `all-clients`, `all-tags`, `monitor <name>`, `focusing-client`, `client <id>`, `tags <mon>`, `keyboardlayout`, `version`; documented `watch` targets include `all-monitors`, `all-tags`, `all-clients`, `monitor <name>`, `focusing-client`, `tags <mon_name>`.

## 5. The watch stream: `watch all-monitors`

### Opening it

`openWatchSocket()` (`mango_workspace_backend.cpp:300-337`): `socket()`, blocking `connect()`, send `watch all-monitors\n`, then set `O_NONBLOCK`. On success `connectSocket()` immediately runs one `get all-clients` and the focus pass of §7 (`:114-126`).

Whether Mango sends a first snapshot right after `watch`, or only on the next change, is **NOT FOUND**: the reference does not wait for one and has no code for a line acknowledging the command. Until the first line arrives the backend reports itself available with no monitors, so no workspaces. A line without a `monitors` array is ignored (`:403-406`), so an acknowledgement line would be harmless.

### Message

Every line the reference acts on is an object with a `monitors` array. Each message **replaces the whole monitor table** (`:408-417`). Only these fields are read (`:578-626`):

```json
{"monitors":[
  {"name":"eDP-1","active":true,"x":0,"y":0,"width":1920,"height":1080,
   "active_client":{"id":375,"title":"…","appid":"foot"},
   "tags":[{"index":1,"is_active":true,"is_urgent":false,"client_count":2},
           {"index":2,"is_active":false,"is_urgent":false,"client_count":0}],
   "active_tags":[1]}
]}
```

The values are illustrative; the names and types are the reference's.

| Field | Type as parsed | Meaning in the reference | Line |
|---|---|---|---|
| `monitors[].name` | string | Key of the monitor table; entries with an empty name are dropped. Compared with `wl_output.name` | `:584`, `:411-413` |
| `monitors[].active` | bool | The selected (focused) monitor | `:585` |
| `monitors[].x`, `.y`, `.width`, `.height` | integer | Stored, not used | `:586-589` |
| `monitors[].active_client` | object, optional | The focused client on that monitor | `:591-596` |
| `active_client.id` | string, or a number turned into decimal text | Joined with `get all-clients` | `:593`, `:50-65` |
| `active_client.title` | string | Flattened to one line (`lib/util/string_utils.h:39-60`) | `:594` |
| `active_client.appid` | string | Note the spelling: `appid`, not `app_id` | `:595` |
| `monitors[].tags` | array of objects | One entry per tag; non-objects skipped | `:598-612` |
| `tags[].index` | integer | Tag number. The code assumes it starts at 1 (`:570`) | `:606` |
| `tags[].is_active` | bool | Tag is in view | `:607` |
| `tags[].is_urgent` | bool | | `:608` |
| `tags[].client_count` | integer | Occupied when > 0 | `:609` |
| `monitors[].active_tags` | array of integers | Overrides `is_active`, see below | `:614-619` |

Parsing helpers (`:26-85`): a missing or wrongly typed string is empty; a missing integer is 0; a bool is true only if it is the JSON `true`; a tag array keeps unsigned numbers and signed numbers > 0.

**`active_tags` rule** (`:614-619`): if the array is non-empty and is not exactly `[0]`, each tag's `active` becomes "its `index` is in `active_tags`", replacing `is_active`. An empty array, or `[0]`, leaves `is_active` as it was.

```cpp
const auto activeTags = jsonTagArray(json, "active_tags");
if (!activeTags.empty() && (activeTags.size() != 1 || activeTags.front() != 0))
  for (auto& tag : state.tags) tag.active = std::ranges::contains(activeTags, tag.index);
```

### Reading

`readWatchSocket()` (`:354-389`): `recv` 8192 bytes at a time with `MSG_DONTWAIT`, split on `\n`, handle each line, and keep going **until the socket is empty**. Only then, if at least one line carried `monitors`, run one `get all-clients`, the focus pass, and notify. The comment explains why: "Mango drops watch clients whose send buffer fills up, so the socket must not sit unread behind one request per push" (`:383-385`). A valid line always counts as a change, even when identical to the last one (`:416-417`). The read buffer has no size limit.

## 6. Clients: `get all-clients`

Reply: an object with a `clients` array; anything else is ignored and the previous list kept (`mango_workspace_backend.cpp:420-440`). Only these fields are read (`:628-650`):

```json
{"clients":[{"id":375,"title":"…","appid":"foot","monitor":"eDP-1","tags":[1],"is_focused":true,"x":10,"y":40}]}
```

| Field | Type as parsed | Use |
|---|---|---|
| `id` | number → decimal text | Window id; target of `focusid client,<id>` |
| `title` | string, flattened to one line | |
| `appid` | string | |
| `monitor` | string | Monitor name, matched against `monitors[].name` |
| `tags` | array of integers > 0 | Tag numbers the client is on (a client can be on several) |
| `is_focused` | bool | Fallback for finding the focused client |
| `x`, `y` | integer | Taskbar ordering only |

Whether a client reports a maximised, fullscreen or urgent state is **unknown**: the reference reads none.

## 7. Tag and workspace model

Mango is dwl-like: each monitor has its own set of tags; several tags can be in view at once; a client can carry several tags. The reference turns **each tag of a monitor into one workspace**.

| Workspace field | Value | Evidence |
|---|---|---|
| `id` | the tag number as text, for example `"3"` | `mango_workspace_backend.cpp:566-576` |
| `name` | the same text | same |
| `coordinates` | `[index − 1]` | same |
| `index` | the tag number | same |
| `active` (focused) | the tag's active flag after §5 and the two adjustments below | same |
| `urgent` | `is_urgent` | same |
| `occupied` | `client_count > 0` | `:609` |
| output | the monitor whose `name` equals the bar output's `wl_output.name` | `:535-542`; `compositor_platform.cpp:634`, `:1948-1958` |

- **Per output** (`MON-02`): `forOutput(output)` returns the tags of the monitor named like that output, in the order of the `tags` array; with no output it returns the selected monitor's tags (`:158-170`). An output whose name is not in the table has no workspaces.
- **Selected monitor:** the first with `active: true`; if none, an arbitrary entry of the table (`:517-533`).
- **Order:** the order Mango sent. The reference does not sort.
- **More than one active tag on an output is normal** and is passed through.
- **Ids are not unique across outputs**: every monitor has a tag "1".
- **Smart auto-hide** (`BAR-15`): "the active workspace has windows" is decided from the client list: one entry per client per tag it carries, on the monitor of that output, keyed by the tag number (`mango_workspace_backend.cpp:197-223`), compared with the **first** active workspace of the output only (`src/shell/bar/bar.cpp:93-122`). With no client entries at all it falls back to `occupied`. Mango's overview does not pin the bar visible, because no overview state exists (below).

### Focus pass (`syncFocusedClientTags`, `:442-505`)

For each monitor: find its focused client, first by `active_client.id` among the clients on that monitor, else the first client there with `is_focused`. Mark the tags that client is on.

Then one adjustment: **if every tag of the monitor is active**, which is how Mango's overview appears ("the overview mode is equivalent to viewing all tags", `:480-481`), only the tags of the focused client stay active; if there is no focused client, only the first tag does. Without this, every workspace would show as focused while the overview is open.

The overview itself is not reported as an overview state (`compositor_platform.cpp:421`, `:1870-1872`).

## 8. Switching tags

- With a known output: `dispatch viewcrossmon,<N>,<monitor>` where `<monitor>` is the output's `wl_output.name` (`mango_workspace_backend.cpp:136-143`).
- With no output: the same using the selected monitor's name, or `dispatch view,<N>` if no monitor is known (`:128-134`).
- `<N>` from a `Workspace`: `coordinates[0] + 1` when coordinates exist, else the id (or name) parsed as a whole positive decimal (`:145-151`, `:544-564`).
- **Empty tags:** nothing special is done. Tags exist whether or not they hold clients, so `view` reaches an empty one. The reference shows exactly the tags Mango lists; it never asks for a tag that is not listed.
- **[UPSTREAM]** `view` takes `mask[,synctag]` ("View tag(s)"); `viewcrossmon` takes `mask,monitor_spec` ("View specified tag(s) on specified monitor"). The reference passes the plain tag number as the mask.
- Previous and next (`workspace-switch`): the platform picks the neighbour of the first active workspace in the list and activates it; it stops at the ends (`src/app/application_ipc.cpp:376-415`).

## 9. Active window

`CompositorPlatform::activeToplevel()` on Mango (`compositor_platform.cpp:851-871`):

1. Take the selected monitor (`active: true`) and map it to a `wl_output` by name (`mango_workspace_backend.cpp:274-286`). If there is none, fall back to the generic rule (the activated `wlr-foreign-toplevel` handle, `compositor_platform.cpp:893`).
2. Take that monitor's `active_client` `title` and `appid` (`:288-298`).
3. Both empty → **no active window**.
4. Otherwise look for a `zwlr_foreign_toplevel_handle_v1` with exactly that title and app id, preferring one on the selected output, then an activated one, then the most recently changed (`src/shell/wayland/wayland_toplevels.cpp:120-148`). If found, use it (it carries the handle needed to close the window).
5. If not found, return title and app id with no handle; identifier `appid + ":" + title`.

The active window's output is the selected monitor (`compositor_platform.cpp:904-908`). The focused output used for IPC-opened panels (`IPC-02`) is the same (`:775-779`).

## 10. Maximise, fullscreen, close

**NOT FOUND.** The reference sends no such dispatch. Searched `src/` for `togglefullscreen`, `togglemaximize`, `killclient`, `set_maximized`, `set_fullscreen` and, case-insensitively, `maximi[sz]e`: no match. Its active window widget has no click actions. Closing exists only for taskbar and dock entries, through `zwlr_foreign_toplevel_handle_v1.close` when a handle was matched (`compositor_platform.cpp:1146-1160`).

What Mango offers **[UPSTREAM]** (`docs/bindings/keys.md`):

| Purpose | Command | Upstream description |
|---|---|---|
| Toggle maximise | `dispatch togglemaximizescreen` | "Maximize window (keep decoration/bar)" |
| Toggle fullscreen | `dispatch togglefullscreen` | "Toggle fullscreen" |
| Close | `dispatch killclient` | "Close the focused window"; with the argument `force` it sends `SIGKILL` |
| Any of them on a given client | append ` client,<id>` | From the general form in §4 |

These act on the focused client, which is what `AW-06` wants. None has been tried.

## 11. Output power

`compositors::mango::setOutputPower(runtime, wayland, on)` (`mango_output_backend.cpp:12-27`):

- For **each** output: `dispatch sleep_monitor,<name>` (off) or `dispatch wakeup_monitor,<name>` (on), one blocking request per output. `<name>` is `wl_output.name`.
- The list of names is **remembered for the life of the process** and only grows: an output that disappeared while asleep is still sent `wakeup_monitor`.
- Returns true only if at least one name is known and every dispatch reported success.
- Mango is the one backend flagged "per-output targeted": when an output appears later, the last requested power state is sent again so the newcomer matches (`compositor_platform.cpp:369-375`, `:1916-1925`).
- A failed "off" is still remembered as off (`:1821-1834`).
- **Who turns screens back on:** the reference, on resume from idle (`src/config/config_types.cpp:243-248`; `src/app/application_ipc.cpp:786-789`), with `wakeup_monitor`.
- **[UPSTREAM]** `sleep_monitor`: "Shutdown monitor power but not remove"; `wakeup_monitor`: "Turn on monitor power"; both take a `monitor_spec`. `disable_monitor` and `enable_monitor` remove and add the monitor and are not what the reference uses.

## 12. Log out

`CompositorPlatform::requestSessionExit()` (`compositor_platform.cpp:1771-1819`):

1. If the command `uwsm` exists and `uwsm check is-active compositor-only` exits 0 within 2000 ms: run `uwsm stop` detached and return.
2. Otherwise, on Mango: run the program **`mmsg dispatch quit`**, detached, if `mmsg` is on `PATH` (`:1798-1799`; `src/system/process.cpp:1009-1020`). The socket is not used for this.
3. There is no further fallback on Mango: if `mmsg` is missing the action fails. The `loginctl`/`systemctl` fallback is not reached.

It runs on a detached worker thread (`src/shell/session/session_action_runner.cpp:211-221`, `:263-266`). **[UPSTREAM]** `quit`: "Exit mangowm". `dispatch quit` over the socket should be equivalent, with the caveat that Mango may exit before replying; this was not tried.

## 13. Refresh rate and modes

**NOT FOUND.** The reference reads `width` and `height` of a monitor and uses neither; it reads no mode list and sets no mode. **[UPSTREAM]** `docs/bindings/keys.md` lists no dispatch that sets a mode, resolution or refresh rate, and `docs/ipc.md` does not document the fields of `get monitor <name>` or `get all-monitors`. `BAT-03` row 4 on Mango is new code. Whether Mango supports `wlr-output-management` (the route the generic backend would take, `compositor-generic.md` §7) was not checked.

## 14. Reconnect

- The watch connection is the only one that persists. `POLLHUP | POLLERR | POLLNVAL`, a `recv` of 0 bytes, or an error other than `EINTR`/`EAGAIN` closes it, logs `Mango IPC workspace socket lost (<reason>), reconnecting`, and notifies listeners (`mango_workspace_backend.cpp:258-272`, `:347-352`, `:369-379`).
- Retry interval: a fixed **2 s**, no backoff (`:24`, `:119`, `:350`).
- While disconnected the backend reports itself unavailable, but the **last monitors, tags and clients are kept** and still returned (`:106`, `:339-345`). They are cleared only at shutdown (`:231-236`).
- On reconnect: `get all-clients`, the focus pass, notify (`:114-126`, `:258-264`).
- Retrying happens only because the Mango backend is the active one. If the first connection at start-up failed and a fallback was chosen (§1), the Mango socket is never tried again (`wayland_workspaces.cpp:258-272`).
- The socket path is not re-read.

## 15. The `dwl-ipc` protocol (not used on Mango)

Recorded because the task named it and because Mango still exposes it; **do not build on it for Mango**.

- Global `zdwl_ipc_manager_v2`, bound at version **2 without clamping** to the advertised version (`src/shell/wayland/compositor_globals.cpp:15`, `:53-64`).
- Manager events: `tags(amount)`, `layout(name)` (`protocols/dwl-ipc-unstable-v2.xml:46-60`). One `zdwl_ipc_output_v2` per `wl_output` through `get_output` (`:38-44`; `src/compositors/dwl/dwl_workspace_backend.cpp:305-320`).
- Output events used: `active(uint)`, `tag(tag, state, clients, focused)`, `title(string)`, `appid(string)`, `frame` (`dwl_workspace_backend.cpp:27-86`). `active`, `title` and `appid` are held until `frame`; `tag` is applied at once; `frame` notifies (`:207-303`).
- Tag state is a bitmask: `active` = 1, `urgent` = 2 (`dwl-ipc-unstable-v2.xml:74-78`). Occupied is `clients > 0`. `tag` is zero-based; the workspace id is `tag + 1` (`dwl_workspace_backend.cpp:243-273`, `:372-382`).
- Switch: `set_tags(1 << tag, 0)` (`:116-129`; XML `:146-150`).
- Version 2 also defines requests `quit` ("Quit mango") and `dispatch(dispatch, arg1 … arg5)` and events `fullscreen`, `floating`, `x`, `y`, `width`, `height`, `last_layer`, `kb_layout`, `keymode`, `scalefactor` (XML `:166-248`). The reference uses none of the requests and ignores those events.

## 16. Threading and I/O

- Single-threaded `poll()` loop. The watch socket is a poll source; the reconnect delay is the poll timeout (`mango_workspace_backend.cpp:247-256`; `compositor_platform.cpp:1393-1437`).
- The watch socket is non-blocking for reads, but **connecting and sending `watch all-monitors` are blocking**.
- **Every `get` and `dispatch` is a blocking round trip on the main thread, with no timeout** (`mango_runtime.cpp:32-107`). That includes the `get all-clients` after every batch of pushes, one dispatch per output for power, and one per workspace click.
- Log out runs on a worker thread, as a spawned program.

## 17. Dropped, and why

| Reference feature | Why |
|---|---|
| `get keyboardlayout`, `switch_keyboard_layout` | No layout widget (§1.3 of the requirements); `OSD-03` drops the layout OSD |
| `focusid client,<id>`, client positions, app ids per tag | Taskbar, dock and window switcher are non-goals (§1.3) |
| Fallback from Mango to a Hyprland or Sway socket | Those backends are chosen by detection in Shelly (`ARCH-12`); a Mango without a socket falls to the generic backend |
| `dwl-ipc` backend | Not used on Mango; plain dwl is not a first-class compositor (§1.4 of the requirements names Hyprland, niri and MangoWM) and would get the generic backend |
| `uwsm` branch of log out | Kept or dropped with the Session parity file (`SES-06`), not here |

## 18. Edge cases to test

- `MANGO_INSTANCE_SIGNATURE` set to a path that is not a socket; the variable unset but the desktop hint says Mango.
- No line arrives after `watch all-monitors` until something changes.
- Mango restarted while Shelly runs (`ARCH-13`): stale tags are not shown as live for ever; reconnect within 2 s.
- Two tags in view on one output; a client on two tags.
- Mango's overview (all tags active): one workspace shown as focused, not all.
- Two monitors: each bar shows its own tags; the same tag number active on both.
- A monitor unplugged while asleep, then "on" requested.
- `active_tags` equal to `[0]`, empty, and missing.
- A client whose title contains a newline.
- A burst of pushes: one client query afterwards, not one per push.
- `mmsg` not installed and log out requested.

## Notes for the port

1. **Socket only.** Do not bind `dwl-ipc` on Mango. If the socket is missing, Shelly's generic backend takes over (`ARCH-12`).
2. **The JSON shapes above are the reference's reading, not a specification.** Capture real `mmsg get all-monitors`, `mmsg get all-clients` and `mmsg watch all-monitors` output from the Mango version Shelly targets and put it in the tests before writing the parser. In particular settle: whether `watch` sends an initial snapshot (if not, send `get all-monitors` once on connect, an upstream-documented command the reference does not use); the reply to a failed `dispatch`; whether `tags[].index` starts at 1.
3. **`AW-06` is new code.** `togglemaximizescreen`, `togglefullscreen` and `killclient` are from upstream's documentation, untested. Mango has a maximise, so the fullscreen fallback of `AW-06` should not be needed. Acting on the focused client needs no id; the reference's title-and-app-id match to a toplevel handle (§9) is then unnecessary.
4. **`BAT-03` refresh rate on Mango has no known route** (§13). Per `ARCH-12` the row hides when the capability is missing. Do not invent a dispatch.
5. **`WS-10` Fixed mode with N larger than Mango's tag count** is undefined: the reference shows only the tags Mango lists. What `view,<N>` does for a tag that does not exist was not checked. Raise it rather than guess.
6. **Several active tags per output** must not break the widget: `WS-14` resolves state per workspace, so more than one may be "focused".
7. **No blocking I/O on the main loop** (`NFR-01`). Make `get` and `dispatch` asynchronous with a timeout. Keep the reference's ordering rule: drain the watch socket completely, then issue **one** client query.
8. **Is the client query needed at all?** In the reference `get all-clients` serves the taskbar and the overview adjustment of §7. Shelly needs occupancy (already in `client_count`) and the active window (already in `active_client`). Only the "all tags active" adjustment uses the client list; `active_client` plus that client's tags would be enough if the monitor message carried them, which is unknown. Decide after looking at real output.
9. **Output power is per output and remembers names.** Keep the grow-only name list and the re-send on hot-plug; both exist because of real failures (an output that vanishes while asleep).
10. **Reconnect** every 2 s is fine (`NFR-02` allows a retry timer while the peer is away), but mark the backend unavailable and tell dependent UI, instead of serving stale tags as the reference does (`NFR-04`).
11. **Output matching is by name**: `monitors[].name` against `gdk_monitor_get_connector()`.
12. **Log out:** `mmsg dispatch quit` as a program is what the reference does. Sending `dispatch quit` on the socket avoids depending on `mmsg` being installed, but is a small departure; record whichever is chosen.
13. **A JSON parser is a new dependency** (the reference uses nlohmann/json, `meson.build:89`); record it in `docs/DECISIONS.md`.

## Resolved in M1

Implemented as described here, with workspace ids `<monitor>:<tag>` (D68), the client list fetched once per burst of the watch stream, and maximize and close through `togglemaximizescreen` and `killclient` (D63, untried: V2). Refresh rate: no known route; it waits for `BAT-03` (M3).
