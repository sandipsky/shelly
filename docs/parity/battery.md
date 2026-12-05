# Parity: Battery widget and popup

Parity record for `BAT-01` to `BAT-05` (`REF-10`). The Battery widget is `[NEW]`, but `BAT-04` takes its glyphs, thresholds and brightness service from the reference, and §2.5 maps it to three reference widgets and their services: `battery`, `brightness` and `power_profile`. The popup's refresh-rate row (`BAT-03` row 4) has **no counterpart in the reference**. Reference version: Noctalia **5.5.0**. The brightness and power-profile OSD kinds (`OSD-02`) and the power source for idle (`PWR-13`) are noted here only; they get their own parity work in M5 and M8.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to it.

| File | Read | What it holds |
|---|---|---|
| `src/dbus/upower/upower_service.h`, `.cpp` | in full | UPower client: device list, default battery, glyph and state-label helpers, health, charge limits |
| `src/dbus/upower/upower_charge_limit_support.cpp` | first 40 lines | sysfs charge-threshold reads (dropped feature) |
| `src/dbus/power/power_profiles_service.h`, `.cpp` | in full | power-profiles-daemon client |
| `src/system/brightness_service.h`, `brightness_poll_source.h` | in full | Brightness service interface |
| `src/system/brightness_service.cpp` | in full; scheduled brightness (`:1316-1482`) skimmed, as it is dropped (`NL-13`) | sysfs backlight, logind, ddcutil worker, inotify, IPC |
| `src/system/battery_warning_monitor.h`, `.cpp` | in full | Low-battery notifications and thresholds |
| `src/shell/bar/widgets/battery_widget.h`, `.cpp`, `battery_widget_definition.h`, `.cpp` | in full | Battery bar widget and its settings |
| `src/shell/bar/widgets/brightness_widget.h`, `.cpp`, `brightness_widget_definition.cpp` | in full | Brightness bar widget |
| `src/shell/bar/widgets/power_profile_widget.h`, `.cpp`, `power_profile_widget_definition.cpp` | in full | Power-profile bar widget |
| `src/shell/bar/glyph_value_definition.h` | the three shared fields | `glyph_position`, `peek`, `peek_delay_ms` |
| `src/shell/control_center/tabs/power_tab.cpp` | in full | The panel the battery widget opens (status, profiles, charging, health, peripherals) |
| `src/shell/control_center/tabs/monitor_tab.cpp` | brightness slider only (`:21-23`, `:60-65`, `:230-270`, `:340-380`, `:430-466`) | Slider range, throttling, echo hold-off |
| `src/shell/osd/brightness_osd.cpp` | in full | Brightness OSD trigger |
| `src/shell/bar/widget_gesture_defaults.cpp` | type defaults (`:1-125`) | Default gestures of the three widgets |
| `src/app/application_services.cpp` | `:1318-1386`, `:1547-1580` | Service wiring, change callbacks |
| `src/app/application_events.cpp` | `:100-150`, `:191-212` | Plug sounds, hooks, power-profile OSD origin rule |
| `src/config/config_types.h` | `:1571-1623` | `BrightnessConfig`, `BatteryConfig` defaults |
| `src/config/schema/config_schema_system.cpp` | `:143-199` | `[brightness]`, `[battery]` schema |
| `src/config/schema/ranges.h` | `:13`, `:50` | `kUnitRange`, `kBatteryWarningThresholdRange` |
| `src/time/time_format.cpp`; `tests/time_format_test.cpp` | `formatDuration` (`:559-592`); `:57-60` | Duration text |
| `lib/render/text/glyph_registry.cpp` | alias table (`:22-130`) | Glyph aliases |
| `src/shell/wayland/output_management_globals.h`, `.cpp` | in full | Read-only `wlr-output-management` client |
| `lib/wayland/wayland_connection.cpp` | `:70-100` | `wl_output.mode` handling |
| `src/compositors/output_backend.h`; `hyprland/`, `niri/`, `mango/`, `ext_workspace/` output backends | header in full; backends searched for `mode`, `refresh`, `power` | No mode handling anywhere |
| `docs/user/services/battery.mdx`, `brightness.mdx`; `docs/user/bar/widgets/battery.mdx`, `brightness.mdx`, `power-profile.mdx` | in full | User documentation |
| `example.toml` | `[osd.kinds]` (`:244-256`), `[brightness]` (`:344-357`), hooks (`:595-598`) | Defaults. No `[battery]` or `[widget.battery]` block exists. |
| `assets/translations/en.json` | keys under `power.*`, `control-center.power.*`, `bar.widgets.brightness.*`, `notifications.internal.battery*`, `time.*` | UI strings |

Also consulted, for row 4: Shelly's own `docs/parity/compositor-generic.md` §7 and point 13, `compositor-hyprland.md` §7.7, `compositor-niri.md` §10, `compositor-mango.md` §13.

Searches over `src/` and `lib/`: `"Capacity"` (UPower's property is **never read**), `refresh_rate`, `refreshRate`, `set_mode`, `create_configuration`, `keyword monitor` (**no mode is ever listed or set**).

**Not read:** `power_tab.h`, the rest of `upower_charge_limit_support.*`, `keyboard_backlight_service.*`, `osd_overlay.cpp`, `settings_registry_services.cpp` (how the reference GUI groups `[brightness]`), `docs/user/ipc/system-controls.mdx`.

## Settings

### Shelly's keys

| Key | Type | Default | ID |
|---|---|---|---|
| `widget.battery.visible` | bool | `true` | `WGT-01` |
| `widget.battery.show_percentage` | bool | `true` | `BAT-01` (reference `show_label` default is also `true`) |

Nothing else (Appendix A lists only these two; `SCOPE-01`). Battery is `[NEW]`, so its settings are "specified in full" (§0); the reference's values that `BAT-04` brings in are used as **constants**, not keys (point 1).

### Reference `[widget.battery]`

Defaults from `BatteryWidget::Options` (`battery_widget.h:20-32`), keys from `battery_widget_definition.cpp:20-94`.

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `display_mode` | string | `"glyph"` | `none`, `glyph`, `graphic` | Dropped: not in `BAT-01`. Behaves as `glyph`. |
| `show_label` | bool | `true` | — | **Kept** as `show_percentage` (`BAT-01`) |
| `label_content` | string | `"percent"` | `percent`, `time`, `rate`; horizontal bar only | Dropped; behaves as `percent` |
| `glyph_position` | string | `"before"` | `before`, `after` | Dropped; behaves as `before` |
| `peek` | bool | `false` | — | Dropped: Shelly has no peek |
| `peek_delay_ms` | int | `100` | 0 to 2000, step 25 | Dropped with `peek` |
| `hide_when_plugged` | bool | `false` | — | Dropped |
| `hide_when_full` | bool | `false` | — | Dropped |
| `device` | string | `"auto"` | `auto` or a UPower selector | Dropped; behaves as `auto`, without the peripheral fallback (`BAT-05`, below) |
| `warning_color` | colour | `error` role | — | Dropped; the `error` role is used |

Keys every reference widget has: as in `clock.md` ("Keys every reference widget has"), all dropped for this widget; `font_weight` too, since `BAT-01` has no Bold switch (`WGT-02`).

### Reference `[widget.brightness]` and `[widget.power_profile]`

| Key | Type | Default | Shelly |
|---|---|---|---|
| `brightness.show_glyph` | bool | `true` | Dropped with the widget |
| `brightness.show_label` | bool | `true` | Dropped with the widget |
| `brightness.glyph_position`, `peek`, `peek_delay_ms` | | `before`, `false`, `100` | Dropped with the widget |
| `brightness.show_when_unavailable` | bool | `false` | Dropped with the widget |
| `power_profile` | — | no settings of its own | Dropped with the widget |

Both widgets are dropped as widgets: `WGT-01` fixes the list of widgets, and `BAT-02`/`BAT-03` move their function into the Battery widget.

### Reference `[battery]`

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `warning_threshold` | int | `10` | 0 to 100; 0 disables | Value kept as a **constant**, the "low" threshold of `BAT-04`; no key (point 1) |
| `[battery.device."<selector>"] warning_threshold` | int | `10` | 0 to 100 | Dropped: per-device thresholds serve peripherals and notifications (point 4) |

### Reference `[brightness]`

From `config_types.h:1585-1607`, `config_schema_system.cpp:143-186`.

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `minimum_brightness` | float | `0.0` | 0.0 to 1.0, step 0.01 | Value kept as a **constant** (`BAT-04`); no key. Owner to confirm (point 1). |
| `enable_ddcutil` | bool | `false` | — | Dropped with DDC/CI (point 2); the default already means "off" |
| `ignore_mmids` | string array | `[]` | — | Dropped with DDC/CI |
| `sync_all_monitors` | bool | `false` | — | Dropped; behaves as `false` |
| `enable_scheduled_brightness`, `scheduled_day_brightness`, `scheduled_night_brightness` | bool, float, float | `false`, `1.0`, `0.5` | 0.0 to 1.0 | Dropped: `NL-13` |
| `[brightness.monitor.<match>] backend` | enum | unset = `auto` | `auto`, `none`, `backlight`, `ddcutil` | Dropped; behaves as `auto` without DDC |
| `… backlight_device` | string | unset | sysfs name or path | Dropped; automatic choice only |
| `… ddc_bus` | int | unset | — | Dropped with DDC/CI |
| `… scheduled_day_brightness`, `scheduled_night_brightness` | float | unset | 0.0 to 1.0 | Dropped: `NL-13` |

### Elsewhere

| Key | Default | Shelly |
|---|---|---|
| `[osd.kinds] brightness`, `power_profile` | `true`, `true` | Kept by `OSD-02`; M5, not this file |
| `[hooks] battery_*`, `power_profile_changed` | unset | Dropped: hooks are a non-goal (§1.3) |

## Behaviour

### Which battery the widget follows

`UPowerService::readDefaultState()` (`upower_service.cpp:491-521`), in order:

1. UPower's **DisplayDevice** (from `GetDisplayDevice`), when its `IsPresent` is true. This is UPower's combined view of the system batteries; with two packs its percentage is the combined charge.
2. Otherwise the first **system battery**: `Type` = 2 (Battery), `PowerSupply` = true, `IsPresent` = true, in object-path order (`:686-696`).
3. Otherwise the **lowest-charged peripheral** (mouse, headset, gamepad…; `:214-219`, `:698-707`).
4. Otherwise nothing; the reference widget then hides (`battery_widget.cpp:438-447`).

**Shelly:** steps 1 and 2. Step 3 is dropped: on a desktop it would show a mouse's battery, where `BAT-05` asks for a mains plug (point 5). "No battery" therefore means: DisplayDevice not present and no system battery. The same definition must serve `PWR-14`. Peripheral batteries are still tracked by the UPower service, because the Bluetooth panel's battery chip uses them (the reference matches `Serial` to the Bluetooth address, case-insensitively; `:728-738`).

Battery health uses the **first system battery** (step 2), never the DisplayDevice (`power_tab.cpp:706-725`).

### Widget glyph

`batteryGlyphName()` (`upower_service.cpp:67-90`), first match wins. Percentage is UPower's raw `Percentage`, not rounded. Names resolved through `glyph_registry.cpp:96-105` and checked against the font (outline only, `DS-31`, `DS-32`).

| Condition | Reference name | Font glyph |
|---|---|---|
| No battery (`BAT-05`, D48) | — (the reference hides the widget) | `plug` |
| `State` = Charging | `battery-charging` | `battery-charging` |
| `State` = Fully charged or Pending charge | `battery-plugged` (alias) | `battery-charging-2` |
| `State` = Unknown and percentage ≤ 0 | `battery-exclamation` | `battery-exclamation` |
| ≥ 85 | `battery-4` | `battery-4` |
| ≥ 55 | `battery-3` | `battery-3` |
| ≥ 30 | `battery-2` | `battery-2` |
| ≥ 10 | `battery-1` | `battery-1` |
| below 10 | `battery-0` (alias) | `battery` |

The reference's graphic mode (dropped) uses `bolt-filled` and `plug-filled`; their outline replacements would be `bolt` and `plug`.

### Low and critical thresholds (`BAT-04`)

| Threshold | Reference use | Source | Shelly |
|---|---|---|---|
| **10 %** (`warning_threshold`) | Glyph and label take the warning colour (`error`) when the **rounded** percentage is ≤ 10 and the state is not Charging, Fully charged or Pending charge. Unknown, Discharging, Empty and Pending discharge all count as "not plugged". 0 disables. | `battery_widget.cpp:376-379`, `:454`; `upower_service.cpp:51-65` | Kept, constant |
| 10 %, **5 %**, **2 %** | Escalating notifications for the system battery: "Battery low" (normal urgency) at 10, critical at 5, persistent "will shut down soon" at 2. Re-armed when plugged or recharged above a level. Peripherals warn only at an explicit per-device threshold. | `battery_warning_monitor.cpp:96-157`, `:159-214` | Not in the requirements; owner to decide (point 4) |
| **20 %** | The panel's level bar turns `error` when Discharging and percentage ≤ 20 | `power_tab.cpp:657-658` | Kept for the popup's progress bar |

### Percentage

- Horizontal bar: the rounded percentage. The reference writes `42%` (`battery_widget.cpp:114`); Shelly writes `42 %`, as in `DESIGN.md` and the `SYS` tooltips.
- Vertical bar: the number alone, `42` (reference, `:87-90`).
- In the warning colour under the low threshold, like the glyph.
- No battery: not shown (`BAT-05`).
- `DS-04`: tabular figures. The width of `100 %` was reserved until D252; now nothing is, as in the reference.

### Tooltip

The reference shows a table, one block per battery-capable device: "Battery" (or "Battery 1", "Battery 2" with two system packs) and its percentage, "Status", "Time Left" or "Time to Full", "Rate" (`12.3 W`), "Health"; then a row per peripheral (model name, percentage). It refreshes at least every 59 s for the time (`battery_widget.cpp:34`, `:528-580`).

**Shelly** (`BAT-05`, `WGT-04`, `DS-41` single line): "Battery 87 % · 3 h 10 min remaining", using the state text below; without a battery, "Mains power". Rate, health and peripherals are left out. It is rewritten whenever UPower reports a change; there is no timer (`NFR-02`).

### Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | Battery: control center, Power tab. Brightness widget: control center, Monitor tab. Power-profile widget: next profile. (`widget_gesture_defaults.cpp:31`, `:35-39`, `:63-68`) | Toggle the popup near the widget (`BAT-03`, `DS-44`) |
| Right click | Power-profile widget: previous profile | — |
| Middle click | Open the widget's settings | — (`DS-44`) |
| Scroll | Battery: none. Brightness widget: up = brighter, down = darker, **5 %** per step (`brightness_service.cpp:52`, `:2168-2198`), on **the widget's own output** | Brightness up/down on this bar's output, one step per notch with Shelly's pacing (D73, D113). Does nothing when that output has no brightness control. |

### Widget visibility (`WGT-03`, `BAT-05`)

Per bar, because rows 2 and 4 depend on the output: the widget is hidden only when there is no battery **and** none of Brightness, Power profile, Refresh rate would show on this bar's popup. Re-evaluated on UPower changes, backlight changes, power-profiles-daemon appearing or leaving, and output mode changes.

### Popup

Near the widget on this bar's output (`MON-03`, `DS-42`). Rows in this order (`BAT-03`), in three Cards from `ui/components` (`DS-20`, D307): row 1; rows 2 to 4; row 5, a Row.

| Row | Content | Hidden when |
|---|---|---|
| 1 Battery | Glyph (as the widget), percentage, Progress bar (`primary`; `error` when Discharging and ≤ 20 %), state text | No battery (`BAT-05`) |
| 2 Brightness | Slider with value label, range minimum brightness to 100 %, step 1 % | This output has no controllable backlight |
| 3 Power profile | Segmented control: Power Saver (`leaf`), Balanced (`scale`), Performance (`gauge`), in that order, only those the daemon lists | power-profiles-daemon is off the bus, or lists none of the three |
| 4 Refresh rate | Segmented control of distinct rates at the current resolution, current one selected | Fewer than two rates, or the backend lacks `output_modes` |
| 5 Battery health | Percentage; secondary text "52.3 Wh of 57.0 Wh design" when both energies are known | No system battery, or no capacity figure (point 6) |

What the reference's Power tab had and Shelly leaves out: the rate line (`bolt` glyph, "12.3 W"), the "Performance unavailable" caption (`alert-triangle`) under the profiles, the health progress bar and its colours (≥ 80 `primary`, ≥ 50 `tertiary`, else `error`), the Charging (charge limits) card, the Connected Devices card (`power_tab.cpp:24-32`, `:153-174`, `:242-256`, `:310-325`, `:377-396`).

Row 1 in the reference: glyph, percentage in bold title size, state label beside it ("Discharging"), level bar, then a separate line with a `clock` glyph and "{time} remaining" or "{time} until full" (`power_tab.cpp:176-259`, `:633-683`). Shelly joins the state and time into one text, as `BAT-03` writes it.

Row 3: the reference's segmented control shows the canonical order power-saver, balanced, performance and **leaves out any other profile name** (`power_tab.cpp:266-275`). Choosing one sets it at once; the selection is shown before the daemon confirms and corrected by the next read (`power_profiles_service.cpp:224-259`). Glyphs: `profileGlyphName()` (`:131-139`); an unknown name gets Balanced's.

Popup title: the design sketch titles it "Battery". On a machine without a battery that heads a popup with no battery in it; proposal "Power" there (point 13).

### State and time text

`BAT-03` gives the wording; the reference's differs (point 7). Shelly:

| UPower `State` | Text |
|---|---|
| Charging, `TimeToFull` > 0 | "Charging, {t} until full" |
| Charging, time unknown | "Charging" |
| Discharging, `TimeToEmpty` > 0 | "{t} remaining" |
| Discharging, time unknown | "Discharging" |
| Fully charged | "Fully charged" (reference: "Plugged in") |
| Pending charge | "Plugged in" (reference) |
| Pending discharge | "Pending discharge" (reference) |
| Empty | "Empty" (reference) |
| Unknown | No text (reference: "Battery") |

`{t}`: "{h} h {m} min", "{h} h" when minutes are 0, "{m} min" under an hour, "<1 min" under a minute; no days. The reference's `formatDuration` gives "3 hours 10 minutes", "1 day 1 hour 1 minute", "<1m" (`time_format.cpp:559-592`; `tests/time_format_test.cpp:57-60`).

Missing times are estimated as the reference does (`upower_service.cpp:536-544`): Discharging with `TimeToEmpty` ≤ 0 and `EnergyRate` > 0 and `Energy` > 0 → `Energy / EnergyRate × 3600`; Charging with `TimeToFull` ≤ 0 and `EnergyRate` > 0 and `EnergyFull` > `Energy` → `(EnergyFull − Energy) / EnergyRate × 3600`.

## Implementation notes for the port

### UPower (`ARCH-10`: the battery service, not the widget, talks to it)

| | |
|---|---|
| Bus, name | System bus, `org.freedesktop.UPower` (D-Bus activatable) |
| Manager | Object `/org/freedesktop/UPower`, interface `org.freedesktop.UPower` |
| Methods used | `EnumerateDevices() → ao`, `GetDisplayDevice() → o` (usually `/org/freedesktop/UPower/devices/DisplayDevice`) |
| Manager property | `OnBattery` (b): the power source for `PWR-13`. The reference uses it as the "on battery" flag of the default state. |
| Signals | `DeviceAdded(o)`, `DeviceRemoved(o)` on `org.freedesktop.UPower` → rescan; `org.freedesktop.DBus.Properties.PropertiesChanged` on the manager, on the display device and on each device → re-read (`upower_service.cpp:318-336`, `:435-445`, `:763-772`) |
| Device interface | `org.freedesktop.UPower.Device` |
| Device properties read | `Type` u, `PowerSupply` b, `IsPresent` b, `Percentage` d (0 to 100), `State` u, `TimeToEmpty` x (s, 0 = unknown), `TimeToFull` x (s), `Energy` d (Wh), `EnergyFull` d, `EnergyFullDesign` d, `EnergyRate` d (W), `NativePath`, `Vendor`, `Model`, `Serial` s (`:523-563`) |
| Not read by the reference | `Capacity` d, which `BAT-03` names (point 6) |
| Charge-limit properties | `ChargeThresholdSupported`, `ChargeThresholdEnabled`, `ChargeThresholdSettingsSupported`, `ChargeStartThreshold`, `ChargeEndThreshold`, method `EnableChargeThreshold(b)` and sysfs `charge_control_*` reads: **dropped** with the Charging card |

`State`: 0 Unknown, 1 Charging, 2 Discharging, 3 Empty, 4 Fully charged, 5 Pending charge, 6 Pending discharge; any other value is Unknown (`:245-250`).

`Type`: 0 Unknown, 1 Line power, 2 Battery, 3 UPS, 4 Monitor, 5 Mouse, 6 Keyboard, 7 PDA, 8 Phone, 9 Media player, 10 Tablet, 11 Computer, 12 Gaming input, 13 Pen, 14 Touchpad, 15 Modem, 16 Network, 17 Headset, 18 Speakers, 19 Headphones, 20 Video, 21 Other audio, 22 Remote control, 23 Printer, 24 Scanner, 25 Camera, 26 Wearable, 27 Toy, 28 Bluetooth generic (`upower_service.h:17-48`). "Battery-capable" = anything but 0 and 1.

Health in the reference: `EnergyFull / EnergyFullDesign × 100`, clamped to 0..100 (a re-learned `EnergyFull` can exceed design), empty when either is ≤ 0 (`:276-281`).

**Shelly:** one `GDBusProxy` per object, created asynchronously; its property cache is filled once and kept current by `PropertiesChanged`, so no read is a round trip. Follow the name with `g_bus_watch_name` (`ARCH-13`). The reference's `NOCTALIA_DUMMY_BATTERY` (a fake 67 % battery, `:254-272`) is not ported; see Testing.

### power-profiles-daemon

| | |
|---|---|
| Bus, name | System bus, `org.freedesktop.UPower.PowerProfiles`, object `/org/freedesktop/UPower/PowerProfiles`, interface `org.freedesktop.UPower.PowerProfiles` (`power_profiles_service.cpp:35-38`) |
| Legacy name | `net.hadess.PowerProfiles` (`/net/hadess/PowerProfiles`): **not used** by the reference. Power-profiles-daemon has offered both names since 0.20, and tuned-ppd offers the new one [UPSTREAM, not verified here]. Proposal: new name only (point 12). |
| Read | `Properties.GetAll` asynchronously; at most one in flight, one more queued; a timeout before the first answer queues a retry (`:181-222`) |
| Properties used | `ActiveProfile` (s, read-write), `Profiles` (aa{sv}; only each entry's `Profile` string; de-duplicated and sorted by name), `PerformanceInhibited` (s, for the dropped caption) (`:41-92`) |
| Re-read when | `PropertiesChanged` names or invalidates `ActiveProfile`, `Profiles` or `PerformanceInhibited` (`:146-175`) |
| Set | `Properties.Set("org.freedesktop.UPower.PowerProfiles", "ActiveProfile", <s>)`, asynchronously; the new profile is shown at once, then a `GetAll` reconciles; a failure is only logged (`:224-259`). Polkit-gated by the daemon (allowed for active sessions by default) [UPSTREAM]. |
| Available | Active profile non-empty, or profile list non-empty (`power_profile_widget.cpp:55`). A later read with an empty list keeps the previous list (`:292-294`). |
| OSD origin | The profile OSD is shown only for changes **not** made by the shell itself (`application_events.cpp:191-212`). For `OSD-02`. |

**Shelly:** create the proxy with `G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START`, so "hidden when the daemon is not running" holds; the reference's call would start an installed but stopped daemon.

### Brightness (`BAT-02`, `BAT-03` row 2, `BAT-04`)

**Discovery** (`brightness_service.cpp:981-1116`), redone on every output change (`:925-941`):

1. Each entry of `/sys/class/backlight/`; skip those whose `max_brightness` ≤ 0.
2. Find its connector: `canonical(<dev>/device)` against `canonical(/sys/class/drm/<cardN-CONNECTOR>)` for each DRM entry whose connector is a current output; "exact" when equal or underneath. Otherwise the first output whose name starts with `eDP` ("fallback"). No output: skipped (`:281-340`).
3. Several devices for one connector: prefer exact over fallback; then `type` `raw` < `platform` < `firmware` < other; then a name penalty (`nvidia*` 2, `acpi_video*` 1, else 0); then the larger `max_brightness`; then name order (`:342-393`). Note: `raw` first is the opposite of systemd-backlight's order; the reference wins (`REF-03`).
4. Value = `brightness` / `max_brightness`, clamped to 0..1. The reference reads `brightness` (the requested value, a cached kernel field), not `actual_brightness` (a driver call) (`:166-185`).
5. An output without a backlight is listed as not controllable (`:1230-1251`). The bar finds its device by connector name (`:1949-1977`); Shelly takes the connector from `gdk_monitor_get_connector()`.

**Write** (`:1280-1311`, `:1484-1524`):

| Step | Reference |
|---|---|
| Clamp | `value` to `[minimum_brightness, 1.0]` (minimum 0.0) |
| Raw | `round(value × max_brightness)` |
| Route 1 | logind `org.freedesktop.login1.Session.SetBrightness(s "backlight", s <sysfs device name>, u raw)` on the session object |
| Route 2 | Only if route 1 fails: write `raw` to `<dev>/brightness` (needs write permission, usually a udev rule or the `video` group) |
| After | The shown value becomes `raw / max` at once, without reading back; listeners are told (OSD, bar) |
| Session object | `XDG_SESSION_ID` → `Manager.GetSession(s)`; else `Manager.GetSessionByPID(u getpid())`; else `/org/freedesktop/login1/session/auto`. Re-resolved on every rebuild (`:395-422`, `:943-951`). |

**Scroll step:** 5 %, added to the current value (`:52`, `:2194-2196`). On coarse backlights this can stall: simulated with the reference's float arithmetic, a backlight with `max_brightness` 10 never moves **down** (each −5 % rounds back to the same raw value) and one with 7 does not move at all; 15 and above are fine (point 11).

**Slider** (control center, `monitor_tab.cpp`): range `[minimum_brightness, 1]`, step 0.01; a write at most every **16 ms** with the last value always sent; while dragging, a reported value more than 2 % away from the last sent one is ignored for **180 ms**; the slider follows outside changes only when they differ by ≥ 0.005 and it is not being dragged (`:21-23`, `:241-268`, `:436-466`).

**External changes:** `inotify` `IN_MODIFY` on `<dev>/brightness`; on an event the value is re-read and listeners are told when it moved by more than 0.001 (`:1101-1109`, `:1921-1947`). No udev, no polling. This sees writes by any program (brightnessctl, logind), not changes the firmware makes itself (hotkeys handled by ACPI), which the kernel announces with a uevent instead (point 10).

**Brightness OSD** (`brightness_osd.cpp:65-104`): compares each controllable display's rounded percentage with a snapshot; a change shows the OSD with `brightness-down` (below 40 %) or `brightness-up` (aliases `brightness-low`/`brightness-high` → `-filled` → outline names). Scheduled changes show none. For `OSD-02`, M5.

**DDC/CI** (dropped, point 2): `ddcutil --noconfig detect`, then `getvcp 10` and `setvcp 10 <raw> --noverify` per I2C bus, on a worker thread with 15 s, 10 s and 8 s timeouts, retries after 1, 2 and 4 s, and a 30 s cool-down after three failures (`:56-60`, `:529-676`, `:1584-1682`).

### Refresh rate (`BAT-03` row 4, `ARCH-11`)

**NOT FOUND in the reference.** Its `wlr-output-management` client keeps only make, model, serial, scale and transform, and ignores modes, `refresh` and `current_mode` (`output_management_globals.cpp:17-43`); `wl_output.mode`'s refresh is discarded (`wayland_connection.cpp:86-97`). Everything below is new code.

| Backend | List modes | Set a rate | Temporary? | Status |
|---|---|---|---|---|
| Generic | `wlr-output-management` v3+: per head `name`, `mode` objects with `size` and `refresh` (mHz, only for fixed-rate modes), `current_mode`, `enabled`; `done(serial)` closes a batch | `create_configuration(serial)`; `enable_head` for every enabled head and `disable_head` for every disabled one (omitting a head is a protocol error); `set_mode(<mode object>)` on the target head; `apply`; then `succeeded`, `failed` or `cancelled` (stale serial: retry with the newer one) | Yes: the protocol never touches the compositor's config file | Steps from the XML (`compositor-generic.md` §7, point 13). Whether an enabled head with nothing set keeps its other properties: verify on a real compositor. |
| Hyprland | `wlr-output-management`: version 4 on Hyprland 0.57.2, where a rate was switched and switched back through it on 2026-11-29. It answers `apply` with a `done` before the change, and reports the new `current_mode` about 1.2 s later without a `done` after it, so the list is also published without one (D275); or `j/monitors` fields `availableModes`, `refreshRate` [UPSTREAM, not verified] | Same protocol; or `keyword monitor <name>,<W>x<H>@<Hz>,<pos>,<scale>` with a classic config (a Lua config has no known equivalent) | `keyword` changes are lost on config reload [UPSTREAM] | `compositor-hyprland.md` §7.7 |
| niri | `wlr-output-management` [UPSTREAM, not verified]; or IPC `"Outputs"` (`modes`, `current_mode`, `refresh_rate` in mHz) | Same protocol; or `{"Output":{"output":"<name>","action":{"Mode":{"mode":{"Specific":{"width":…,"height":…,"refresh":…}}}}}}` (unit of `refresh` to confirm) | niri documents `niri msg output` changes as temporary [UPSTREAM, not verified] | `compositor-niri.md` §10 |
| Mango | No IPC route | `wlr-output-management`, if Mango offers it: not checked | — | `compositor-mango.md` §13 |

**Proposal** (point 9): one `wlr-output-management` implementation in `compositor/`, shared by all four backends, on GDK's `wl_display` (`ARCH-21`). `Capabilities::output_modes` (already declared in `backend.hpp`) is true when the global is bound at version ≥ 3. niri's IPC is the fallback only if niri turns out not to offer the protocol. Interface additions to `Backend`: an output list (connector name, enabled, modes with width, height, refresh in mHz and a preferred flag, index of the current mode), a request to switch an output to one of its modes with an asynchronous result, and a "outputs changed" signal.

**Distinct rates** (proposal): the modes of the popup's output whose size equals the current mode's; leave out modes without a refresh value; de-duplicate equal mHz; sort ascending; label `round(mHz / 1000)` + " Hz", or two decimals when two labels would be equal ("59.94 Hz", "60.00 Hz"); select the current mode. Choosing sends that mode object (never a custom mode); the selection then follows the compositor's next `current_mode`. On `failed` or `cancelled` twice, show the real rate again and log once (`NFR-07`).

### Blocking calls in the reference (`NFR-01`)

| Where | What blocks the reference's main loop | Shelly |
|---|---|---|
| UPower | Every property is a synchronous `Get`: about 15 round trips per device on every `PropertiesChanged`, plus `EnumerateDevices`, `GetDisplayDevice` and `Introspect` (`upower_service.cpp:116-153`, `:406-489`) | Proxies with cached properties, created asynchronously |
| logind | `GetSession` / `GetSessionByPID` on every rebuild; `SetBrightness` on every change, i.e. each scroll notch and each 16 ms slider write (`brightness_service.cpp:395-422`, `:1489-1491`) | Asynchronous calls; per device at most one `SetBrightness` in flight, the newest value queued behind it |
| sysfs | Directory scans, `canonical()`, reads; the fallback write runs the driver's update | Discovery and the fallback write in a `GTask`; reading `brightness` is a cached kernel value |
| ddcutil | On a worker thread (does not block) | Dropped |
| power-profiles-daemon | Asynchronous already | Same |
| Output modes | — | Wayland events and requests on the main loop; no roundtrip |

### Recovery (`ARCH-13`, `NFR-04`)

The reference watches no name owner for UPower or power-profiles-daemon; after a restart its state refreshes only when a signal next arrives. Shelly watches `org.freedesktop.UPower`, `org.freedesktop.UPower.PowerProfiles` and `org.freedesktop.login1`: on vanish, the dependent rows hide (UPower: point 8); on appear, proxies are re-created and everything re-read. Backlight devices are re-discovered on output hot-plug (as the reference) and, proposed, on udev `backlight` add and remove (point 10; libudev is already in §8).

### Testing (`TEST-01` spirit)

No battery, backlight, power-profiles-daemon or real compositor runs on the development machine (`docs/TESTING.md`). Proposal: a pure model in `core/` or `services/` (selection of the default battery, glyph, warning, state text, time format, health, the distinct-rate list, raw rounding and the minimum step) unit-tested in Catch2 from property values; backlight discovery tested against a fake sysfs tree under a configurable root. python-dbusmock has `upower` and `power_profiles_daemon` templates [UPSTREAM] for manual runs on a private bus; it would be a test-only dependency (record it in `DECISIONS.md` if used).

## Dropped, and why

| Reference feature | Why |
|---|---|
| Brightness and power-profile bar widgets, and their settings | `WGT-01`: a fixed list of widgets; their function is in the Battery widget and popup |
| `display_mode`, `label_content`, `glyph_position`, `peek`, `peek_delay_ms`, `hide_when_plugged`, `hide_when_full`, `device`, `warning_color` | Not in `BAT-01`; Battery's settings are fixed by the requirements (§0, Appendix A) |
| Graphic battery mode (drawn body, animated fill, `bolt`/`plug` state glyphs) | Goes with `display_mode` |
| Peripheral fallback on desktops | `BAT-05` asks for a mains plug |
| Several battery widgets (`type = "battery"`) | `WGT-01` |
| Power tab as the click target | The control center is a non-goal; replaced by the popup (`BAT-03`) |
| Power-profile cycling by click and scroll | `DS-44` |
| Middle click to the widget's settings | `DS-44` |
| Charging card and `EnableChargeThreshold` | Not a `BAT-03` row |
| Connected Devices card | Not a `BAT-03` row; device batteries belong to the Bluetooth panel |
| Rate line, rate and health in the tooltip, per-battery tooltip rows | Not in `BAT-03` or the tooltip spec |
| "Performance unavailable" caption | Not in `BAT-03`; it reads `PerformanceInhibited`, which power-profiles-daemon has deprecated in favour of `PerformanceDegraded` [UPSTREAM, not verified] |
| Health progress bar and its colours | `BAT-03` row 5 is a percentage and secondary text |
| `[battery]` per-device thresholds | Serve peripherals and notifications |
| DDC/CI (`enable_ddcutil`, `ignore_mmids`, `ddc_bus`, worker) | Point 2; ddcutil is not in §8 |
| `sync_all_monitors`, `backend`, `backlight_device` | Not in Appendix A; automatic choice only |
| Scheduled brightness | `NL-13` |
| IPC `brightness-set`, `brightness-up`, `brightness-down`, `brightness-osd`, `brightness-list-backlight-devices`, `power-set`, `power-cycle` | `IPC-01` is complete |
| Hooks on battery state, threshold and profile changes | Non-goal (§1.3) |
| Plug and unplug sounds (`application_events.cpp:133-141`) | Not in the requirements |
| `NOCTALIA_DUMMY_BATTERY` | A development aid; Shelly tests the model and a fake UPower instead |
| Keyboard backlight | `OSD-03` |
| Translations | Non-goal |

## Edge cases to test

- Laptop discharging, charging, full on AC; a battery that flips between Fully charged and Discharging while on AC (the reference's comment, `upower_service.h:165-167`).
- `TimeToEmpty` and `TimeToFull` 0: estimated from energy and rate; still unknown: "Discharging" or "Charging" alone.
- Percentage 9.6 (glyph `battery`, rounded 10 → warning colour), 10.4, 84.9, 85.0; 100 % at the reserved width.
- Charge limit stops at 80 %: Pending charge → `battery-charging-2`, "Plugged in", no warning colour.
- Two laptop batteries: DisplayDevice percentage, health from the first by object path.
- Battery removed and re-inserted while running; UPower restarted; UPower absent at start.
- Desktop: plug glyph, "Mains power", popup without rows 1 and 5; with a wireless mouse that reports a battery (must not show it); with a UPS (DisplayDevice may report it: decide).
- Desktop with no backlight, no power-profiles-daemon and a 60 Hz-only monitor: widget hidden (`WGT-03`). Two monitors where only one has two rates: widget on one bar only.
- power-profiles-daemon installed but stopped: row hidden, daemon not started. Daemon started while the popup is open: row appears. A daemon listing only balanced and power-saver: two segments. A profile change from another program: segmented control follows.
- Backlight with `max_brightness` 10, 15, 255, 96000; scrolling down to the minimum and up to 100 %.
- Brightness changed by `brightnessctl` while the popup is open: slider follows; while dragging: no jump.
- `SetBrightness` refused (session not active): sysfs fallback, or nothing, logged once.
- Laptop with an external monitor: the external bar's popup has no Brightness row and its scroll does nothing (point 3).
- Refresh rates: 60 and 144 Hz; 59.94 and 60.00 Hz; a TV with eight rates; a custom mode that is not in the list; a mode change that fails; output unplugged while the popup is open; the popup surface during the mode switch.
- Vertical bar: percentage without `%`.

## Points to decide

Where the reference and the requirements pull apart or leave a gap. Each has a proposal (`SCOPE-03`); **Owner** marks those that need the owner's answer.

| # | Topic | Reference | Proposal | Owner |
|---|---|---|---|---|
| 1 | `BAT-04`: thresholds and minimum brightness "come from the reference"; Appendix A has no `[battery]` or `[brightness]` table | `warning_threshold = 10`, `minimum_brightness = 0.0` (no floor), both user settings | Constants with the reference values, no keys. Note that 0.0 lets the slider and scroll turn many panels' backlight fully off. Alternative: keep `brightness.minimum_brightness` as a key on the Battery sub-page. | **Owner** |
| 2 | External-monitor brightness | DDC/CI through `ddcutil`, **off by default** | Drop it: ddcutil is not in §8, and with the reference's default nobody has it anyway. External monitors get no Brightness row. Desktops with D42 then rely on power profile and refresh rate. | **Owner** |
| 3 | Which display brightness acts on | The widget's own output | Same: the popup's and the scroll's output. On a laptop with an external monitor, the external bar's popup has no Brightness row. Alternative: fall back to the internal panel. | **Owner** |
| 4 | Low-battery notifications | 10 % "Battery low", 5 % critical, 2 % persistent "will shut down soon" | None: no requirement asks for them. If wanted, they come with notifications in M5, at the reference's levels. | **Owner** |
| 5 | Desktop with peripheral batteries | Widget shows the lowest peripheral | `BAT-05` wins: mains plug; peripherals only in the Bluetooth panel | Decided by `BAT-05` |
| 6 | Health source | `EnergyFull / EnergyFullDesign`, clamped 0..100, first system battery; `Capacity` never read | `BAT-03` names `Capacity`: read it from the first system battery; when it is 0, use the reference's ratio; hide when neither exists | No |
| 7 | Wording | "Plugged in" for full; "3 hours 10 minutes"; "<1m"; "Battery" for Unknown | `BAT-03`'s "Fully charged", "3 h 10 min remaining", "Charging, 42 min until full"; table above | No |
| 8 | UPower off the bus | Widget hides (or, with no service object, keeps a stale `battery-4`) | Treat as "no battery" for the rows, but glyph `battery-exclamation` and tooltip "Battery status unavailable: UPower is not running" instead of "Mains power" | Light; owner may prefer the plug |
| 9 | Refresh rate (`BAT-03` row 4) | Nothing to port | One shared `wlr-output-management` implementation for all backends; niri IPC only as a fallback; distinct-rate rules above. Verify on Hyprland, niri and Mango that the protocol is offered and the change is temporary (with V1). | No; verification |
| 10 | Noticing brightness changes | inotify on `brightness`; misses firmware-handled hotkeys and devices that appear late | A udev monitor on subsystem `backlight` (add, remove, change) instead; covers program writes, firmware changes (`OSD-04`) and late devices. libudev is in §8. | No |
| 11 | Scroll step on coarse backlights | 5 %, can stall (max 10: never down; max 7: never) | 5 %, but always at least one raw step in the scroll direction | No |
| 12 | power-profiles-daemon name | `org.freedesktop.UPower.PowerProfiles` only | Same, no `net.hadess` fallback; do not auto-start the daemon | No |
| 13 | Popup title without a battery | — | "Battery" with a battery, "Power" without | No |
| 14 | Many refresh rates | — | `BAT-03` says segmented control; the popup is 320 to 360 px wide (`DESIGN.md`). Up to five rates as segments; more as a Dropdown. | **Owner** |
| 15 | Brightness OSD before M5 | — | `BAT-02` asks for the OSD on scroll; the OSD arrives in M5. Scroll works from M3, the OSD from M5 (as D54 did for Wi-Fi failures). | No |
| 16 | No revert for a bad mode | — | None: the list holds only modes the compositor reports for the current size; a "keep this setting?" countdown is not in the requirements (`SCOPE-01`) | No |
