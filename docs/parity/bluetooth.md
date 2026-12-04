# Parity: Bluetooth widget, panel and service

Parity record for `BTW-01` and `BTW-02` (`REF-10`): the bar widget, the Bluetooth panel, and the Bluetooth service on BlueZ with its pairing agent. The OSD's Bluetooth kind (`OSD-02`) is noted only; it belongs to the OSD parity file (M5).

The reference has **no Bluetooth panel**. Its widget opens the control center on its Bluetooth tab (`docs/parity/REFERENCE.md`), and that tab is what Shelly ports into a panel near the widget (`BTW-02`), as `docs/parity/network.md` did for Wi-Fi. Nothing here is decided yet; the proposals are in "Points to decide".

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout.

| File | Read | What it holds |
|---|---|---|
| `src/dbus/bluetooth/bluetooth_service.h`, `.cpp` | in full | Service: state, ObjectManager handling, actions, connect pass, notifications, UPower battery fallback |
| `src/dbus/bluetooth/bluetooth_agent.h`, `.cpp` | in full | `org.bluez.Agent1` object and its registration |
| `src/dbus/bluetooth/bluetooth_uuid_names.h`, `.cpp` | in full | Service UUID → SIG name, for the service-authorisation prompt |
| `src/shell/bar/widgets/bluetooth_widget.h`, `.cpp` | in full | Bar widget: glyph, label, tooltip, visibility |
| `src/shell/bar/widgets/bluetooth_widget_definition.cpp` | in full | The widget's six settings and when the GUI shows them |
| `src/shell/bar/glyph_value_definition.h` | in part (the `glyph_position`, `peek`, `peek_delay_ms` fields) | Ranges of the shared glyph-and-value fields |
| `src/shell/control_center/tabs/bluetooth_tab.h`, `.cpp` | in full | The panel to port |
| `src/shell/bar/widget_gesture_defaults.cpp` | bluetooth entry (lines 32–34) | Default clicks |
| `src/shell/bar/widget_action_dispatcher.cpp` | `run()` | A gesture action is an IPC command line |
| `src/config/config_types.h` | `BluetoothConfig`, `OsdKindsConfig`, `kBarRevealDelayMs` | Defaults of `[bluetooth]`, `[osd.kinds]`, peek delay |
| `src/config/schema/config_schema_system.cpp`, `config_schema_notifications.cpp` | `bluetoothSchema()`; `osdKindsSchema()` | Keys |
| `src/app/application_services.cpp` | lines 1270–1295 (resume), 1350–1370 (UPower), 1465–1528 (service and agent set-up) | Wiring, resume re-sync, panel opened by the agent |
| `src/app/application_events.cpp` | `onBluetoothStateChangedForEvents` | When the OSD and hooks fire |
| `src/app/application_ipc.cpp`, `application_internal.h` | the Bluetooth lines; `bluetoothOsdContent` | IPC feedback OSD, OSD content |
| `src/system/rfkill_helper.h`, `.cpp` | header in full; `.cpp` in part (type mapping, lines 50–254) | Soft-block read and clear |
| `src/dbus/upower/upower_service.cpp` | `peripheralBatteryForSerial`, `isPeripheralBattery` | Battery fallback |
| `lib/render/text/glyph_registry.cpp` | in part (lines 1–30, 95–125; lookup by search) | Device glyph aliases |
| `lib/ui/controls/collapsible.h`, `.cpp` | skimmed | The expandable device row |
| `src/shell/settings/widget_settings_registry.cpp`, `settings_registry_services.cpp`, `settings_registry_notifications.cpp` | Bluetooth lines | Reference Settings GUI grouping |
| `docs/user/bar/widgets/bluetooth.mdx`, `docs/user/services/bluetooth.mdx` | in full | User documentation |
| `docs/user/control-center/index.mdx` | "Bluetooth" section | The tab, trust and "Trust and allow" |
| `docs/user/ipc/system-controls.mdx`, `docs/user/configuration/shell.mdx`, `docs/user/bar/widgets/index.mdx` | Bluetooth rows; OSD paragraph; peek paragraph | IPC, OSD, peek |
| `example.toml` | `[bluetooth]` (lines 336–340), `[osd.kinds]` (250), hooks (593–594) | Defaults |
| `assets/translations/en.json` | every key containing `bluetooth`, and the widget-setting labels | UI strings |
| `tests/bluetooth_uuid_names_test.cpp` | in full | Pinned UUID labels |
| `tests/bluetooth_property_integration_test.cpp`, `bluetooth_connect_pass_integration_test.cpp` | comments only | Behaviour the reference pins |

**Not read:** `src/dbus/system_bus.*`, the panel manager and control-center shell, the spinner control, the bodies of the two integration tests, `src/shell/control_center/shortcut_registry.cpp` beyond a search (the shortcut is dropped). BlueZ itself was not read; statements about BlueZ's own behaviour are marked as such and must be checked against the BlueZ D-Bus API documents during the port.

## Settings

### Reference: `[widget.bluetooth]`

Defaults are the member initialisers of `BluetoothWidget::Options` (`bluetooth_widget.h:14-21`); keys and visibility from `bluetooth_widget_definition.cpp`.

| Key | Type | Default | Range | Reference GUI shows it | Shelly |
|---|---|---|---|---|---|
| `show_label` | bool | `false` | — | always | **Kept**, `widget.bluetooth.show_label = false`. Label rules: point 6 |
| `glyph_position` | string | `"before"` | `before`, `after` | when `show_label` | `REF-11` keeps it; **proposed: drop** (point 2). If kept: `widget.bluetooth.glyph_position` |
| `peek` | bool | `false` | — | when `show_label` | Same as `glyph_position` (point 2) |
| `peek_delay_ms` | int | `100` (`kBarRevealDelayMs`) | 0 to 2000, step 25 | when `show_label` and `peek` | Same (point 2) |
| `hide_when_adapter_off` | bool | `false` | — | only while `hide_when_no_connected_device` is off (it is inert then) | **Proposed: drop** (point 3). If kept: `widget.bluetooth.hide_when_adapter_off` |
| `hide_when_no_connected_device` | bool | `false` | — | always | **Proposed: drop** (point 3). If kept: `widget.bluetooth.hide_when_no_connected_device` |

Plus `widget.bluetooth.visible = true` (`WGT-01`, already in the schema).

The keys every reference widget has (`type`, `enabled`, `scale`, `font_scale`, `font_family`, `font_weight`, `color`, `icon_color`, `custom_label`, `show_glyph`, `anchor`, `interactive`, `show_tooltip`, `scroll_repeat`, `enable_scroll`, `capsule*`, `actions`) are dropped for the reasons given in `docs/parity/clock.md` ("Keys every reference widget has"). Bluetooth has no `font_weight` requirement, so it uses the bar's weight (`WGT-02`).

### Reference: `[bluetooth]`

| Key | Type | Default | Meaning | Shelly |
|---|---|---|---|---|
| `connect_when_enabled` | bool | `false` | When the adapter powers on, at startup and after resume, connect each paired, trusted, disconnected device, one at a time | **Kept**, `widget.bluetooth.connect_when_enabled = false` (Appendix A: "`[widget.bluetooth]` visible + reference keys"). M3 |
| `connection_notifications` | bool | `false` | Notify when a device connects or disconnects without the user acting in the shell, or a connect the user started fails | **Kept**, `widget.bluetooth.connection_notifications = false`. Needs toasts: milestone M5 in `milestone_of()`, hidden in Settings until then (D86) |

Names and defaults are the reference's (§2.2); only the table moves, because Shelly has no Services page and `WGT-05` puts widget settings on the widget's sub-page (as `CLW-03` does for clipboard).

### Reference: elsewhere

| Key | Default | Shelly |
|---|---|---|
| `[osd.kinds] bluetooth` | `true` | Kept by `OSD-02`; recorded in the OSD parity file (M5) |
| `[hooks] bluetooth_enabled`, `bluetooth_disabled` | unset | Dropped: hooks are a non-goal (§1.3) |
| `[[control_center.shortcuts]] type = "bluetooth"` | in the default list | Dropped: control center is a non-goal |

### Settings page (`REF-12`, `WGT-05`)

The reference's GUI puts the widget's own keys in the widget's settings and the `[bluetooth]` pair under Services › Bluetooth. Shelly's sub-page Bar › Widgets › Bluetooth therefore has two groups (D29 names): **Display** (the widget keys that are kept) and **General** (`connect_when_enabled`; `connection_notifications` from M5). Labels and descriptions from `en.json`, in Shelly's sentence case: "Show label" / "Show the widget's text label" (Shelly: "Show the name of the connected device"); "Connect devices when Bluetooth turns on" / "Connect paired, trusted devices when Bluetooth turns on, at startup, and after resume"; "Device connection notifications" / "Show a notification when a Bluetooth device connects or disconnects on its own, or when a connection you start fails".

## Service

### State

`BluetoothState` (`bluetooth_service.h:57-68`) and `BluetoothDeviceInfo` (`:38-55`).

| Field | Source | Shelly |
|---|---|---|
| `adapterPresent` | An `Adapter1` object was adopted | Kept; false means `WGT-03` |
| `powered` | `Adapter1.Powered` | Kept |
| `rfkillSoftBlocked` | Any `bluetooth` rfkill switch soft-blocked, or `Adapter1.PowerState == "off-blocked"` | Kept |
| `discoverable` | `Adapter1.Discoverable` | Kept if the Discoverable switch is (point 4) |
| `pairable` | `Adapter1.Pairable` | Dropped: read but never shown or used |
| `discovering` | `Adapter1.Discovering` | Kept |
| `adapterName` | `Adapter1.Alias`, else `Name` | Dropped: read but never shown |
| device `path`, `address`, `alias`, `kind` | `Device1` | Kept |
| `paired`, `trusted`, `connected` | `Device1.Paired`, `Trusted`, `Connected` | Kept |
| `connecting` | Local: set when Connect or Pair is sent, cleared on `Connected = true` or on the error reply; survives a re-sync | Kept |
| `rssi`, `hasRssi` | `Device1.RSSI` (int16) | Kept |
| `batteryPercent`, `hasBattery`, `batteryFromUPower` | `Battery1.Percentage`, else UPower | Kept |

Only the **first adapter** is adopted: at startup the first in object-path order (normally `/org/bluez/hci0`), later the first one to appear while none is adopted. Devices are **not** filtered by adapter (point 13).

### Device name

`Device1.Alias`, else `Name`, else the address, else "Unknown device" (`bluetooth_service.cpp:184-242`). BlueZ itself already falls back from Alias to Name to the address written with dashes (BlueZ behaviour, not checked here), so a device that advertises no name appears under its address.

### Device type and glyph

Kind from `Device1.Icon` first (`classifyIcon`, `:55-86`); if that gives Unknown, from `Device1.Class` (`classifyClass`, `:88-131`). BlueZ derives `Icon` from the Class of Device or, for LE devices, from the Appearance (BlueZ behaviour), so `Icon` decides in practice. Glyph from `glyphFor` (`bluetooth_tab.cpp:31-61`), resolved through `glyph_registry.cpp:107-119`; every font name below is an outline glyph present in `assets/tabler.ttf`.

| Kind | `Icon` values | Class of Device (major / minor) | Reference name | Font glyph |
|---|---|---|---|---|
| Headset | `audio-headset` | 0x04 / 0x01, 0x02 | `bluetooth-device-headset` | `headset` |
| Headphones | `audio-headphones` | 0x04 / 0x06, and any other A/V minor | `bluetooth-device-headphones` | `headphones` |
| Earbuds | — (never assigned) | — | `bluetooth-device-earbuds` | `device-airpods` |
| Speaker | `audio-card`, `audio-speakers` | 0x04 / 0x05, 0x07 | `bluetooth-device-speaker` | `device-speaker` |
| Microphone | — | 0x04 / 0x04 | `bluetooth-device-microphone` | `microphone` |
| Mouse | `input-mouse` | 0x05 / `minor & 0x0F == 0x02` (see point 12) | `bluetooth-device-mouse` | `mouse-2` |
| Keyboard | `input-keyboard` | 0x05 / `minor & 0x0F == 0x01` (see point 12) | `bluetooth-device-keyboard` | `bluetooth` (point 14) |
| Phone | `phone` | 0x02 | `bluetooth-device-phone` | `device-mobile` |
| Computer | `computer` | 0x01 | `device-laptop` | `device-laptop` |
| Gamepad | `input-gaming` | 0x08 (Toy) | `bluetooth-device-gamepad` | `device-gamepad-2` |
| Watch | — | 0x07 (Wearable) | `bluetooth-device-watch` | `device-watch` |
| TV | `video-display` | 0x04 / 0x0A, 0x0B | `bluetooth-device-tv` | `device-tv` |
| Unknown | anything else | anything else | `bluetooth-device-generic` | `bluetooth` |

`minor` here is `(Class >> 2) & 0x3F`, major `(Class >> 8) & 0x1F`. A later property change re-classifies only when it carries `Icon` or `Class`.

### Battery

- **BlueZ first:** `Battery1.Percentage` (byte), read only while the device is connected; it wins over UPower (`:245-260`). BlueZ offers `Battery1` for devices with the GATT Battery Service or a registered battery provider (BlueZ behaviour).
- **UPower fallback:** a UPower device that is present, battery-capable, not the laptop battery and not a UPS, whose `Serial` equals the Bluetooth address ignoring case; percentage rounded and clamped to 0–100 (`:1021-1053`; `upower_service.cpp:214-219`, `728-738`). Re-applied on every device update and whenever UPower reports a device change (`application_services.cpp:1362-1363`).
- Disconnecting, or `Battery1` going away, clears the battery.

### Actions

All are asynchronous D-Bus calls (`callMethodAsync`, `setPropertyAsync`). Signatures are under "Implementation notes".

| Action | Reference behaviour |
|---|---|
| Power on | Clear the rfkill soft block of **every** Bluetooth switch (`RFKILL_OP_CHANGE_ALL` on `/dev/rfkill`; skipped when none is blocked). A hard block or a failed write is logged and the `Powered` write goes ahead anyway. Then set `Adapter1.Powered = true` (`:592-640`). |
| Power off | `StopDiscovery` if discovering, then `Powered = false`. No rfkill block is set. |
| Power write fails | Logged; the state is re-emitted so the switch shows the real value again. |
| Discoverable | Set `Adapter1.Discoverable` (`:642-658`). |
| Scan | `Adapter1.StartDiscovery()`, no discovery filter. Stop: `StopDiscovery()`. Timing is the panel's (below). |
| Connect | `Device1.Connect()`; the row shows `connecting` until `Connected` flips or the error reply. |
| Disconnect | `Device1.Disconnect()`. |
| Pair | `connecting = true`, then `Device1.Pair()`; the agent handles any prompt. On success: `Trusted = true`. **No `Connect()` is sent**; the reference relies on pairing bringing the link up (`:792-829`; point 10). On failure: `connecting` cleared, logged, nothing shown. Shelly sends `Connect()` once `Trusted` is set (D303). |
| Trust | Set `Device1.Trusted` (the row's Auto-reconnect switch, "Trust and allow", and after Pair). |
| Forget | `Adapter1.RemoveDevice(path)`, at once, no confirmation; BlueZ drops a live link first; `InterfacesRemoved` removes the row (`:870-892`). |
| Cancel pairing | `Device1.CancelPairing()` exists in the service but nothing in the UI calls it. |

### Connect pass (`connect_when_enabled`)

On `Powered` becoming true, after a startup or resume re-sync with the adapter powered, and only while the option is on (`:950-999`):

- Wait **2 s** ("the controller is not ready to connect the instant Powered flips").
- Queue every known device; take them one at a time, each after the previous `Connect()` replies. Skip a device that is not paired, not trusted, already connected or connecting; this is re-checked per step.
- Power-off or turning the option off cancels the queue; a generation counter keeps late replies from advancing a newer pass. A pass already queued or running is not restarted by a re-sync.
- Failures in the pass are silent (routine misses).

### Connection notifications (`connection_notifications`)

App name "Bluetooth". Title "{device} connected" or "{device} disconnected", no body; a failed connect the user started: error "Could not connect to {device}" with BlueZ's error message as body (`:899-917`, `:733-748`).

- A connect, disconnect, pair or forget started from the shell stays silent: its expected `Connected` value is remembered per device and the matching flip consumes it (`m_localDeviceRequests`).
- No "disconnected" notification while the adapter is off or being turned off from the shell.
- Devices already connected at startup never notify (the snapshot is not a flip).
- With the option off nothing is notified, failed connects included.

### Pairing agent

An `org.bluez.Agent1` object, capability **`KeyboardDisplay`**, registered with `AgentManager1.RegisterAgent` and made the default with `RequestDefaultAgent` (`bluetooth_agent.cpp:226-235`). One request at a time; another arriving meanwhile is answered `org.bluez.Error.Rejected` ("another pairing request is already pending"). With no UI attached, a request is cancelled at once.

| BlueZ call | Kind | Reply expected | Card shows | Buttons |
|---|---|---|---|---|
| `RequestPinCode(o) → s` | PIN entry | the PIN string | "Enter the PIN shown on the device:", a text field | Accept (submits the field), Reject |
| `RequestPasskey(o) → u` | Passkey entry | a number 0–999999 | "Enter the passkey shown on the device:", a text field | Accept (submits; a non-number cancels the pairing), Reject |
| `DisplayPinCode(o, s)` | Show PIN | empty reply | "Enter this PIN on the device:", the PIN | Accept (replies), Reject |
| `DisplayPasskey(o, u, q)` | Show passkey | none (no reply exists) | "Enter this code on the device:", the passkey as six digits | **Reject only**: it just hides the card; pairing continues on the device. A repeat for the same device updates the code; the `entered` count is stored but not shown |
| `RequestConfirmation(o, u)` | Numeric comparison | empty reply or error | "Confirm that this code matches the one shown on the device:", the code as six digits | Accept, Reject |
| `RequestAuthorization(o)` | Incoming pairing | empty reply or error | "Accept the incoming pairing request?" | Accept, Reject |
| `AuthorizeService(o, s)` | Service access by a paired, untrusted device | empty reply or error | "Allow access to service {name}?" with the SIG name of the UUID | Accept, **Trust and allow** (sets `Trusted`, then accepts, so BlueZ stops asking), Reject |
| `Cancel()` | BlueZ gave up | — | card cleared | — |
| `Release()` | — | — | nothing | — |

Title of the card: "Pair {device}", with the device's name, or its object path when unknown. Reject answers `org.bluez.Error.Rejected` to the yes/no kinds and `org.bluez.Error.Canceled` to the PIN and passkey kinds.

**The panel opens itself:** when a request arrives and the Bluetooth tab is not showing, the reference opens the control center on it, because "BlueZ cancels unanswered Agent1 requests after a few seconds" (`application_services.cpp:1504-1517`). Shelly: point 7.

### Peer lifecycle

| Event | Reference |
|---|---|
| Start | Proxy on `/`, subscribe to `InterfacesAdded`/`InterfacesRemoved`, then `GetManagedObjects` asynchronously. Until it answers there is no snapshot: the widget is hidden, IPC answers "unavailable". |
| BlueZ not on the bus at start | The call fails, logged at debug; state stays "no adapter". |
| Adapter added or removed (USB dongle) | `InterfacesAdded`/`Removed`; removal resets the adapter state to "no adapter"; the device list is cleared only by the devices' own `InterfacesRemoved` (point 13). |
| Resume from suspend | `GetManagedObjects` again at once and **2 s later**, because property signals may be lost across suspend and BlueZ restores the adapter late (`application_services.cpp:1280-1289`). The re-sync keeps the local `connecting` marks. |
| bluetoothd stops or restarts | **Not handled.** No `NameOwnerChanged` watch; the agent is never re-registered. Recovery depends on BlueZ emitting `InterfacesRemoved`/`Added` (point 11). |
| Shell exit | `UnregisterAgent`. |

## Bar widget

### Visibility

Shown when an adapter is present and neither hide option applies (`bluetooth_widget.cpp:133-136`). No adapter, BlueZ absent, or no snapshot yet: hidden and takes no space, which is `WGT-03`. Shelly's widget-editor row then shows the "not available" hint.

### Glyph

| State, in this order | Glyph |
|---|---|
| No adapter | none (hidden, `WGT-03`) |
| Adapter off, rfkill-blocked included | `bluetooth-off` |
| On, at least one device connected | `bluetooth-connected` |
| On, nothing connected | `bluetooth` |

Scanning, connecting and pairing do not change the glyph. Colour is the widget's foreground (`on_surface`); an off adapter is not dimmed. All three are outline font glyphs.

### Label

With `show_label`: the alias of the **first** connected device in the service's list (object-path order at startup, then order of arrival). Empty when nothing is connected; then only the glyph shows. Horizontal bar: no maximum width. Vertical bar: cut to the bar's thickness, centred under the glyph (`:88-92`). Shelly: point 6.

### Tooltip

Reference (`:164-178`): **no tooltip when no device is connected**; otherwise one row per connected device, name on the left and the battery ("87%") or "Connected" on the right. `§6.3` asks for "state and connected device count", and `WGT-04` for a tooltip always (point 5).

### Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | `panel-toggle control-center bluetooth` | Toggle the Bluetooth panel near the widget (`BTW-02`, `DS-44`) |
| Right click | `bluetooth-toggle`: an IPC command (`widget_action_dispatcher.cpp`), which needs a snapshot and an adapter, flips `Powered` (power-on clears rfkill first) and shows the Bluetooth OSD as feedback | The same action, without an IPC command (`SCOPE-01`, as D57 for Network) |
| Middle click | `settings-open-widget` (every widget's default) | Dropped: not in `DS-44` |
| Scroll | — | — |

## Panel

The reference's tab, top to bottom, followed by what Shelly would build from its components (Panel, Card, Row, Switch, Icon button, Button, Text field, Chip, Empty state, Scroll area; `DS-20`), near the widget (`BTW-02`).

### 1. Pairing card

Above everything else, outside the scrolling list, visible only while the agent holds a request (`bluetooth_tab.cpp:368-502`, `654-738`). Content as in the agent table: bold title, caption detail, the code in title size and the `primary` colour, the field (placeholder "Enter code", Enter submits), and the buttons Accept (default), Trust and allow (default), Reject (ghost).

The reference does not move focus to the field. Shelly: the field takes keyboard focus when it appears, so the panel takes focus then (`DS-42`, as `network.md`); passkey field digits only, up to six; PIN up to 16 characters (Agent1 API, to check); a typed PIN or passkey is never logged or stored (as `NET-05`).

### 2. Adapter card (Shelly: panel header and one row)

First card of the scrolling list, kept across rebuilds so the spinner keeps turning (`:891-989`).

- **Row 1:** "Bluetooth", a **spinner** while `discovering && powered && adapterPresent` (also for a scan started by another program), a **rescan** icon button `refresh` (enabled while powered), and the **power switch** (enabled while an adapter is present; it simply mirrors `Powered`, with no pending state).
- **Row 2:** "Discoverable by nearby devices" with a switch, enabled while powered (point 4).

Shelly: row 1 becomes the Panel header (title "Bluetooth", spinner, rescan, switch), as `DESIGN.md` says ("header with the adapter switch"); row 2 a Row under it.

**Scanning.** Opening the panel does **not** scan (unlike the Wi-Fi panel). Rescan starts `StartDiscovery` and a **10 s** window; a further click renews the window without restarting discovery. The scan is a "lease": pending until `Discovering` turns true, then active; dropped without a call when the adapter powers off or discovery ends elsewhere; stopped with `StopDiscovery` when the window runs out, the tab is left, or the panel closes (`:29`, `:587-625`, `:929-939`).

### 3. Device groups

When powered and devices exist: one Card per non-empty group, each headed by its name (`:1016-1049`):

1. **Connected**: `Connected` is true (paired or not).
2. **Paired**: paired, not connected.
3. **Available**: the rest (seen in a scan, or remembered by BlueZ from an earlier one).

Order inside a group (`:96-121`, `:807-825`):

- Connected and Paired: by name (byte order), then object path.
- Available: devices with RSSI before those without; by **signal band** strongest first; then name, then path. Band = `min(percent / 20, 4)`, percent = RSSI clamped to −100…−40 dBm, mapped to 0–100 and rounded. The order is fixed when a device is **first listed**; later arrivals are appended, so a scan never moves the row under the pointer. First-seen order is forgotten when the panel closes.
- Changes that touch only the Available group rebuild the list at most every **2 s**; battery and signal values update in place without a rebuild.

**Row header** (`:149-266`), left to right:

| Part | Content |
|---|---|
| Type glyph | Per kind, table above |
| Name | Alias; **bold** when connected; takes the free width |
| Battery pill | `battery` glyph and "87%", caption size, `on_surface_variant`; when a battery is known |
| Signal pill | `antenna-bars-5` glyph and the signal percent; Available rows with RSSI only |
| Spinner | Instead of the action button while `connecting` |
| Action button, glyph only | Connected: `plug-off`, destructive → Disconnect. Paired: `plug` → Connect. Available: `bluetooth` → Pair. Shelly: a text button, "Disconnect" or "Connect"; on an Available device Connect pairs, trusts and connects (D303) |
| Forget button | `trash`, ghost → Forget at once; paired devices only (connected ones included) |
| Chevron | `chevron-down`, rotates when the row is expanded (`Collapsible`) |

Clicking the header expands the row (expanded rows stay expanded across rebuilds). **Body:** for a paired device "Auto-reconnect" with a small switch bound to `Trusted`; for every device "Address" and the MAC address.

The icon buttons have no tooltips in the reference. Shelly adds them (`DS-41`): "Connect", "Disconnect", "Pair", "Forget", "Scan for devices".

### 4. Empty states

In place of the groups, under the adapter card (`:877-1014`):

| Condition | Text |
|---|---|
| No service | "Bluetooth service unavailable" (no adapter card) |
| Adapter off, soft-blocked | "Bluetooth is blocked by the system. Turn it on to clear the block." |
| Adapter off (also: adapter gone while open) | "Bluetooth is off" |
| Powered, no devices | "No devices found. Start scanning to discover nearby Bluetooth devices." |

### 5. Errors

The panel shows **no error text**. Failed power writes, pairs, forgets and disconnects are logged; a failed connect the user started is a notification only when `connection_notifications` is on (default off). Shelly: point 9.

## OSD (note only, `OSD-02`)

Kind `bluetooth`: glyph `bluetooth` or `bluetooth-off`, text "Bluetooth On" or "Bluetooth Off", no progress bar, the "inactive" look when off (`application_internal.h:129-137`). Shown when `Powered` changes **from outside the shell** (bluetoothctl, an rfkill key) and as feedback for the IPC toggle, which the right click uses; **not** when the panel's switch changes it (the service tags changes it asked for, `consumePoweredChangeOrigin`; `application_events.cpp:172-189`). `OSD-04` says an OSD appears "whoever changed it": to settle in the OSD parity file.

## Implementation notes for the port

### D-Bus surface

System bus, bus name **`org.bluez`**.

| Interface (object) | Member | Signature | Use |
|---|---|---|---|
| `org.freedesktop.DBus.ObjectManager` (`/`) | `GetManagedObjects` | `() → a{oa{sa{sv}}}` | Snapshot at start and resume |
| | `InterfacesAdded` | signal `(o, a{sa{sv}})` | Adapter, device, battery appear |
| | `InterfacesRemoved` | signal `(o, as)` | They go |
| `org.freedesktop.DBus.Properties` (each adapter and device) | `PropertiesChanged` | signal `(s, a{sv}, as)` | The reference ignores the invalidated list (point 15) |
| | `Set` | `(s, s, v)` | `Powered`, `Discoverable`, `Trusted` |
| `org.bluez.Adapter1` | `StartDiscovery`, `StopDiscovery` | `()` | Scan |
| | `RemoveDevice` | `(o)` | Forget |
| `org.bluez.Device1` | `Connect`, `Disconnect`, `Pair` | `()` | Device actions (`CancelPairing ()` unused) |
| `org.bluez.AgentManager1` (`/org/bluez`) | `RegisterAgent` | `(o, s)` | Path, `"KeyboardDisplay"` |
| | `RequestDefaultAgent` | `(o)` | Become the default agent |
| | `UnregisterAgent` | `(o)` | At exit |
| `org.bluez.Agent1` (exported by the shell) | see the agent table | | Errors `org.bluez.Error.Rejected`, `org.bluez.Error.Canceled` |

Properties read: `Adapter1` `Powered` (b), `PowerState` (s, absent on older BlueZ; only `"off-blocked"` matters), `Discoverable` (b), `Pairable` (b), `Discovering` (b), `Alias`/`Name` (s); `Device1` `Address`, `Alias`, `Name` (s), `Paired`, `Trusted`, `Connected` (b), `RSSI` (n), `Icon` (s), `Class` (u); `Battery1` `Percentage` (y). Not read: `Device1.Adapter`, `UUIDs`, `Appearance`, `Blocked`, `ServicesResolved`, `Bonded`.

### GLib port

- The reference uses sdbus-c++; Shelly uses GDBus (no new dependency). Use the shared layer in `src/services/dbus.hpp` (being written alongside this file: `Proxy` and `ObjectManager` that follow the name's owner, `Lifetime` for cancellation) with an `ObjectManager` on `org.bluez` `/`; it covers the snapshot, `InterfacesAdded`/`Removed`, property changes and name-owner tracking. Every call asynchronous (`NFR-01`).
- Export the agent with `Gio::DBus::Connection::register_object` at a Shelly path, for example `/io/shelly/BluetoothAgent` (the reference's `/org/noctalia/BluetoothAgent` is a Noctalia name, `REF-22`). Keep the `MethodInvocation` of a pending request to answer later, as the reference keeps `sdbus::Result`.
- Keep the protocol logic pure and unit-testable in `core/` or a `*_model.cpp`, as the compositor backends do: kind classification, sort and first-seen order, signal band, the "structure" that decides a rebuild, the connect-pass queue, the local-request bookkeeping for notifications and the OSD origin, and the UUID table with the reference's tests.
- `connecting` and the expected-`Connected` map are local state that a re-sync must keep.

### Power and rfkill

- `Powered` is the switch. Power-on first clears the rfkill soft block for all Bluetooth switches, because a block left by a login screen (the reference names GDM) otherwise stops BlueZ from powering on. Power-off sets no block.
- "Blocked" for the UI = any Bluetooth switch soft-blocked, or `PowerState == "off-blocked"`. A hard block is only logged.
- Writing `/dev/rfkill` needs access, normally given to the active seat by the system's uaccess rules (not checked here); without it the reference goes on to the `Powered` write.

### Discovery

`StartDiscovery` / `StopDiscovery`, no filter, a 10 s window per Rescan, stopped when the panel closes. BlueZ counts discovery per D-Bus client (BlueZ behaviour), so stopping ends only the shell's session; the spinner still shows another program's scan.

### Pair, trust, connect, remove

Pair → on success set `Trusted` → no explicit Connect (point 10). Remove with `Adapter1.RemoveDevice`. Connect and Disconnect on `Device1`.

### Service UUID names

Not a device-type mapping: device types come from `Icon` and `Class` (above). `bluetooth_uuid_names.cpp` only labels the UUID in the `AuthorizeService` prompt. Port it as a table in `core/` with its test (`tests/bluetooth_uuid_names_test.cpp`):

- A UUID on the Bluetooth base (`0000xxxx-0000-1000-8000-00805f9b34fb`, any case) or a bare four-digit hex form gives a 16-bit id; a 128-bit value whose first four digits are not zero is not one.
- About 150 SIG names sorted by id (binary search): protocols `0x0001`–`0x0100`, SDP service classes `0x1000`–`0x1402`, GATT services `0x1800`–`0x1860`. Five vendor UUIDs by exact match (Nordic UART, Apple Notification Center, Apple Media, Apple Continuity ×2).
- Fallback: `0x%04x` for an unnamed base UUID, else the UUID in lower case; empty stays empty.

### Peer disappearing and returning (`ARCH-13`, `NFR-04`)

The reference does not watch BlueZ's name owner. Shelly must:

- On `org.bluez` vanishing: reset to "no adapter" (the widget hides, `WGT-03`; an open panel closes, point 16), drop the pending agent request, cancel the connect pass and the scan lease.
- On it appearing: take a fresh snapshot, then `RegisterAgent` and `RequestDefaultAgent` again, asynchronously. BlueZ forgets an agent whose owner leaves the bus (BlueZ behaviour), so the exit-time `UnregisterAgent` can be fire-and-forget.
- Keep the resume re-sync (now and 2 s later); it needs logind's `PrepareForSleep` from Shelly's session service.

### What blocks the main loop in the reference (`NFR-01`)

| Where | What | Shelly |
|---|---|---|
| `bluetooth_agent.cpp:226-235` | `RegisterAgent` and `RequestDefaultAgent` are **synchronous** calls in the constructor; with BlueZ bus-activatable the call can wait for it to start | Asynchronous, after the name appears |
| `bluetooth_agent.cpp:238-249` | `UnregisterAgent` synchronous at exit | Fire-and-forget |
| `bluetooth_service.cpp:133-135`, `174` | Every adapter property update reads `/sys/class/rfkill/*/{index,type,soft,hard}` | Read `/dev/rfkill` events on a non-blocking descriptor watched by the main loop (the kernel reports every switch on open and each change after), no sysfs reads |
| `bluetooth_service.cpp:597`; `rfkill_helper.cpp:153-178` | Power-on opens and writes `/dev/rfkill` | Non-blocking write, or a worker |

Everything else is asynchronous already. Nothing polls (`NFR-02`).

## Dropped, and why

| Reference feature | Why |
|---|---|
| Control center tab and the shortcut tile as containers | Non-goal (§1.3); the tab becomes the panel (`BTW-02`) |
| IPC `bluetooth-enable`, `-disable`, `-toggle`, `-status` | Not in `IPC-01` (`SCOPE-01`); the right click does the toggle directly |
| Hooks `bluetooth_enabled`, `bluetooth_disabled` | Hooks are a non-goal |
| Middle click opens the widget's settings | Not in `DS-44` |
| Common widget keys (`scale`, `font_*`, `color`, `capsule*`, `actions`, …) | As `clock.md` |
| `Pairable` and the adapter name | Read but never shown |
| `CancelPairing` | Never called by the reference's UI |
| Card opacity, content scale | Shelly's tokens (`DS-10`) |
| `glyph_position`, `peek`, `peek_delay_ms`, `hide_when_*` | Proposed only, points 2 and 3 |

## Edge cases to test

- No adapter: widget absent, editor hint shown. USB adapter plugged in and out while running; out while the panel is open.
- BlueZ not running at start, starting later; bluetoothd restarted while the panel is open; pairing works after the restart (agent re-registered).
- Adapter rfkill soft-blocked (as after a GDM login): panel says "blocked"; the switch clears it and powers on. Hard-blocked: the switch returns to off.
- Power toggled from bluetoothctl: widget, panel and (M5) OSD follow; from the panel: no OSD; by right click: OSD.
- Right click with no snapshot yet, and with no adapter: nothing happens.
- Suspend and resume with a headset connected; state correct after resume, also when the adapter comes back late.
- Pairing each agent kind: PIN entry, passkey entry (a non-number, more than six digits), PIN display, passkey display (Reject only hides the card), numeric comparison accepted and rejected, incoming pairing from a phone (Discoverable on), service authorisation with "Trust and allow" not asking again.
- An agent request while the panel is closed, while another panel is open, while the widget is hidden; a second request while one is pending (rejected); BlueZ cancelling a request (card disappears).
- A device without a name (shown by address); two devices with the same name (stable order).
- A scan with many devices: rows do not move under the pointer; new ones append; the list settles within 2 s; the scan stops after 10 s and when the panel closes; a scan started by another tool shows the spinner and is not stopped.
- Signal pill after the scan stops (stale RSSI, point 15).
- Battery from `Battery1`, from UPower only, from both (BlueZ wins), and cleared on disconnect.
- Forget a connected device; forget fails.
- Connect fails (device off): spinner stops; with `connection_notifications` a toast (M5).
- `connect_when_enabled`: devices connected one at a time after 2 s; untrusted skipped; turning Bluetooth off mid-pass stops it; a device that reconnects on its own mid-pass is skipped.
- Two adapters (point 13).
- Long device name on a horizontal bar and in a row: ellipsis, nothing shifts.
- Keyboard only: open the panel, toggle power, scan, reach every row action, answer a pairing prompt (`NFR-06`).

## Points to decide

Where the reference and the requirements pull apart or leave a gap. Each has a proposal (`SCOPE-03`). **Owner** marks those that need the owner's answer; the rest are proposed as decisions with a line in `docs/DECISIONS.md`.

| # | Topic | Reference | Requirement or gap | Proposal | Owner |
|---|---|---|---|---|---|
| 1 | Where the `[bluetooth]` keys live | `[bluetooth] connect_when_enabled`, `connection_notifications` | Appendix A: `[widget.bluetooth]` visible + reference keys; no Services page | `widget.bluetooth.connect_when_enabled`, `widget.bluetooth.connection_notifications`, names and defaults unchanged, on the widget's sub-page | No |
| 2 | `glyph_position`, `peek`, `peek_delay_ms` | Kept by the widget, shown with `show_label` | `REF-11` keeps them; Shelly has no peek anywhere, and Network dropped the same keys (`NET-01`, `[NEW]`) | Drop all three: building hover-reveal and glyph-after for one widget breaks `DS-03`. Strictly `REF-11` does not allow this | **Yes** |
| 3 | `hide_when_adapter_off`, `hide_when_no_connected_device` | The control center remains the way back to Bluetooth when the widget hides | Shelly has no control center and no Bluetooth IPC: a hidden widget leaves no way to power Bluetooth on or reach the panel from Shelly | Drop both under §1.3's last sentence (they only make sense with the control center). Alternative: keep, with the description warning that Bluetooth must then be turned on elsewhere | **Yes** |
| 4 | Panel controls not named in `BTW-01` | Discoverable switch; per-device Auto-reconnect (`Trusted`) switch and address in an expandable row; signal pill; "Trust and allow" | `BTW-01` lists on/off, devices with battery, connect, disconnect, scan, pair, forget | Keep all: they are the reference's panel; Discoverable is what lets a phone pair to the computer (the agent's incoming-pairing prompt needs it), and Auto-reconnect is the only way to revoke the trust that pairing sets and `connect_when_enabled` relies on | **Yes** |
| 5 | Tooltip | None while nothing is connected; else a row per connected device with battery or "Connected" | "State and connected device count"; `WGT-04` always a tooltip | First line "Bluetooth off", "Bluetooth blocked", "Bluetooth on, no devices connected", "Bluetooth on, 1 device connected" / "2 devices connected"; then the reference's device rows | **Yes** (wording, as Q10) |
| 6 | Label width and vertical bar | Unlimited on a horizontal bar; cut to the bar's thickness on a vertical one | Nothing for Bluetooth; `NET-02` hides the Network label on vertical bars; `DS-53` wants ellipses | As `NET-02`: no label on a vertical bar, the switch disabled with a reason. Horizontal: a maximum width token with an ellipsis | No |
| 7 | Agent request while the panel is closed | Opens the control center on the Bluetooth tab (closing any other panel) | `BTW-02` places the panel near the widget, but the request has no widget behind it | Open the panel near the Bluetooth widget on the focused output's bar; centred on the focused output when the widget is not on that bar or hidden (`IPC-02` rule). Another open panel closes (`DS-42`) | No |
| 8 | OSD when the panel switch changes power | Not shown (only external changes and the IPC toggle) | `OSD-04`: "whoever changed it" | Settle in the OSD parity file (M5) | Later |
| 9 | Failure feedback | Silent unless `connection_notifications` (default off); pair failures always silent | Wi-Fi shows failures in its panel (D54) | Follow the reference: no error line; toasts from M5 when the option is on | No |
| 10 | Connect after pairing | Pair → `Trusted`; no `Connect()` | `BTW-01`: "scan and pair" | Follow the reference. A device left paired but disconnected is connected with its `plug` button. **Changed by the owner on 2026-12-04 (D303):** Pair → `Trusted` → `Connect()`, from one Connect button | No |
| 11 | BlueZ restarting (`ARCH-13`) | No name-owner watch; agent never re-registered | `ARCH-13`, `NFR-04` | Watch the name; reset, re-sync and re-register as in "Implementation notes" | No |
| 12 | Class of Device for peripherals | `minor & 0x0F`: 1 → Keyboard, 2 → Mouse | The Bluetooth assigned numbers put keyboard and pointer in the minor's top two bits (0x10, 0x20) and joystick 1, gamepad 2 in the low four; so the reference turns a gamepad into a mouse and a keyboard into Unknown. Rarely reached: `Icon` wins | Port the `Icon` table as is; correct the CoD fallback to the assigned numbers (keyboard, pointer, joystick and gamepad → Gamepad) | No |
| 13 | Several adapters | First adapter adopted; devices of every adapter listed; on its removal no other adapter is adopted until the next re-sync; forgetting a device of another adapter fails | — | Read `Device1.Adapter` and list only the adopted adapter's devices; adopt the next adapter when the current one goes | No |
| 14 | Keyboard glyph | `bluetooth-device-keyboard` → `bluetooth` | `DS-32`: the reference's glyph choices; the font has `keyboard` | Follow the reference (`bluetooth`), as `DS-32` says; `keyboard` is the one-line alternative | No |
| 15 | Stale signal | Invalidated `RSSI` is ignored, so the pill keeps the last value after a scan | — | Honour the invalidated list: no RSSI → no signal pill (the row's structure changes, so it rebuilds) | No |
| 16 | Adapter vanishing while the panel is open | Panel shows "Bluetooth is off" with a disabled switch | `WGT-03`: the widget disappears, leaving the panel anchored to nothing | Close the panel | No |
| 17 | Components | Spinner; expandable row (`Collapsible`) with a chevron; "metric pills" (glyph and caption text, no background) | `DS-20` lists neither a spinner nor an expandable row (the Wi-Fi panel needs a spinner too). `DESIGN.md` (agreed, D38) sketches "a chip for Connected and battery level", where the reference groups rows under a "Connected" heading | Add a **Spinner** (shared with the Wi-Fi panel) and an expandable **Row** variant to `ui/components/` and to `DESIGN.md`; battery and signal as neutral Chips with a glyph; no "Connected" chip, the group heading says it | **Yes** (amends the agreed design) |
| 18 | Default agent | `RequestDefaultAgent` takes over from blueman or GNOME's agent while the shell runs | — | Follow the reference | No |
