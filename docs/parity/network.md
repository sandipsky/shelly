# Parity: Network widget and Wi-Fi panel

Parity record for `NET-01` to `NET-05` (`REF-10`). Shelly's Network widget has `[NEW]` settings and `[REF]` data and panel; the panel was added by the owner on 2026-11-16 (D41, D50).

## Source

Read from the upstream repository at tag **v5.5.0** (commit `c2573248a89470383e41b8e1ac432424691cbc1f`, `VERSION` = 5.5.0), in a temporary clone, on 2026-11-16. The local checkout `../noctalia-main` was not on the machine used. The owner confirmed the reference is the v5.5.0 release (D31), so the two should be the same; if the local checkout differs anywhere, it wins (`SCOPE-02`).

| File | Read | What it holds |
|---|---|---|
| `src/shell/control_center/tabs/network_tab.h`, `.cpp` | in full | The panel: the reference has no network panel of its own, it is the Network tab of the control center |
| `src/shell/bar/widgets/network_widget.h`, `.cpp` | in full | Bar widget: glyph, label, tooltip |
| `src/shell/bar/widget_gesture_defaults.cpp` | network entry | Default click actions |
| `src/dbus/network/network_types.h` | in full | `NetworkState`, `AccessPointInfo` |
| `src/dbus/network/inetwork_service.h`, `.cpp` | in full | Service interface; IPC commands |
| `src/dbus/network/network_display.h`, `.cpp` | in full | State to glyph, signal bands, frequency bands |
| `src/dbus/network/network_manager_security.h` | in full | Security type from an access point's flags |
| `src/dbus/network/enterprise_credentials.h` | in full | 802.1X form model and validation |
| `src/dbus/network/network_manager_service.h` | in full | NetworkManager backend, interface |
| `src/dbus/network/network_manager_service.cpp` | **in part** (connect, failure reporting, radio switch, disconnect, access-point list; about 400 of 2932 lines) | NetworkManager backend |
| `src/dbus/network/network_secret_agent.h`, `network_secret_keyring.h` | headers only | Secret agent and keyring storage |
| `src/dbus/network/external_ip_service.*` | skimmed | Public-IP lookup |
| `docs/user/bar/widgets/network.mdx`, `example.toml`, `assets/translations/en.json` | network parts | Settings, defaults, UI strings |

**Not read:** `iwd_*`, `wpa_supplicant_service.*`, `vpn_auth_dialog.*`, the `.cpp` of the secret agent and keyring, the modem service, and the rest of `network_manager_service.cpp` (state tracking, rebinding to the active device, saved-connection scan). The last one must be read in full when the service is ported (task 3.4); this file fixes behaviour, not the D-Bus call sequence.

## Settings

### Reference: `[widget.network]`

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `show_label` | bool | `true` | — | **Kept** as `NET-01`, default **off** (`[NEW]`, §11 row 6) |
| `glyph_position` | string | `"before"` | `before`, `after` | Dropped: not in `NET-01` |
| `peek` | bool | `false` | — | Dropped: Shelly has no peek |
| `peek_delay_ms` | int | `100` | 0 to 2000 | Dropped with `peek` |
| `vpn_status` | string | `"replace"` | `replace`, `both`, `hidden` | Dropped: no VPN (below) |
| `show_vpn_label` | bool | `false` | — | Dropped: no VPN |

### Reference: elsewhere

| Key | Type | Default | Shelly |
|---|---|---|---|
| `[shell] external_ip_enabled` | bool | `false` | Dropped. It calls `https://api.noctalia.dev/ip`, which `REF-20` forbids. |

The panel itself has no settings in the reference. Shelly adds none (`SCOPE-01`).

## Service

### Backends

The reference picks NetworkManager when it is on the bus, otherwise a standalone wpa_supplicant, otherwise iwd. **Shelly: NetworkManager only** (`NET-04`, §8). The wpa_supplicant and iwd backends are dropped.

The service follows the `org.freedesktop.NetworkManager` bus name: NetworkManager may start after the shell or restart. While it is off the bus the state reads as defaults, actions do nothing, and the UI shows "unavailable" (`NFR-04`).

### State

| Field | Meaning | Shelly |
|---|---|---|
| `kind` | Unknown, None, Wired, Wireless, Cellular | Kept without Cellular |
| `connected` | The primary connection is fully up | Kept |
| `resolving` | Activating, not connected yet | Kept |
| `wirelessEnabled` | Wi-Fi radio on | Kept |
| `scanning` | A scan is running | Kept |
| `hotspotActive` | A Wi-Fi device runs as an access point | Kept, display only |
| `ssid`, `signalStrength` (0 to 100), `frequencyMhz` | Wi-Fi only | Kept |
| `ipv4` | First address, dotted quad | Kept |
| `interfaceName` | For example `wlan0` | Kept |
| `vpnActive`, `vpnConnected`, `cellularActive` | | Dropped |

### Access points

Each has: SSID, strength 0 to 100, secured or not, key management, active or not.

- Access points with an **empty SSID are left out**. The reference cannot join a hidden network; neither can Shelly.
- Entries are **merged by SSID**, keeping the strongest; the merged entry is active if any was.
- "Secured" is any WPA or RSN flag. Key management comes from the RSN flags, in this order: Enterprise 192-bit (`wpa-eap-suite-b-192`), Enterprise (`wpa-eap`), SAE (`sae`), OWE (`owe`, only when nothing passworded is advertised too), else PSK (`wpa-psk`).
- OWE is secured (lock shown) but asks for no password.
- A network is "saved" when a NetworkManager profile has its SSID.

### Actions

| Action | Reference behaviour |
|---|---|
| Scan | `RequestScan` on every Wi-Fi device. `scanning` clears when the device's `LastScan` moves, or after **30 s**. |
| Connect, saved network | `ActivateConnection` with connection `/`, so NetworkManager chooses the matching profile. If that fails and the network needs no credentials, fall through to "new network". |
| Connect, new network | `AddAndActivateConnection2` with `persist = memory` (falling back to `AddAndActivateConnection` on older NetworkManager). The profile is **written to disk only after activation succeeds** and **deleted if it fails**, so a mistyped password leaves nothing behind. |
| Connect, open network | As new network, no security settings. |
| Wi-Fi on | Clear the rfkill soft block for WLAN first, then set `WirelessEnabled`. A hard block is logged. |
| Wi-Fi off | Set `WirelessEnabled` to false. |
| Disconnect | Wired: `Device.Disconnect`, because deactivating would be undone at once by autoconnect. Otherwise deactivate the active connection. |
| Reconnect wired | Activate a saved wired profile, when one exists and nothing is connected. |
| Forget | Delete **every** saved profile with that SSID. |

All calls are asynchronous; the `WirelessEnabled` write is polkit-gated and may wait on authorisation (`NFR-01`).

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
| Anything else | "NetworkManager could not complete the connection." |

**Shelly:** the texts are kept, with "NetworkManager" as written. Until the notification feature exists (M5), the message is shown in the panel (D54).

### Secret agent

The reference registers a NetworkManager secret agent. NetworkManager calls it when it needs a secret it does not have: a saved network whose password changed, or a profile made by another tool whose secret is "agent-owned". The agent holds one request at a time, rejects others, and the panel shows a password prompt for it; if the panel is closed, the reference opens it. A second part stores agent-owned secrets in the Secret Service keyring (the schema nm-applet and GNOME Shell use).

**Shelly:** the agent is kept for Wi-Fi secrets; the VPN part and the keyring storage are dropped (D53).

## Bar widget

### Glyph

| State, checked in this order | Glyph |
|---|---|
| Wired, connected | `ethernet` |
| Wired, not connected | `ethernet-off` |
| Wired, activating | A spinner replaces the glyph |
| Wi-Fi radio off | `wifi-off` |
| Hotspot running | `access-point` |
| State unknown | `wifi-question` |
| Wi-Fi connected, signal ≥ 80 | `wifi` |
| … ≥ 60 | `wifi-3` |
| … ≥ 35 | `wifi-2` |
| … ≥ 15 | `wifi-1` |
| … below 15 | `wifi-0` |
| Anything else (radio on, not connected) | `wifi-exclamation` |

While NetworkManager is off the bus the state is the default one: radio off, so `wifi-off`. The widget is never dimmed. All of these names are outline glyphs and must compile against the font (`DS-31`).

### Label

Wi-Fi: the SSID. Wired: the reference shows the **interface name**, or "Wired" when it has none. Not connected: empty.

**Shelly differs, by requirement:** `NET-01` says the label is the network name or "Ethernet", and `NET-02` hides the label on a vertical bar where the reference cuts it to three characters.

### Tooltip

The reference shows a table of rows, refreshed every second. Connected: Network, Signal (%), Band (`2.4 GHz` for 2400 to 2500 MHz, `5 GHz` for 4900 to 5924, `6 GHz` for 5925 to 7125, `60 GHz` for 57000 to 71000; left out when the frequency is unknown), Interface, IP, WAN IP, Download, Upload, VPN, Networks (count in range). Not connected: Network ("Not connected" or "Connecting"), Wi-Fi (On or Off), Scanning, Networks.

**Shelly:** the requirement lists connection name, signal strength and local address. Kept from the reference: the "Not connected", "Connecting" and Wi-Fi On/Off wording, and the band where known. Dropped: WAN IP (`REF-20`), VPN, cellular rows, Download and Upload (not in the requirement), the network count.

### Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | Open the control center on its Network tab | Toggle the Wi-Fi panel (`NET-03`) |
| Right click | `network-toggle` | The same action, without an IPC command (`SCOPE-01`) |
| Scroll | — | — |

`network-toggle`, in order: Wi-Fi connected or connecting → turn the radio off. Wired connected or connecting → disconnect. Otherwise, radio off → turn it on. Otherwise a saved wired profile can be activated → activate it. Otherwise nothing.

## Panel

The reference's tab, top to bottom. Shelly builds it from its own components (Panel, Card, Row, Switch, Button, text field, Dropdown; `DS-20`), near the widget (`NET-03`).

### 1. Current connection

A card titled "Current Connection" with one row:

- **Title**, bold: the SSID; or the wired interface name ("Wired connection" without one); or "Not connected".
- **Detail**, caption: parts joined by "  •  ": IPv4 address, signal percentage (Wi-Fi, when above 0), band (Wi-Fi, when known). Not connected: "Wi-Fi is on" or "Wi-Fi is off".
- **Button**, glyph only: `plug-off`, destructive, while connected → disconnect. `plug`, default, while not connected and a wired profile can be activated → reconnect. Hidden otherwise.
- After a click the button is **disabled until the connected state flips, or 6 s**, so a click on stale state cannot fire the opposite action.

Network service unavailable: title "Network service unavailable", the row hidden. The reference's detail text names three backends; Shelly's says "Install and enable NetworkManager to manage networks from here."

### 2. Credentials card

Hidden unless a prompt is pending. It scrolls with the list, sits above it, and the list scrolls to the top when it appears.

- **Title:** "Enter password for {ssid}", or "Sign in to {ssid}" for 802.1X, or "Enter password" without an SSID.
- **Error line** (error colour, up to 4 lines), hidden when empty. The card stays open when an error shows, so the user can correct the field.
- **Password field**, masked, with a reveal button (`eye` / `eye-off`), then **Connect** and **Cancel**. Enter in the field submits. An empty password does nothing for a PSK network.
- The first field takes keyboard focus when the prompt appears. The panel therefore takes keyboard focus (`DS-42`).
- Closing the prompt, by either button, clears every field and resets the reveal state. The password is never logged or stored by Shelly (`NET-05`).

**802.1X form**, shown above the password field for an enterprise network:

| Field | Values | Default |
|---|---|---|
| EAP method | PEAP, TTLS | PEAP |
| Inner authentication | MSCHAPv2, PAP, MSCHAP, CHAP | MSCHAPv2. Fixed to MSCHAPv2 and disabled while PEAP is chosen. |
| Identity | text | — required |
| Anonymous identity (optional) | text | left out of the profile when empty |
| Server domain suffix | text | optional |
| CA certificate path (optional) | text | empty means the system CA store; a path replaces it |

Validation, each with the reference's message: identity missing ("Enter the identity your organization issued you."); password missing ("Enter your password."); PEAP with another inner method ("PEAP requires MSCHAPv2 inner authentication."); certificate path not starting with `/` ("The certificate path must be absolute, starting with /."). An Enterprise 192-bit network cannot be joined with a password; the card says so as soon as it opens: "This network requires certificate-based authentication (EAP-TLS), which is not supported yet."

A prompt started by the user (clicking a network) outranks one from the secret agent: an agent request arriving meanwhile is declined so that typed text is not thrown away. An agent prompt disappears by itself when NetworkManager withdraws the request.

### 3. Wi-Fi card

Header: the title "Wi-Fi", a **spinner** while scanning, a **rescan button** (`refresh`), and the **Wi-Fi switch**.

- The switch shows the requested position and is **disabled until both the write has returned and the new state has been seen**; if the write fails it goes back.
- Opening the panel starts a scan.

Body, when there are networks, in three groups:

1. The **active** network, with no heading.
2. **Saved**: a small heading pill, then the saved networks in range.
3. **Available**: heading pill, then the rest.

Order inside a group: by signal **band** (the five glyph levels) strongest first, then by name. Ordering by the raw percentage is deliberately avoided: it reshuffles the rows on every scan and moves the row from under the pointer. For the same reason a scan update changes the glyph and percentage of existing rows in place and does not rebuild the list.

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
| `glyph_position`, `peek`, `peek_delay_ms` | Not in `NET-01` |
| Download and upload rate, network count in the tooltip | Not in the requirement's tooltip |
| Card opacity setting, content scale | Shelly uses its tokens (`DS-10`) |

## Edge cases to test

- NetworkManager missing at start, appearing later, restarting while the panel is open.
- No Wi-Fi device; Wi-Fi hard-blocked by rfkill.
- Wrong password on a new network: failure message shown, no profile left behind.
- Two access points with one SSID: one row, the strongest.
- An access point with an empty SSID: no row.
- OWE network: lock shown, connects without a prompt.
- Enterprise 192-bit network: the card opens with the "certificate required" message.
- A scan finishing while the pointer is over a row: the row does not move.
- Double click on disconnect: the second click does nothing.
- Switch toggled while NetworkManager rejects the write: it returns to the real state.
- An agent request arriving while the user types in a prompt: declined, text kept.
- The password field's content after Cancel, after Connect, and after the panel closes: empty.

## Points decided

The reference and Shelly's scope pull apart at six points. The owner accepted each proposal on 2026-11-16 (D52 to D57 in `docs/DECISIONS.md`).

1. **802.1X form.** It is part of the reference's Wi-Fi panel but is the largest single piece of it. Decided: kept (PEAP and TTLS with a password, as the reference).
2. **Secret agent.** Without one, a saved network whose password has changed cannot ask again; the user has to forget it and reconnect. Decided: keep the agent for Wi-Fi secrets only; no keyring storage (it would add libsecret, which the owner declined for history, D44). Consequence: a profile made by another tool with a "this user only" password asks for it on every connection.
3. **Failure messages before M5.** The reference uses a notification; Shelly's notifications arrive in M5, the panel in M3. Decided: show the message in the panel's error line in M3, and also as a toast from M5.
4. **Wi-Fi OSD.** The reference shows an OSD when the radio is switched. `OSD-03` dropped that kind "because Shelly has no matching feature"; now it has one. Decided: stays dropped.
5. **Wired label.** The reference shows the interface name; `NET-01` says "Ethernet". Decided: "Ethernet", as the requirement.
6. **Right click.** The requirements now say "As reference", which is the `network-toggle` action above: it can turn Wi-Fi off with one click. Decided: kept.
