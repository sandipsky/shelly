# Parity: night light

Parity record for §6.10 Night Light (`NL-01` to `NL-13`, `REF-10`), the night-light kind of the OSD (`OSD-02`) and the schedule keys of `[location]`. Reference version: Noctalia **5.5.0** (D31). The place itself (`location.name`, `latitude`, `longitude`) is the weather's and is recorded in `weather.md`.

## Files read

Read from `../noctalia-main` on 2026-11-19.

| Short name | File | Lines |
|---|---|---|
| `gamma.cpp`, `gamma.h` | `src/system/gamma_service.cpp`, `.h` | in full |
| `dns.cpp` | `src/system/day_night_schedule.cpp`, `.h` | in full |
| `schema` | `src/config/schema/config_schema_system.cpp` | 98 to 139 |
| `types` | `src/config/config_types.h` | 1653 to 1677 |
| `validate` | `src/config/config_validate.cpp` | 86 to 112 |
| `reg.cpp` | `src/shell/settings/settings_registry_location.cpp` | 19 to 245 |
| `osd` | `src/app/application_internal.h` 83 to 107; `src/app/application_services.cpp` 1020 to 1066 | |
| `nl.mdx` | `docs/user/services/night-light.mdx` | in full |
| `xml` | `protocols/wlr-gamma-control-unstable-v1.xml` | copied unchanged |

## Settings

### `[nightlight]`

| Key | Type | Default | Range | Effect | Shelly |
|---|---|---|---|---|---|
| `enabled` | bool | `false` | | Applies the schedule; off releases gamma control | Kept (`NL-01`) |
| `force` | bool | `false` | | Holds the night temperature, ignoring the schedule (only while enabled) | Kept (`NL-02`) |
| `temperature_day` | int, K | `6500` | schema 1000 to 25000; used clamped to 1000 to 10000; Settings slider 1000 to 10000, step 100 | Day colour temperature | Kept (`NL-03`), **range 1000 to 10000** (point 1) |
| `temperature_night` | int, K | `4000` | as day | Night colour temperature; must be at least 100 K below day | Kept (`NL-04`), same range |

Day and night (`schema:106-124`): when day − night < 100, night becomes day − 100; if that is below 1000, night is 1000 and day 1100; a warning names both values. Settings keeps the gap as you drag (`reg.cpp:170-240`): moving one slider past the other pushes the other along.

### `[location]` schedule keys

| Key | Type | Default | Shelly |
|---|---|---|---|
| `custom_schedule` | bool | `false` | Kept (`NL-05`): "Sunrise and sunset" or "Custom times" |
| `sunset` | `HH:MM` | `""` | Kept (`NL-06`), default `"20:30"` (Appendix A): night starts |
| `sunrise` | `HH:MM` | `""` | Kept (`NL-06`), default `"07:30"`: day starts |
| `auto_locate`, `address` | | | Dropped: IP location (`NL-13`, `REF-20`); the place is chosen by the weather's search (`WX-01`, `NL-11`) |

With `custom_schedule` on, an empty or malformed time is a config error in the reference (`validate`); Shelly's `Time` type rejects such a value and keeps the default, so the custom schedule always has two times.

## Behaviour (`gamma.cpp`, `dns.cpp`)

1. **Gamma control** per output through `zwlr_gamma_control_manager_v1.get_gamma_control(output)`; `gamma_size` gives the ramp length; the ramp (red, green, blue, each `size` × u16) goes in a memfd passed to `set_gamma`. `failed` (another client holds gamma, or the output went) destroys that output's control. Disabling destroys every control, which restores the compositor's own gamma at once.
2. **Colour of a temperature** (`gamma.cpp:226-255`): Tanner Helland's approximation, Kelvin clamped to 1000 to 10000; each channel's ramp is linear, scaled by its multiplier.
3. **Target** (`gamma.cpp:473-540`): force → night temperature. Otherwise the schedule's phase; a **one-hour fade centred on each boundary**, anchored to the wall clock: in the half hour after a boundary the temperature goes from 50 % to 100 % of the way into the current phase, in the half hour before the next one from 0 % to 50 % of the way out. Day ≤ night means no target (nothing applied).
4. **Schedule** (`dns.cpp`): custom times, or sunrise and sunset computed from the coordinates (NOAA's approximation with the zenith 90.833°, the system's local time for the day of the year and the UTC offset). Polar night: always night; polar day: always day. Without coordinates and without custom times: no schedule, gamma released, a warning.
5. **Timers** (`gamma.cpp:188-218`, `428-465`): the schedule is checked again at the next boundary or in one minute, whichever is sooner; inside a fade the temperature is uploaded only when its rounded value changes, on a timer spaced so each step is about 50 K (at least 2 s, at most a quarter of the hour).
6. **Instant changes**: start-up, enabling, disabling and force apply the target in one upload (`nl.mdx`).
7. **Outputs**: a new output gets its control and the current temperature; a vanished one loses it.
8. **OSD** (`osd`): shown on the explicit toggles of enabled and force (IPC, the control centre), never on schedule transitions. Glyph `moon-stars` and "Always On" when forced, `moon-off` and "Night Light Off" when off (dimmed), `moon` and "Running" in the night phase or "Scheduled" in the day phase.
9. **Settings** (`reg.cpp`): one group, "Night light", in the Location section: the switch (disabled with "Compositor does not support gamma control" when the protocol is missing), then force and the two temperature sliders, shown only while enabled; the schedule keys are in the "Location" group with the coordinates.

## Points to decide

| # | Point | Reference | Proposal |
|---|---|---|---|
| 1 | Temperature range | Parsed 1000 to 25000, used as 1000 to 10000 | **1000 to 10000**, step 100 in Settings: one range for the file and the slider, and a value above 10000 is reported instead of silently meaning 10000. The day-and-night rule is the reference's, applied when the service reads them (so a hand edit works as in the reference), and Settings pushes the other slider along. |
| 2 | Page layout (`REF-12`) | Its Location section | Night Light page, two groups: **Night light** (enabled, force, day, night) and **Schedule** (Sunrise and sunset or Custom times, Night starts, Day starts). The rows under the switch are disabled while night light is off, as on Shelly's other pages (D178, D216), instead of hidden. |
| 3 | No location (`NL-11`) | A warning in the log | The Schedule group starts with a line that says what the schedule follows: "Following sunrise (07:12) and sunset (16:45) at Berlin." for today, or, with no place and no custom times, "No location is set, so there is no sunrise or sunset to follow." with a button to Bar › Widgets › Weather, where the place is chosen. Force still works. |
| 4 | No gamma control (`NL-12`) | Switch disabled | Every row of the page disabled with "Not available: this compositor cannot change colour temperature (it lacks wlr-gamma-control)." |
| 5 | OSD trigger | Explicit toggles only | Shelly has no night-light IPC or widget (§11, row 21), so the toggles are the Settings switches: a change of `nightlight.enabled` or `nightlight.force` in the config shows the OSD (`OSD-04`, "whoever changed it"); schedule transitions do not. The text follows the effective state: off says "Night Light Off" even when force is on. |
| 6 | Clock jumps | One-minute recheck | The same, plus an immediate recheck after waking from sleep. |
| 7 | IP location, address geocoding, scheduled brightness, IPC, the bar widget, the control-centre toggle, the script API | Present | Dropped (`NL-13`, §11 row 21, `IPC-01`) |

## Dropped, and why

| Item | Why |
|---|---|
| `auto_locate`, `address`, IP geolocation | `NL-13`, `REF-20` |
| `[brightness] enable_scheduled_brightness` and its two levels | `NL-13`: a brightness feature |
| `msg nightlight-*` | Not in `IPC-01` |
| Night light bar widget, control-centre toggle, enable and force overrides | §11 row 21: controlled from Settings only |
| `NOCTALIA_GAMMA_PROFILE` | A diagnostics switch of the reference |

## Edge cases to test

- Enabling at night applies the night temperature at once; disabling restores the compositor's gamma at once; force at midday applies night at once.
- Starting at sunset + 10 min lands on 67 % of the way to night, not on day.
- Custom times across midnight (night 22:00, day 06:00) and inside one day (night 01:00, day 05:00).
- A place in the far north in winter (polar night) and summer (polar day).
- No place and Sunrise and sunset: nothing applied, the page says why; Force still applies.
- A day temperature at or below the night one in config.toml: night is pulled down as in the reference.
- An output plugged in while active gets the temperature; another gamma client (wlsunset) makes the control fail without a crash.
