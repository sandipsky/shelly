# Parity: Network widget and Wi-Fi panel

Parity record for `NET-01` to `NET-05` (`REF-10`). Shelly's Network widget has `[NEW]` settings and `[REF]` data and panel; the panel was added by the owner on 2026-11-16 (D41, D50).

## Source

Read from the local checkout `../noctalia-main` on **2026-11-17** (`VERSION` 5.5.0; a source archive without `.git`, see `docs/parity/REFERENCE.md`). The first version of this file was written on 2026-11-16 from an upstream clone of tag v5.5.0 and read the NetworkManager service only in part (T2). The local checkout wins wherever they differ (`SCOPE-02`, `REF-03`); the corrections are listed below the table.

| File | Read | What it holds |
|---|---|---|
| `src/dbus/network/network_manager_service.h`, `.cpp` | in full (179 and 2932 lines) | NetworkManager backend: state tracking, access points, saved profiles, every action |
| `src/dbus/network/network_secret_agent.h`, `.cpp` | in full | Secret agent |
| `src/dbus/network/network_secret_keyring.h` | in full | Keyring storage of agent-owned secrets (dropped, D53); the `.cpp` was not read |
| `src/dbus/network/network_manager_security.h` | in full | Security type from an access point's flags |
| `src/dbus/network/enterprise_credentials.h` | in full | 802.1X form model, validation, the `802-1x` setting. There is no `enterprise_credentials.cpp`; the header is all of it |
| `src/dbus/network/network_display.h`, `.cpp` | in full | State to glyph, signal bands, frequency bands |
| `src/dbus/network/network_types.h` | in full | `NetworkState`, `AccessPointInfo` |
| `src/dbus/network/inetwork_service.h`, `.cpp` | in full | Service interface; IPC commands, including `network-toggle` |
| `src/system/rfkill_helper.h`, `.cpp` | in full | The rfkill unblock done before Wi-Fi is switched on |
| `src/dbus/system_bus.cpp` | `nameHasOwner`, `systemdUnitEnabled` | The synchronous bus calls |
| `src/app/application_services.cpp`, `application_events.cpp` | network parts | Backend choice, agent construction, Wi-Fi OSD and hooks |
| `src/shell/control_center/tabs/network_tab.h`, `.cpp` | in full | The panel: the reference has no network panel of its own, it is the Network tab of the control center |
| `src/shell/bar/widgets/network_widget.h`, `.cpp`, `network_widget_definition.cpp` | in full | Bar widget: glyph, label, tooltip, settings |
| `src/shell/bar/glyph_value_definition.h` | `peek_delay_ms` | Its range |
| `src/shell/bar/widget_gesture_defaults.cpp` | network entry | Default click actions |
| `src/config/config_types.h`, `src/config/schema/config_schema_shell.cpp`, `src/dbus/network/external_ip_service.cpp` | `external_ip_enabled` and its URL | Public-IP lookup (dropped) |
| `docs/user/bar/widgets/network.mdx`, `example.toml`, `assets/translations/en.json` | network parts | Settings, defaults, UI strings |

**Not read**, all dropped: `iwd_*`, `wpa_supplicant_service.*`, `vpn_auth_dialog.*`, `network_secret_keyring.cpp`, the modem service.

### Corrections to the 2026-11-16 record

There is no sign that the two copies differ: the service file has the same 2932 lines, and everything the first record quoted is there as quoted. The errors below come from the parts it did not read. The local checkout decides each one.

1. **Glyph when nothing is connected.** The NetworkManager backend never reports the kind None: with no active or activating device the kind stays Unknown. Radio on and nothing connected therefore shows `wifi-question`; `wifi-exclamation` appears only while a Wi-Fi connection is activating (Glyph).
2. **The "anything else" failure text** covers two cases: a device failure with an unlisted reason gives the generic text, but a request NetworkManager refuses with an unlisted D-Bus error shows that error's own message (Failures).
3. **Merging access points by SSID:** the active one is kept even when another with the same SSID is stronger (Access points).
4. **"Saved"** counts only client profiles stored on disk, and not while Shelly's own first attempt at that SSID is running (Access points).
5. **Connecting to a saved network** that needs a password and fails to start raises the failure message; only one that needs none falls through to "new network" (Actions).
6. **Forget** first disconnects when the network is the connected one (Actions).
7. **Not every call is asynchronous** in the reference: the bus-name check, the agent's registration and the rfkill step block its main loop (Implementation notes).
8. **Network service unavailable:** the reference hides the row that holds the title and detail, so neither shows; the visible text is "Network service unavailable" where the Wi-Fi card would be (Panel, 1).
9. **Prompts from the secret agent** always use the single password field titled "Enter password for {ssid}", also for 802.1X; one declined because the user is typing is answered "user canceled" (Panel, 2).
10. **Tooltip rows** have conditions the first record left out (Tooltip).
11. **The network list is rebuilt** also when a scan starts or ends, and when a row changes signal band (Panel, 3).
12. **Left click toggles** the control center rather than only opening it (Gestures).
13. **Hard block:** the reference reads it from sysfs and only logs it; it never reads NetworkManager's `WirelessHardwareEnabled` (Actions).

## Settings

### Reference: `[widget.network]`

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `show_label` | bool | `true` | — | **Kept** as `NET-01`, default **off** (`[NEW]`, §11 row 6) |
| `glyph_position` | string | `"before"` | `before`, `after` | Dropped: not in `NET-01` |
| `peek` | bool | `false` | — | Dropped: Shelly has no peek |
| `peek_delay_ms` | int | `100` | 0 to 2000, step 25 | Dropped with `peek` |
| `vpn_status` | string | `"replace"` | `replace`, `both`, `hidden` | Dropped: no VPN (below) |
| `show_vpn_label` | bool | `false` | — | Dropped: no VPN |

### Reference: elsewhere

| Key | Type | Default | Shelly |
|---|---|---|---|
| `[shell] external_ip_enabled` | bool | `false` | Dropped. It calls `https://api.noctalia.dev/ip`, which `REF-20` forbids. |

The panel itself has no settings in the reference. Shelly adds none (`SCOPE-01`).

## Service

### Backends

The reference picks NetworkManager when it is on the bus (or its systemd unit is enabled and it is expected), otherwise a standalone wpa_supplicant, otherwise iwd. **Shelly: NetworkManager only** (`NET-04`, §8). The wpa_supplicant and iwd backends are dropped.

The service follows the `org.freedesktop.NetworkManager` bus name: NetworkManager may start after the shell or restart. While it is off the bus the state reads as defaults, actions do nothing, and the UI shows "unavailable" (`NFR-04`).

### State

| Field | Meaning | Shelly |
|---|---|---|
| `kind` | Unknown, None, Wired, Wireless, Cellular. **None is never set by the NetworkManager backend**: Unknown also means "nothing active". Wired covers ethernet, bridge, bond, team and VLAN devices | Kept without Cellular |
| `connected` | The tracked connection (the primary one, or the physical link under a VPN; see Implementation notes) is fully activated | Kept |
| `resolving` | The tracked connection is activating | Kept |
| `wirelessEnabled` | NetworkManager's `WirelessEnabled` | Kept |
| `scanning` | A scan is running | Kept |
| `hotspotActive` | A Wi-Fi device runs as an access point | Kept, display only |
| `ssid`, `signalStrength` (0 to 100), `frequencyMhz` | Wi-Fi only, from the device's active access point | Kept |
| `ipv4` | First address, dotted quad | Kept |
| `interfaceName` | For example `wlan0` | Kept |
| `vpnActive`, `vpnConnected`, `cellularActive` | | Dropped |

### Access points

Each has: SSID, strength 0 to 100, secured or not, key management, active or not, plus the object paths of the access point and its device.

- Access points with an **empty SSID are left out** (and `GetAccessPoints` does not return hidden ones). The reference cannot join a hidden network; neither can Shelly.
- Entries from all Wi-Fi devices are **merged by SSID**. An active one represents its SSID even when another is stronger; otherwise the strongest does (its path, device, strength and security).
- "Secured" is any WPA or RSN flag. Key management comes from the RSN flags only, in this order: Enterprise 192-bit (`wpa-eap-suite-b-192`), Enterprise (`wpa-eap`), SAE (`sae`), OWE (`owe`, only when nothing passworded is advertised too), else PSK (`wpa-psk`). So a WPA2/WPA3 transition network is joined as SAE, a WPA1-only network as PSK, and a WEP network (privacy bit only) shows as open.
- OWE is secured (lock shown) but asks for no password.
- A network is "saved" when a NetworkManager **client** profile (not a hotspot profile) **stored on disk** has its SSID. While an attempt the service started for that SSID is still running, it does not count as saved.

### Actions

| Action | Reference behaviour |
|---|---|
| Scan | `RequestScan` on every Wi-Fi device not running a hotspot. `scanning` clears when a device's `LastScan` moves, or after **30 s**. |
| Connect, saved network | `ActivateConnection` with connection `/`, so NetworkManager chooses the matching profile. If that is refused: a network that needs no credentials falls through to "new network"; one that does raises the failure message. |
| Connect, new network | `AddAndActivateConnection2` with `persist = memory` (falling back to `AddAndActivateConnection` on older NetworkManager). The profile is **written to disk only after activation succeeds** and **deleted if it fails**, so a mistyped password leaves nothing behind. |
| Connect, open network | As new network, no security settings. |
| Wi-Fi on | Clear the rfkill soft block for WLAN first, then set `WirelessEnabled`. A hard block (read from sysfs) is logged, not obeyed. |
| Wi-Fi off | Set `WirelessEnabled` to false. No rfkill block. |
| Disconnect | Wired: `Device.Disconnect`, because deactivating would be undone at once by autoconnect. Otherwise deactivate the active connection. |
| Reconnect wired | Try each saved wired profile in turn until NetworkManager accepts one. Offered whenever nothing is connected and a saved wired profile exists. |
| Forget | Disconnect first if it is the connected network, then delete **every** saved client profile with that SSID. |

Shelly makes every call asynchronous (`NFR-01`), including those the reference makes synchronously (Implementation notes). The connection calls and the `WirelessEnabled` write are polkit-gated and may wait on authorisation.

### Failures

A failed connection raises a notification titled "Could not connect to {ssid}". Bodies, as in the reference:

| Cause | Text |
|---|---|
| No secrets, or the supplicant disconnected | "The password was rejected or not provided." |
| Supplicant timeout | "The network did not respond in time." |
| SSID not found | "The network is no longer in range." |
| No IP configuration, DHCP failed | "Connected to the network but could not get an IP address." |
| Permission denied by NetworkManager | Reference: "Not authorized to change network connections. Enable the polkit agent in Security settings, or allow NetworkManager actions in a polkit rule." Shelly has no polkit agent and no Security settings (D46), so its text is: "Not authorized to change network connections. Run a polkit agent, or allow NetworkManager actions in a polkit rule." |
| No reply from NetworkManager | "NetworkManager did not answer. An authorization request may be waiting with no polkit agent to answer it." |
| Activation failed for any other reason | "NetworkManager could not complete the connection." |
| Request refused with any other D-Bus error | The error's own message, as NetworkManager wrote it |

An attempt that ends without a device failure (cancelled by the user elsewhere, replaced by another activation) shows nothing. The exact reason codes and error names are in the Implementation notes.

**Shelly:** the texts are kept, with "NetworkManager" as written. Until the notification feature exists (M5), the message is shown in the panel (D54).

### Secret agent

The reference registers a NetworkManager secret agent. NetworkManager calls it when it needs a secret it does not have: a saved network whose password changed, a new network whose password was just rejected, or a profile made by another tool whose secret is "agent-owned". The agent holds one request at a time, rejects others, and the panel shows a password prompt for it; when a request arrives the reference opens the panel. A second part stores agent-owned secrets in the Secret Service keyring (the schema nm-applet and GNOME Shell use).

**Shelly:** the agent is kept for Wi-Fi secrets; the VPN part and the keyring storage are dropped (D53).

## Bar widget

### Glyph

| State, checked in this order | Glyph |
|---|---|
| Wired, connected | `ethernet` |
| Wired, not connected (seen while a wired connection deactivates) | `ethernet-off` |
| Wired, activating | A spinner replaces the glyph |
| Wi-Fi radio off | `wifi-off` |
| Hotspot running | `access-point` |
| Kind Unknown: **nothing connected or activating**, or a device of another type | `wifi-question` |
| Wi-Fi connected, signal ≥ 80 | `wifi` |
| … ≥ 60 | `wifi-3` |
| … ≥ 35 | `wifi-2` |
| … ≥ 15 | `wifi-1` |
| … below 15 | `wifi-0` |
| Anything else: in practice a Wi-Fi connection activating | `wifi-exclamation` |

While NetworkManager is off the bus the state is the default one: radio off, so `wifi-off`. (The reference's user documentation says "the disconnected glyph"; the code shows `wifi-off`.) The widget is never dimmed. All of these names are outline glyphs and must compile against the font (`DS-31`).

### Label

Wi-Fi: the SSID. Wired: the reference shows the **interface name**, or "Wired" when it has none. Not connected or connecting: empty.

**Shelly differs, by requirement:** `NET-01` says the label is the network name or "Ethernet", and `NET-02` hides the label on a vertical bar where the reference cuts it to three characters.

### Tooltip

The reference shows a table of rows, refreshed every second.

- **Connected, Wi-Fi:** Network (SSID), Signal (%), Band (`2.4 GHz` for 2400 to 2500 MHz, `5 GHz` for 4900 to 5924, `6 GHz` for 5925 to 7125, `60 GHz` for 57000 to 71000; left out when the frequency is unknown), Interface (when known), IP (when known), WAN IP (when enabled), Download and Upload (while the system monitor runs), VPN (when active), Networks ("{count} network(s)" in range).
- **Connected, wired:** Network "Wired", Interface, IP, WAN IP, Download, Upload, VPN. No signal, no network count.
- **Not connected:** Network ("Not connected", or "Connecting" while activating), Wi-Fi (On or Off), Scanning "Yes" (only while scanning), Networks (only while the radio is on), VPN (when active).

**Shelly:** the requirement lists connection name, signal strength and local address. Kept from the reference: the "Not connected", "Connecting" and Wi-Fi On/Off wording, and the band where known. Dropped: WAN IP (`REF-20`), VPN, cellular rows, Download and Upload (not in the requirement), the network count.

### Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | Toggle the control center on its Network tab | Toggle the Wi-Fi panel (`NET-03`) |
| Right click | `network-toggle` | The same action, without an IPC command (`SCOPE-01`) |
| Scroll | — | — |

`network-toggle`, in order: Wi-Fi connected or connecting → turn the radio off. Wired connected or connecting → disconnect. Otherwise, radio off → turn it on. Otherwise a saved wired profile can be activated → activate it. Otherwise nothing. Before the first state has been read it does nothing. (The reference's cellular steps sit between these and are dropped.)

## Panel

The reference's tab, top to bottom. Shelly builds it from its own components (Panel, Card, Row, Switch, Button, text field, Dropdown; `DS-20`), near the widget (`NET-03`).

### 1. Current connection

A card titled "Current Connection" with one row:

- **Title**, bold: the SSID (Wi-Fi, connected); or the wired interface name ("Wired connection" without one); or "Not connected", also while a connection is still activating.
- **Detail**, caption: parts joined by "  •  ": IPv4 address, signal percentage (Wi-Fi, when above 0), band (Wi-Fi, when known). Not connected: "Wi-Fi is on" or "Wi-Fi is off".
- **Button**, glyph only: `plug-off`, destructive, while connected → disconnect. `plug`, default, while not connected and a wired profile can be activated → reconnect. Hidden otherwise.
- After a click the button is **disabled until the connected state flips, or 6 s**, so a click on stale state cannot fire the opposite action. It stays visible meanwhile.

Network service unavailable: in the reference the row is hidden, and the title and detail are inside it, so the card shows only its heading; "Network service unavailable" appears in place of the Wi-Fi card. The reference's detail text (naming three backends) is set but never seen. In Shelly the click does nothing without NetworkManager (`NET-04`), so this state is reached only when NetworkManager leaves while the panel is open; see proposed point 9.

### 2. Credentials card

Hidden unless a prompt is pending. It scrolls with the list and sits above it; when the user opens it by clicking a network, the list scrolls to the top.

- **Title:** "Enter password for {ssid}", or "Sign in to {ssid}" for an 802.1X network the user clicked, or "Enter password" without an SSID.
- **Error line** (error colour, up to 4 lines), hidden when empty. The card stays open when an error shows, so the user can correct the field.
- **Password field**, masked, with a reveal button (`eye`, then `eye-off` while revealed), then **Connect** and **Cancel**. Shelly puts the reveal button inside the field, at its end, and leaves 16 px above the buttons (D306). Enter in any field of the card submits. An empty password does nothing for a network the user clicked.
- The first field (the identity for 802.1X, else the password) takes keyboard focus when the prompt appears, or when the panel next becomes active. The panel therefore takes keyboard focus (`DS-42`).
- Closing the prompt, by either button, clears every field, resets the reveal state and the 802.1X dropdowns. The password is never logged or stored by Shelly (`NET-05`).

**802.1X form**, shown above the password field when the user clicks an enterprise network:

| Field | Values | Default |
|---|---|---|
| EAP method | PEAP, TTLS | PEAP |
| Inner authentication | MSCHAPv2, PAP, MSCHAP, CHAP | MSCHAPv2. Fixed to MSCHAPv2 and disabled while PEAP is chosen. |
| Identity | text | — required |
| Anonymous identity (optional) | text | left out of the profile when empty |
| Server domain suffix | text | optional; left out when empty |
| CA certificate path (optional) | text | empty means the system CA store; a path replaces it |

The two dropdowns sit side by side in one row, the four text fields below in this order. Validation, each with the reference's message: identity missing ("Enter the identity your organization issued you."); password missing ("Enter your password."); PEAP with another inner method ("PEAP requires MSCHAPv2 inner authentication."); certificate path not starting with `/` ("The certificate path must be absolute, starting with /."). An Enterprise 192-bit network cannot be joined with a password; the card says so as soon as it opens: "This network requires certificate-based authentication (EAP-TLS), which is not supported yet."

**A prompt from the secret agent** is always the plain form: title "Enter password for {ssid}" (or "Enter password"), the password field and the two buttons, even when NetworkManager asks for an 802.1X password, because the profile already holds everything else. Its value is sent even when empty (proposed point 15). Cancel declines the request.

A prompt started by the user (clicking a network) outranks one from the secret agent: an agent request arriving meanwhile is declined ("user canceled") so that typed text is not thrown away. An agent prompt disappears by itself when NetworkManager withdraws the request. A user-started prompt is dropped when the panel closes; an agent prompt survives it, and is shown again when the panel reopens.

### 3. Wi-Fi card

Header: the title "Wi-Fi", a **spinner** while scanning, a **rescan button** (`refresh`, always clickable), and the **Wi-Fi switch**.

- The switch shows the requested position and is **disabled until both the write has returned and the new state has been seen**; if the write fails it goes back.
- Opening the panel (its Network tab becoming active) starts a scan.

Body, when there are networks, in three groups:

1. The **active** network, with no heading.
2. **Saved**: a small heading pill, then the saved networks in range.
3. **Available**: heading pill, then the rest.

Order inside a group: by signal **band** (the five glyph levels) strongest first, then by name (plain byte order). Ordering by the raw percentage is deliberately avoided: it reshuffles the rows on every scan and moves the row from under the pointer. For the same reason a scan update changes the glyph and percentage of existing rows in place and does not rebuild the list. The reference does rebuild the list when its structure changes: networks appearing or leaving, a row changing band (its position changes), a row's security, active or saved state, the radio, the hotspot, availability, and also the scanning flag (each scan start and end).

Each row: signal glyph, SSID (bold when active), a `lock` glyph when secured, the signal percentage, and one trailing control: `check` for the active network (no action), `trash` for a saved one (forget, at once, no confirmation), nothing otherwise.

Clicking a row:

| Row | Result |
|---|---|
| Active | Nothing |
| Needs credentials and is not saved | Open the credentials card for it |
| Anything else (saved, open, OWE) | Connect |

Empty states, one line of text in place of the list: "Wi-Fi is running a hotspot; turning Wi-Fi off stops it" when a hotspot is active; "Wi-Fi is off" when the radio is off; "No networks in range" otherwise.

**Not in the reference, added for Shelly:** a machine with NetworkManager but no Wi-Fi device (`NET-04`). The reference shows the Wi-Fi card regardless.

## Dropped, and why

| Reference feature | Why |
|---|---|
| VPN card, VPN prompts, VPN glyph and label, `vpn_status`, `show_vpn_label` | Not Wi-Fi (`NET-03`, D50); the owner asked for a Wi-Fi panel |
| Cellular card and ModemManager | Not Wi-Fi; ModemManager is not a dependency (§8) |
| WAN IP and `external_ip_enabled` | Calls `api.noctalia.dev` (`REF-20`) |
| wpa_supplicant and iwd backends | NetworkManager only (`NET-04`, §8) |
| IPC `wifi-enable`, `wifi-disable`, `wifi-toggle`, `wifi-status`, `network-toggle` | Not in Shelly's IPC list (`SCOPE-01`) |
| Hooks on Wi-Fi enabled and disabled | Shelly has no hooks |
| Wi-Fi OSD, and the "who switched the radio" tracking that feeds it and the hooks | D55 |
| `glyph_position`, `peek`, `peek_delay_ms` | Not in `NET-01` |
| Download and upload rate, network count in the tooltip | Not in the requirement's tooltip |
| Keyring storage of agent-owned secrets | D53 |
| Card opacity setting, content scale | Shelly uses its tokens (`DS-10`) |

## Edge cases to test

- NetworkManager missing at start, appearing later, restarting while the panel is open.
- No Wi-Fi device; Wi-Fi hard-blocked by rfkill.
- Radio on with nothing connected: `wifi-question`. A Wi-Fi connection activating: `wifi-exclamation`, tooltip "Connecting".
- Wrong password on a new network: NetworkManager asks again through the agent prompt; Cancel there gives the failure message ("The password was rejected or not provided.") and no profile is left behind.
- A saved network whose password changed: the agent prompt appears, and opens the panel if it is closed.
- An agent prompt, then the panel closed and reopened: the prompt is still there.
- Two access points with one SSID: one row, the strongest, or the active one.
- An access point with an empty SSID: no row.
- OWE network: lock shown, connects without a prompt.
- WPA2/WPA3 transition network: joined as SAE.
- Enterprise 192-bit network: the card opens with the "certificate required" message.
- An SSID that is not valid UTF-8: shown without breaking the label (proposed point 16).
- A scan finishing while the pointer is over a row: the row does not move.
- Wi-Fi switched on: the spinner runs until the first scan finishes, or 30 s.
- Double click on disconnect: the second click does nothing.
- Switch toggled while NetworkManager rejects the write: it returns to the real state.
- An agent request arriving while the user types in a prompt: declined, text kept.
- The password field's content after Cancel, after Connect, and after the panel closes: empty.

## Implementation notes for the port

What the reference does on the bus, in enough detail to write the service without reopening it. Signatures are NetworkManager's; quoted values are what the reference sends. Shelly makes every call with GDBus and asynchronously (`NFR-01`).

### Names and objects

| What | Value |
|---|---|
| Bus | system |
| Bus name | `org.freedesktop.NetworkManager` |
| Manager | `/org/freedesktop/NetworkManager`, interface `org.freedesktop.NetworkManager` |
| Settings | `/org/freedesktop/NetworkManager/Settings`, interface `org.freedesktop.NetworkManager.Settings` |
| Agent manager | `/org/freedesktop/NetworkManager/AgentManager`, interface `org.freedesktop.NetworkManager.AgentManager` |
| Per-object interfaces | `org.freedesktop.NetworkManager.` + `Device`, `Device.Wireless`, `AccessPoint`, `Connection.Active`, `IP4Config`, `Settings.Connection` |
| Properties | `org.freedesktop.DBus.Properties`: `Get`, `GetAll`, `Set`, and the signal `PropertiesChanged(s interface, a{sv} changed, as invalidated)` |
| Agent (exported by Shelly) | `/org/freedesktop/NetworkManager/SecretAgent`, interface `org.freedesktop.NetworkManager.SecretAgent`; no well-known name is claimed |

### Members used

| Object | Member | Signature | Use |
|---|---|---|---|
| Manager | `GetDevices` | `() → ao` | Every device walk |
| Manager | `ActivateConnection` | `(o connection, o device, o specific_object) → o active` | Saved Wi-Fi: (`/`, device, access point). Wired: (profile, `/`, `/`) |
| Manager | `AddAndActivateConnection2` | `(a{sa{sv}} settings, o device, o specific_object, a{sv} options) → (o path, o active, a{sv} result)` | New network |
| Manager | `AddAndActivateConnection` | `(a{sa{sv}}, o, o) → (o path, o active)` | Fallback |
| Manager | `DeactivateConnection` | `(o active)` | Disconnect Wi-Fi |
| Manager | properties | `WirelessEnabled` b (read and `Set`), `PrimaryConnection` o; changes of `ActiveConnections`, `State`, `Connectivity` are watched | |
| Device | `Disconnect` | `()` | Disconnect wired |
| Device | signal `StateChanged` | `(u new_state, u old_state, u reason)` | Why an activation failed |
| Device | properties | `DeviceType` u, `State` u, `ActiveConnection` o, `Interface` s, `Ip4Config` o | |
| Device.Wireless | `GetAccessPoints` | `() → ao` | Access points (hidden ones excluded) |
| Device.Wireless | `RequestScan` | `(a{sv} options)`, sent `{}` | Scan |
| Device.Wireless | properties | `Mode` u, `ActiveAccessPoint` o, `LastScan` x; changes of `AccessPoints` are watched | |
| AccessPoint | properties | `Ssid` ay, `Strength` y, `Frequency` u, `WpaFlags` u, `RsnFlags` u | |
| Connection.Active | properties | `Type` s, `State` u, `Devices` ao, `Connection` o; changes of `Ip4Config` are watched | |
| IP4Config | properties | `AddressData` aa{sv} (key `address`, s); fallback `Addresses` aau | |
| Settings | `ListConnections` | `() → ao` | Saved profiles, forget |
| Settings.Connection | `GetSettings` | `() → a{sa{sv}}` | |
| Settings.Connection | `Update2` | `(a{sa{sv}} settings, u flags, a{sv} args) → a{sv}` | Save after success |
| Settings.Connection | `Delete` | `()` | Delete after failure; forget |
| Settings.Connection | properties | `Flags` u, `Filename` s | Skip profiles only in memory |
| AgentManager | `RegisterWithCapabilities` | `(s identifier, u capabilities)` | |
| AgentManager | `Unregister` | `()` | At shutdown |
| `org.freedesktop.DBus` | signal `NameOwnerChanged`; `NameHasOwner` | `(s name, s old, s new)`; `(s) → b` | Following NetworkManager |

**Not used by the reference:** `WirelessHardwareEnabled`, the access point's `Flags` (privacy bit), `GetAllAccessPoints`, `Connection.Active.StateChanged`, `Settings.NewConnection`, `Settings.ConnectionRemoved`, `Settings.Connection.Updated`, `Settings.Connection.Save`, the ObjectManager interface, checkpoints.

**Not ported**, though the reference's service has them: the VPN pass of every refresh (profile list, active VPN watchers), cellular, the origin tracking of `WirelessEnabled` changes (it only feeds the OSD and hooks, D55), the public-IP lookup.

### Following NetworkManager

- At start the reference calls `NameHasOwner` (synchronously) and attaches if NetworkManager is there; then `NameOwnerChanged` for that name: new owner empty → detach; otherwise detach and attach again.
- **Attach:** subscribe to the manager's `PropertiesChanged`, rebind (below), start a scan.
- **Detach:** drop every subscription and cached object path, clear the access point and saved lists, end the scan, reset the state to its defaults, fail any pending Wi-Fi switch completion, and emit once if a state had been published. A new NetworkManager instance numbers its objects afresh, so replies still in flight from the old one are discarded (the reference swaps a lifetime token).
- **Shelly:** `g_bus_watch_name_on_connection()` replaces both calls and reports the initial owner without blocking. One `GCancellable` per attached instance, cancelled on vanish; drop replies that come back cancelled.

### Which connection the state describes ("rebind")

The state describes one active connection and its device, "the tracked connection". Rebind is coalesced (one in flight, one queued) and runs when:

- the manager's `PropertiesChanged` (interface `org.freedesktop.NetworkManager`) names `PrimaryConnection`, `ActiveConnections`, `WirelessEnabled`, `State` or `Connectivity`;
- the tracked active connection's `PropertiesChanged` (interface `Connection.Active`) names `Devices`, `State` or `Ip4Config`;
- `Disconnect`, `DeactivateConnection` or a wired `ActivateConnection` has replied.

Steps:

1. `Get(org.freedesktop.NetworkManager, PrimaryConnection)`.
2. `/` (nothing has finished activating) or an error: **find the physical link** with "activated allowed" false.
3. Otherwise `GetAll(Connection.Active)` on it. `Type` `vpn` or `wireguard`: find the physical link with "activated allowed" true. Anything else: **adopt** (primary path, first entry of `Devices`); if the `GetAll` failed, adopt the primary with no device.
4. **Find the physical link:** `GetDevices`, then `GetAll(Device)` on each. Consider devices whose `DeviceType` is 1 (ethernet), 2 (Wi-Fi) or 8 (modem) and whose `ActiveConnection` is not `/`. Tier 2 when "activated allowed" and `State` = 100; tier 1 when `State` is 40 to 99; otherwise skip. Rank: ethernet 2, Wi-Fi 1, modem 0. Score = tier × 10 + rank; the highest wins, the first seen on a tie; none means nothing is tracked. Adopt (that device's `ActiveConnection`, the device). Without a primary connection an activated device is not trusted: it may be a bridge or bond port that is up long before the link it feeds, so only a device mid-activation is shown (as connecting).
5. **Adopt** (connection, device): if the connection path changed, move the `Connection.Active` watch to it. If the device changed, watch its `PropertiesChanged`: `Device` naming `Ip4Config`, `State` or `Interface` → refresh; `Device.Wireless` naming `ActiveAccessPoint` → track that access point, refresh. Then `GetAll(Device.Wireless)` on the device (fails for other device types; ignore) to read `ActiveAccessPoint` and track it. Tracking an access point watches its `PropertiesChanged` for `Strength` or `Ssid` → refresh. Finally refresh.

### Reading the state (the last step of every refresh)

In sequence:

1. `GetAll(org.freedesktop.NetworkManager)` → `wirelessEnabled` from `WirelessEnabled`.
2. A connection is tracked: `GetAll(Connection.Active)` → `connected` = `State` == 2, `resolving` = `State` == 1.
3. A device is tracked: `GetAll(Device)` → `interfaceName` from `Interface`; `kind` from `DeviceType`: 2 Wireless; 8 Cellular; 1, 10, 11, 13, 15 Wired; anything else stays Unknown (WireGuard, tun and other overlays must not read as wired). If `Ip4Config` is not `/`: `GetAll(IP4Config)` → `ipv4` = the first non-empty `AddressData[i]["address"]`, else the first `u` of `Addresses[0]`, whose lowest byte is the first number of the dotted quad.
4. The device is Wi-Fi and an access point is tracked: `GetAll(AccessPoint)` → `ssid` (the bytes as they are), `signalStrength` from `Strength`, `frequencyMhz` from `Frequency`.
5. `scanning` and `hotspotActive` come from the service's own flags.

Nothing tracked: every field keeps its default (kind Unknown, not connected) except `wirelessEnabled`.

### Refresh

A refresh runs, in parallel, the access point walk and the saved-profile walk (and the VPN pass, not ported), then reads the state, then emits once if the state, the access points, the saved SSIDs or the saved wired profiles changed, or if a user action asked for an emit (so the UI sees its action finish even when nothing changed). One refresh in flight, one queued. Triggers: every rebind; a Wi-Fi device's `PropertiesChanged` naming `AccessPoints` or `LastScan` (`Device.Wireless`) or `State` (`Device`); the tracked device and access point changes above; the end of every action; a scan starting or timing out.

### Access points and scans

- **Walk:** `GetDevices`; `GetAll(Device.Wireless)` on each (an error means "not Wi-Fi"). Every Wi-Fi device found gets a `PropertiesChanged` watch, kept until detach. `Mode` = 3 (access point): set `hotspotActive` and list nothing from that device. Otherwise `GetAccessPoints`, then `GetAll(AccessPoint)` on each: `Ssid`, `Strength`, `WpaFlags`, `RsnFlags`; active when the path equals the device's `ActiveAccessPoint`. Drop empty SSIDs, then merge (Access points). The service orders active first, then by strength; the panel sorts again.
- **Merge rule, exactly:** for each entry, if no entry has its SSID yet, add it. If the new one is active: it replaces the kept one unless the kept one is active and at least as strong, in which case the kept one is just marked active. If the new one is not active and the kept one is: keep. Neither active: the stronger one's path, device, strength and security win.
- **Security:** `secured` = `WpaFlags` ≠ 0 or `RsnFlags` ≠ 0. Key management from `RsnFlags`: `0x2000` (EAP Suite B 192) → `wpa-eap-suite-b-192`; else `0x200` (802.1X) → `wpa-eap`; else `0x400` (SAE) → `sae`; else `0x800` or `0x1000` (OWE, OWE transition) when none of `0x100`, `0x200`, `0x400`, `0x2000` is set → `owe`; else `wpa-psk`. Credentials are needed when secured and not OWE.
- **Scan:** walk the devices again (`GetDevices`, `GetAll(Device.Wireless)`), skip `Mode` 3, take as baseline the largest `LastScan`. `RequestScan({})` on each device. At the first success: `scanning` true, remember the baseline, start a 30 s timer, refresh. Errors are logged at debug level only (NetworkManager refuses while the device is unavailable, and rate-limits). The scan ends when a Wi-Fi device's `LastScan` changes to a value above the baseline or below 0 (NetworkManager sets −1 when the device becomes unavailable), when the timer fires (then refresh with an emit), when Wi-Fi turns off, or at detach. A generation counter discards replies from an older scan request.
- **Radio switched on:** no `RequestScan`: the device is still leaving the Unavailable state and would refuse, and NetworkManager scans by itself. Mark scanning with the current baseline and refresh, so the `LastScan` watch ends it.
- Scans also start at attach and when the panel opens.

### Saved profiles

On every refresh: `ListConnections`; on each profile `GetAll(Settings.Connection)` → `Flags`, `Filename`, and skip it when `Flags & 0x1` (unsaved) and `Filename` is empty (a profile only in memory, such as one being tried). Then `GetSettings`:

- `connection.type` = `802-3-ethernet` → the wired list (sorted by path, unique), used by "reconnect wired".
- `802-11-wireless.ssid` (ay) present and `802-11-wireless.mode` not `ap` → a saved SSID (sorted, unique). Hotspot profiles are neither listed as saved nor forgotten.

"Saved" also answers false while an attempt the service started for that SSID is pending. No signal is used; see proposed point 10.

### Connecting

From the panel:

- Row click, not active: needs credentials and not saved → credentials card; otherwise `activateAccessPoint(ap)`.
- Card, Connect: 802.1X → validate, then `activateEnterpriseAccessPoint(ap, credentials)`; otherwise a non-empty password → `activateAccessPoint(ap, psk)`.

`activateAccessPoint(ap)`, without a secret:

1. Saved → `ActivateConnection("/", device, access point)`. Success → watch the activation, with no profile of ours to save or delete. Error → if the network needs no credentials, go to step 2; else the failure message with the request-error text.
2. Not saved and no credentials needed → add and activate without a secret. Credentials needed → nothing (the panel opens the card instead).

`activateAccessPoint(ap, psk)` refuses an 802.1X network (logged); otherwise add and activate with the psk. `activateEnterpriseAccessPoint` refuses unless the network is 802.1X, not Suite B, and the credentials validate; then add and activate with them. Each also returns at once when the network is already active.

**Add and activate.** The settings carry only what is listed; NetworkManager completes the rest (the `connection` setting with id, uuid and type, and `802-11-wireless` with SSID and mode) from the access point passed as specific object.

| Network | Settings `a{sa{sv}}` |
|---|---|
| Open | `{}` |
| PSK | `{"802-11-wireless-security": {"key-mgmt": <"wpa-psk">, "psk": <password>}}` |
| SAE | `{"802-11-wireless-security": {"key-mgmt": <"sae">, "psk": <password>}}` |
| OWE | `{"802-11-wireless-security": {"key-mgmt": <"owe">}}` |
| 802.1X | `{"802-11-wireless-security": {"key-mgmt": <"wpa-eap">}, "802-1x": {…}}` |

The `802-1x` setting:

```
"eap":                 <as ["peap"]> or <as ["ttls"]>
"identity":            <s>
"phase2-auth":         <s "mschapv2" | "pap" | "mschap" | "chap">
"password":            <s>
"anonymous-identity":  <s>     only when not empty
"system-ca-certs":     <b true>                                    when no CA path is given
"ca-cert":             <ay "file://" + path + one NUL byte>        when one is (never both)
"domain-suffix-match": <s>     only when not empty
```

No `pmf`, no secret flags: `psk-flags` and `password-flags` stay 0, so NetworkManager keeps the secret in the profile (system-owned). Empty optional strings are left out because NetworkManager treats an empty string as set.

Options `a{sv}`: `{"persist": <"memory">}` and nothing else (no `bind-activation`). The `result` dictionary of the reply is ignored. If the call fails with `org.freedesktop.DBus.Error.UnknownMethod` (NetworkManager without `AddAndActivateConnection2`), the same settings go to `AddAndActivateConnection(settings, device, access point)`; that call writes the profile to disk at once, and the delete-on-failure below still removes it. Any other error raises the failure message with the request-error text.

**Watching an activation** (both paths), given the active-connection path from the reply (nothing to watch when it is `/`):

1. Subscribe to the device's `StateChanged(u new, u old, u reason)`; when `new` is 120 (failed), remember `reason`. NetworkManager sends it before it deactivates the connection, so the reason is known by step 3.
2. Subscribe to the active connection's `PropertiesChanged` (interface `Connection.Active`, key `State`), and `Get(Connection.Active, State)` once in case it has already moved.
3. `State` 2 (activated): success. If the attempt created a profile, `Update2({}, 0x1, {})` on it (empty settings keep the current ones; `0x1` = to disk), then refresh.
   `State` 4 (deactivated): if a failure reason was remembered, raise the failure message for it; with none (cancelled, replaced) show nothing. If the attempt created a profile, `Delete()` it. Then refresh.
   States 1 and 3 are ignored. Pending activations are keyed by active-connection path and end at state 2 or 4.

Success and failure are read from the `State` property, not from the active connection's own `StateChanged` signal, and the reason is NetworkManager's **device** state reason.

**Device state reasons → text** (title "Could not connect to {ssid}", notification app name "Network"):

| `reason` | Text |
|---|---|
| 7 no secrets, 8 supplicant disconnected | "The password was rejected or not provided." |
| 11 supplicant timeout | "The network did not respond in time." |
| 53 SSID not found | "The network is no longer in range." |
| 5 IP configuration unavailable, 15 DHCP start failed, 16 DHCP error, 17 DHCP failed | "Connected to the network but could not get an IP address." |
| anything else | "NetworkManager could not complete the connection." |

**Request errors** (NetworkManager refused a call before activation began):

| D-Bus error name | Text |
|---|---|
| `org.freedesktop.NetworkManager.PermissionDenied` | The permission text (Shelly's wording, Failures) |
| `org.freedesktop.DBus.Error.NoReply`, `org.freedesktop.DBus.Error.Timeout` | "NetworkManager did not answer. …" |
| anything else | The error's message, verbatim |

In GDBus, read remote names with `g_dbus_error_get_remote_error()`. A call that times out on the client side fails with `G_IO_ERROR_TIMED_OUT` and no remote name: treat it as NoReply. Keep the default timeout (−1, 25 s, as sd-bus's default in the reference).

A wrong password on a new network does not end the attempt at once: NetworkManager asks the registered agents for a new secret (`GetSecrets` with "allow interaction" and "request new"), so the agent prompt appears; cancelling it ends the attempt with reason 7. This is NetworkManager's behaviour, not code in the reference; confirm it on a real machine.

### Wi-Fi on and off

On:

1. **rfkill** (synchronous in the reference). Read `/sys/class/rfkill/rfkill*/index`, `type`, `soft`, `hard`. No entry of type `wlan`: skip. Every `wlan` entry already unblocked: skip. Otherwise open `/dev/rfkill` write-only and write one `struct rfkill_event` from `<linux/rfkill.h>`: `idx` 0, `type` `RFKILL_TYPE_WLAN`, `op` `RFKILL_OP_CHANGE_ALL`, `soft` 0, `hard` 0. That unblocks every WLAN switch, including ones that appear later; radios often sit behind several switches (driver and vendor platform module). A hard block on any entry is logged, not obeyed: vendor switches report stale hard blocks, and the kernel re-reads the hardware state while applying the change. A failure (for example no write access) is logged and NetworkManager is tried anyway. Write access normally comes from systemd-logind's `uaccess` tag on `/dev/rfkill` for the active session.
2. `org.freedesktop.DBus.Properties.Set("org.freedesktop.NetworkManager", "WirelessEnabled", <true>)`.

Off: only the `Set` with `<false>`.

The `Set` is polkit-gated (`org.freedesktop.NetworkManager.enable-disable-wifi`). Its reply is the "write returned" half of the panel switch's wait; the "state seen" half comes from the next state read. An error completes the wait as failed. `WirelessHardwareEnabled` is not read; nothing in the UI mentions a hard block.

### Disconnect, reconnect wired, forget

- **Disconnect:** kind Wired and a device tracked → `Device.Disconnect()` on that device; it stays down until activated by hand. Otherwise, with a connection tracked → `DeactivateConnection(tracked active path)`. Then rebind. Errors are logged.
- **Reconnect wired** (the `plug` button, right click): nothing if a wired connection is already up. Otherwise `ActivateConnection(profile, "/", "/")` for each saved wired profile in path order; on an error (typically "no suitable device" for a profile whose card is absent) try the next; on the first success, rebind. All failing: logged, refresh.
- **Forget(ssid):** if the state is Wi-Fi, connected, to this SSID, disconnect first (not awaited). Then `ListConnections`, `GetSettings` on each, and `Delete()` on every client profile with that SSID (`mode` not `ap`; profiles only in memory included). A refused delete (a system profile with no polkit agent) is logged. Refresh when every reply is in.

### Secret agent

**Exported** at `/org/freedesktop/NetworkManager/SecretAgent`, interface `org.freedesktop.NetworkManager.SecretAgent`, on the same system-bus connection that registers: NetworkManager calls back the unique name that registered.

| Method | Signature | Reference |
|---|---|---|
| `GetSecrets` | `(a{sa{sv}} connection, o connection_path, s setting_name, as hints, u flags) → (a{sa{sv}} secrets)` | Reply deferred until the user answers |
| `CancelGetSecrets` | `(o connection_path, s setting_name) → ()` | Ends the pending request with `AgentCanceled`, without comparing path or setting |
| `SaveSecrets` | `(a{sa{sv}} connection, o connection_path) → ()` | Keyring only |
| `DeleteSecrets` | `(a{sa{sv}} connection, o connection_path) → ()` | Keyring only |

**Registration:** `AgentManager.RegisterWithCapabilities(s "org.noctalia.SecretAgent", u 0x1)` (0x1 = VPN hints), synchronous, when the agent starts with NetworkManager on the bus and again each time NetworkManager gets a new owner (a pending request is first ended with `AgentCanceled`). A failure is logged and the agent stays unregistered until NetworkManager's next appearance. `Unregister()` at shutdown, synchronous. The agent object exists even while NetworkManager is absent. Shelly uses its own identifier and no capabilities (proposed point 12).

**GetSecrets** as the reference handles it, with the keyring step removed:

1. `setting_name` is neither `802-11-wireless-security` nor `802-1x` (`vpn` is dropped) → error `NoSecrets`.
2. A request is already pending → `NoSecrets` (one slot).
3. `flags & 0x1` (allow interaction) is clear → `NoSecrets`.
4. Otherwise hand the request to the panel: SSID = the bytes of `connection["802-11-wireless"]["ssid"]` (may be empty), and the setting name. With no handler → `NoSecrets`.

`hints` are not read for Wi-Fi. `flags & 0x2` (request new) mattered only to the keyring. NetworkManager's other flags (0x4 user requested, 0x40000000 no errors, 0x80000000 only system) are not looked at. A `802-11-wireless-security` request is always answered with `psk`, so a WEP or LEAP profile made by another tool cannot be answered correctly.

**Replies:**

- Submit → `{"802-11-wireless-security": {"psk": <s>}}`, or for `802-1x` `{"802-1x": {"password": <s>}}`. Only that key.
- The user cancels, or the panel declines because a user-started prompt is open → error `org.freedesktop.NetworkManager.SecretAgent.UserCanceled`. NetworkManager then stops asking, and the attempt fails.
- `org.freedesktop.NetworkManager.SecretAgent.NoSecrets` → NetworkManager tries the user's next agent.
- `CancelGetSecrets` from NetworkManager, NetworkManager changing owner, the agent shutting down → `org.freedesktop.NetworkManager.SecretAgent.AgentCanceled`.

NetworkManager registers these error names under the SecretAgent interface; the "SecretManager" names in its documentation are not recognised (reference comment).

**Hand-off to the panel:** the agent calls one callback, set by the panel object (which lives for the whole session), with {SSID, setting name}. The panel replaces any agent prompt it shows, or declines the new one if a user-started prompt is open; shows the credentials card in its plain form; and **opens itself** (the control center on its Network tab) on every request, even when closed. Closing the panel leaves the request pending; NetworkManager gives up on its own after its timeout. The card disappears when the agent no longer has a pending request. Connect → `submitSecret(value)`; Cancel → `cancelSecret()`. When the panel object is destroyed it cancels any pending request. In Shelly the agent belongs to the network service, which emits a "secret requested" signal for the UI (`ARCH-10`). With GDBus, keep the `GDBusMethodInvocation` of the pending `GetSecrets` and answer later with `g_dbus_method_invocation_return_value()` (type `(a{sa{sv}})`) or `g_dbus_method_invocation_return_dbus_error()`.

### Where the reference blocks its main loop

| Call | Where | Shelly |
|---|---|---|
| `org.freedesktop.DBus.NameHasOwner` | service and agent constructors | `g_bus_watch_name_on_connection()` |
| `AgentManager.RegisterWithCapabilities` | agent start, each NetworkManager reappearance | Asynchronous call; log a failure |
| `AgentManager.Unregister` | shutdown | Asynchronous, fire and forget; NetworkManager also drops an agent whose bus name goes away |
| rfkill: sysfs reads, open and write of `/dev/rfkill` | `setWirelessEnabled(true)` | A worker (`GTask`), then the `Set` from its callback (proposed point 11) |
| `GetUnitFileState` (systemd) | backend choice | Not needed: NetworkManager only |
| Match rules for every signal subscription | each watch made during a rebind | sdbus-c++ adds them through sd-bus, which appears to wait for the bus daemon's reply (not verified: sdbus-c++ is a system library, not in the checkout). GDBus `g_dbus_connection_signal_subscribe()` does not block |

Every other call in the reference is asynchronous.

### Constants

| Name | Values used |
|---|---|
| `NMDeviceType` | 1 ethernet, 2 Wi-Fi, 8 modem, 10 bond, 11 VLAN, 13 bridge, 15 team |
| `NMDeviceState` | 40 prepare (start of "activating"), 100 activated, 120 failed |
| `NMActiveConnectionState` | 1 activating, 2 activated, 4 deactivated |
| `NMDeviceStateReason` | 5, 7, 8, 11, 15, 16, 17, 53 (Failures table above) |
| `NM80211Mode` | 3 access point |
| `NM80211ApSecurityFlags` | 0x100 PSK, 0x200 802.1X, 0x400 SAE, 0x800 OWE, 0x1000 OWE transition, 0x2000 EAP Suite B 192 |
| `NMSettingsConnectionFlags` | 0x1 unsaved |
| `NMSettingsUpdate2Flags` | 0x1 to disk |
| `GetSecrets` flags | 0x1 allow interaction, 0x2 request new |
| Agent capabilities | 0x1 VPN hints |
| Timers | scan 30 s; panel action lock 6 s; tooltip refresh 1 s |

## Points decided

The reference and Shelly's scope pull apart at six points. The owner accepted each proposal on 2026-11-16 (D52 to D57 in `docs/DECISIONS.md`).

1. **802.1X form.** It is part of the reference's Wi-Fi panel but is the largest single piece of it. Decided: kept (PEAP and TTLS with a password, as the reference).
2. **Secret agent.** Without one, a saved network whose password has changed cannot ask again; the user has to forget it and reconnect. Decided: keep the agent for Wi-Fi secrets only; no keyring storage (it would add libsecret, which the owner declined for history, D44). Consequence: a profile made by another tool with a "this user only" password asks for it on every connection.
3. **Failure messages before M5.** The reference uses a notification; Shelly's notifications arrive in M5, the panel in M3. Decided: show the message in the panel's error line in M3, and also as a toast from M5.
4. **Wi-Fi OSD.** The reference shows an OSD when the radio is switched. `OSD-03` dropped that kind "because Shelly has no matching feature"; now it has one. Decided: stays dropped.
5. **Wired label.** The reference shows the interface name; `NET-01` says "Ethernet". Decided: "Ethernet", as the requirement.
6. **Right click.** The requirements now say "As reference", which is the `network-toggle` action above: it can turn Wi-Fi off with one click. Decided: kept.

## Proposed points (2026-11-17, not decided)

Found while checking against the local checkout. Points marked **owner** change what the user sees or the scope; the others are for the porter to settle, recording the choice in `docs/DECISIONS.md`.

7. **Where an agent prompt appears (owner).** The reference opens its control center, which always exists. Shelly's panel opens near the Network widget (`NET-03`), and a layout may have no Network widget. Proposed: open the panel at the Network widget of the bar on the focused output, else of the first bar that has one; with no Network widget anywhere, answer `NoSecrets` at once.
8. **Glyph without a Wi-Fi device (owner).** `WirelessEnabled` does not depend on hardware, so a wired-only machine with its cable out shows `wifi-question` in the reference. Proposed: with no Wi-Fi device, show `ethernet-off` when nothing is connected; keep the reference glyphs otherwise.
9. **The `NET-04` tooltip, and NetworkManager leaving while the panel is open.** The reference has no text for "the click does nothing". Proposed: with NetworkManager off the bus, the tooltip reads "Network service unavailable" and "Install and enable NetworkManager to manage networks from here." (the Shelly detail text this file already chose); with no Wi-Fi device, the usual rows plus "Wi-Fi: No device". A panel already open when NetworkManager leaves shows what the reference shows: the "Current Connection" heading with no row, and "Network service unavailable" in place of the Wi-Fi card.
10. **Saved profiles from signals.** The reference lists and reads every profile on every refresh, and refreshes on every strength change of the active access point. Proposed: keep a cache, filled at attach and updated from `Settings.NewConnection(o)`, `Settings.ConnectionRemoved(o)` and each profile's `Settings.Connection.Updated()`. Same result, much less traffic (`NFR-02`).
11. **rfkill off the main loop.** Run the sysfs read and the `/dev/rfkill` write in a `GTask` worker; set `WirelessEnabled` from its completion (`NFR-01`).
12. **Agent identifier.** `org.noctalia.SecretAgent` cannot be used (`REF-22`). Proposed: `io.shelly.Shell` (D39), capabilities 0, since VPN is dropped.
13. **CancelGetSecrets** should end the pending request only when `connection_path` and `setting_name` match it.
14. **SaveSecrets and DeleteSecrets**, with no keyring (D53): reply with an empty success and store nothing.
15. **Empty password in an agent prompt.** The reference sends it; proposed: ignore Connect and Enter on an empty field, as for a network the user clicked.
16. **SSIDs that are not valid UTF-8.** The reference keeps the raw bytes and its renderer copes. GTK labels need valid UTF-8. Proposed: compare and match on the raw bytes; display `g_utf8_make_valid()` of them.
17. **WEP networks.** The reference shows them as open and tries to join them without security, which fails. Proposed: keep as the reference; WEP is not in the requirements.
18. **The `AddAndActivateConnection` fallback** serves only NetworkManager versions without `AddAndActivateConnection2`. Proposed: keep it, since it is a few lines, unless §8 sets a minimum NetworkManager version.
