# Parity: Weather widget, weather service and location

Parity record for `WX-01` to `WX-05` (`REF-10`): the bar's Weather widget, the weather service on Open-Meteo, and the shared `[location]` that the widget's location search writes (`WX-04`). Weather is `[REF]` logic with `[NEW]` settings (§6.3). Reference version: Noctalia **5.5.0**. The night-light schedule (`NL-05`, `NL-06`, `NL-11`) is M8 and gets its own parity file; this one only notes what it needs from `[location]`. What the bar does for every widget (hover, tooltip placement, fonts) is in `bar.md`.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `ws.cpp`, `ws.h` | `src/system/weather_service.cpp`, `.h` |
| `ls.cpp`, `ls.h` | `src/system/location_service.cpp`, `.h` |
| `ww.cpp`, `ww.h` | `src/shell/bar/widgets/weather_widget.cpp`, `.h` |
| `http.cpp`, `http.h` | `src/net/http_client.cpp`, `.h` |
| `app.cpp` | `src/app/application_services.cpp` |

| File | Read | What it holds |
|---|---|---|
| `src/system/weather_service.h`, `.cpp` | in full | Fetch, parse, refresh, retry, cache, unit conversion, code tables |
| `src/system/weather_poll_source.h` | in full | How the service is driven by the main loop |
| `src/system/location_service.h`, `.cpp` | in full | IP geolocation, address geocoding (both through `api.noctalia.dev`), manual coordinates, location cache |
| `src/system/day_night_schedule.h`, `.cpp` | in full | Only what `computeSolarTimes` needs is recorded here (M8) |
| `src/shell/bar/widgets/weather_widget.h`, `.cpp` | in full | Bar widget: states, text, glyph, tooltip |
| `src/shell/bar/widgets/weather_widget_definition.h`, `.cpp` | in full | The widget's six settings |
| `src/shell/bar/glyph_value_definition.h` | in part | `glyph_position`, `peek`, `peek_delay_ms` fields |
| `src/shell/bar/widget.cpp` | `layoutGlyphValue` (259 to 300) | Glyph and value layout |
| `src/shell/bar/widget_gesture_defaults.cpp` | 14 to 23, 97, 121 | Default actions |
| `src/config/config_types.h` | 30, 1409 to 1416, 1667 to 1681 | `WeatherConfig`, `LocationConfig`, `kBarRevealDelayMs` |
| `src/config/schema/config_schema_system.cpp` | 36 to 44, 129 to 140 | `[weather]` and `[location]` schema |
| `src/config/schema/ranges.h` | 15 | `kRefreshMinutesRange` |
| `src/config/config_validate.cpp` | 86 to 112 | `validateLocation` |
| `src/config/config_migrations.cpp` | 100 to 160 (skimmed) | `custom_schedule` migration (M8) |
| `src/shell/settings/settings_registry_location.cpp` | in full | The reference's Settings rows and groups for location and weather (`REF-12`) |
| `src/app/application_services.cpp` | 1262 to 1282, 1813 to 1815, 1867 to 1912 | Resume, start-up order, how the location reaches the weather service |
| `src/shell/control_center/tabs/weather_tab.cpp` | 793 to 1050; `weather_tab.h:55` | What the dropped Weather tab shows (for comparison only) |
| `src/shell/control_center/shortcut_registry.cpp` | 320 to 340 | The only use of `weather-cloud-off` |
| `src/time/time_format.cpp` | `formatIsoTime` (428 to 460) | Sunrise and sunset formatting |
| `src/net/http_client.h` | in full | HTTP client interface |
| `src/net/http_client.cpp` | 18, 117 to 129, 185 to 254, 623 to 670 | User-Agent, common options, `download`, completion |
| `lib/render/text/glyph_registry.cpp` | 22 to 30, 122 to 133, 228 to 262 | Weather glyph aliases and their resolution |
| `lib/ui/style.h` | 24, 34, 37, 38 | Sizes |
| `tests/location_service_test.cpp` | in full | The only reference test in this area; there is none for weather |
| `docs/user/bar/widgets/weather.mdx`, `docs/user/services/weather.mdx`, `docs/user/services/location.mdx` | in full | User documentation |
| `example.toml` | 16, 28, 313 to 320, 365 to 375 | `offline_mode`, `show_location`, `[weather]`, `[location]` |
| `assets/translations/en.json` | weather and location keys | UI strings |
| `src/shell/settings/widget_settings_registry.cpp` | 261 | Widget picker glyph: `weather-cloud` |

Also consulted, not part of the reference: Open-Meteo's geocoding documentation and licence page, and live responses of both Open-Meteo endpoints on 2026-11-17 (the samples below).

**Not read:** the rest of `weather_tab.cpp` (layout, weather effects), the lock screen's weather card (`src/shell/lockscreen/lock_surface.cpp` around 1979), the desktop weather widget, `gamma_service.cpp` (M8).

### Where the reference's own documents disagree with its source

The source wins (`REF-03`).

| Topic | Documents | Source |
|---|---|---|
| `[weather] enabled` default | `example.toml:316`: `false`; `weather.mdx`: `true` | `true` (`config_types.h:1410`) |
| `[weather] unit` values | `example.toml:318`: `"celsius"  # celsius, fahrenheit` | `metric` or `imperial` (`config_types.h:1413`; `ws.cpp:359`). Any other string, `"fahrenheit"` included, silently means metric: there is no validation (`config_schema_system.cpp:41`). |
| Forecast length | `weather.mdx` and §11 row 11: "6-day forecast" | 7 days and 168 hours are requested (`ws.cpp:25-26`); the tab has 7 rows (`weather_tab.h:55`) |
| `sunrise`, `sunset` | Settings description: "used when no location is set" (`en.json`) | Used only with `custom_schedule = true` (`day_night_schedule.cpp`; `location.mdx`) |

## Settings

### Reference: `[weather]`

`config_types.h:1409-1416`; `config_schema_system.cpp:36-44`.

| Key | Type | Default | Range | Meaning | Shelly |
|---|---|---|---|---|---|
| `enabled` | bool | `true` | — | Service on or off. Off: the widget shows "Weather off", the cache is cleared from memory. | **Dropped.** Shelly's widget has its eye (`widget.weather.visible`, default `false`, Appendix B) and needs a location (`WX-05`). §6.3 gives Weather `[NEW]` settings, and its table has no switch (`REF-11`: "when this document says so"; `SCOPE-01`). |
| `effects` | bool | `true` | — | Visual weather effects in the control center's Weather tab (`weather_tab.cpp:1061`) | **Dropped:** the control center is a non-goal (§1.3) |
| `refresh_minutes` | int | `30` | 5 to 240, step 5 (`ranges.h:15`); the service also floors at 5 (`ws.cpp:483`, `667`, `801`) | Time between successful fetches | **Dropped as a setting**, fixed at 30 minutes (`WX-03`) |
| `unit` | string | `"metric"` | `metric`, `imperial` (Settings offers these two; not validated) | `imperial`: °F and mph | **Kept** as `widget.weather.unit` (`WX-02`): `celsius` or `fahrenheit`, default `celsius`. Key, section and values differ (Appendix A). See point 3 for the wind. |

### Reference: elsewhere

| Key | Type | Default | Meaning | Shelly |
|---|---|---|---|---|
| `[shell] show_location` | bool | `true` | Show the place name in the Weather tab and the lock screen's weather card. The bar widget never shows it. (`example.toml:28`; `weather_tab.cpp:804`; `lock_surface.cpp:1988`) | **Dropped:** both surfaces are outside Shelly (§1.3; §6.6 has no weather). Shelly's tooltip always names the place (§6.3). |
| `[shell] offline_mode` | bool | `false` | Blocks every HTTP request (`example.toml:16`; `http.cpp:186-190`) | **Dropped:** not in the requirements (`SCOPE-01`). With no location set Shelly sends nothing (`NFR-05`). |

### Reference: `[location]`

`config_types.h:1667-1681`; `config_schema_system.cpp:129-140`; Settings rows in `settings_registry_location.cpp:19-95` (location) and `97-139` (weather).

| Key | Type | Default | Range | Meaning | Shelly |
|---|---|---|---|---|---|
| `auto_locate` | bool | `false` | — | Locate by IP through `https://api.noctalia.dev/geolocate` (`ls.cpp:186`) | **Dropped:** `REF-20`, `NL-13` |
| `address` | string | `""` | free text; Settings placeholder "City, Country" | Geocoded at run time through `https://api.noctalia.dev/geocode?city=` (first match only), again whenever it changes (`ls.cpp:195`) | **Replaced** by `location.name` and the location search (`WX-01`): Shelly geocodes once, in Settings, through Open-Meteo, and stores the result. Key differs (Appendix A). |
| `latitude` | float, optional | unset | −90 to 90 (Settings); finite and in range, else ignored (`ls.cpp:272-285`) | Manual coordinates, used only when `auto_locate` is off and `address` is empty. Only one of the pair set: both ignored (`location.mdx`). | **Kept** as `location.latitude` (`WX-04`), written by the search |
| `longitude` | float, optional | unset | −180 to 180 | As above | **Kept** as `location.longitude` (`WX-04`) |
| `custom_schedule` | bool | `false` | — | Night light follows `sunset` and `sunrise` instead of the sun | **Kept** (`NL-05`), Night Light page, M8 |
| `sunset` | string | `""` (placeholder `20:30`) | `HH:MM`, 00:00 to 23:59 (`normalizedClock`) | Night starts. With `custom_schedule` on, an invalid or empty value is a config error (`config_validate.cpp:86-112`). | **Kept** (`NL-06`), M8. Shelly's default is `"20:30"` (Appendix A), not empty. |
| `sunrise` | string | `""` (placeholder `07:30`) | as `sunset` | Day starts | **Kept** (`NL-06`), M8. Shelly's default `"07:30"`. |

### Reference: `[widget.weather]`

`ww.h:17-24`; `weather_widget_definition.cpp:20-35`; `weather.mdx`.

| Key | Type | Default | Range | Meaning | Shelly |
|---|---|---|---|---|---|
| `max_length` | int | `160` | 40 to 800, step 1 | Maximum width of the text in px, ellipsis beyond | **Dropped:** Shelly's text is a temperature only and has a reserved width (`DS-04`, point 15) |
| `show_condition` | bool | `true` | — | Condition text after the temperature ("5°C Overcast"), horizontal bars only | **Dropped; Shelly behaves as `false`.** §6.3: "Shows a condition glyph and the current temperature." The condition is in the tooltip. |
| `show_temperature` | bool | `true` | — | Temperature text | **Dropped; always on** (§6.3) |
| `glyph_position` | string | `"before"` | `before`, `after` | Glyph before or after the text | **Dropped:** not in §6.3; always before |
| `peek` | bool | `false` | — | Glyph only until hovered | **Dropped:** Shelly has no peek (`bar.md`) |
| `peek_delay_ms` | int | `100` | 0 to 2000, step 25 | | **Dropped** with `peek` |
| Keys every widget has (`type`, `enabled`, `scale`, `font_*`, `color`, `icon_color`, `custom_label`, `show_glyph`, `anchor`, `interactive`, `show_tooltip`, `scroll_repeat`, `capsule*`, `actions`) | | | | | **Dropped**, for the reasons listed in `clock.md` (Settings, "Keys every reference widget has"). The weather widget has no `font_weight` or Bold switch in §6.3. |

### Shelly's schema today

Already declared in `src/core/config/schema.cpp` (`add_widgets`, "Weather"; `add_location`). Nothing has to be added (`SCOPE-01`).

| Key | Type | Default | Range | ID | Control, place | Built from | Matches |
|---|---|---|---|---|---|---|---|
| `widget.weather.visible` | bool | `false` | — | `WGT-01` | Eye in the widget editor | M2 | Appendix A and B |
| `widget.weather.unit` | choice | `celsius` | `celsius`, `fahrenheit` | `WX-02` | Bar › Widgets › Weather, group "Weather" | M3 | `WX-02`, Appendix A. Reference key differs (above). |
| `location.name` | string | `""` | — | `WX-01` | Custom (the location search), same sub-page and group | M3 | Appendix A |
| `location.latitude` | float, optional | unset | −90 to 90 | `WX-04` | Custom, same sub-page and group | M3 | Reference range and type |
| `location.longitude` | float, optional | unset | −180 to 180 | `WX-04` | Custom, same sub-page and group | M3 | Reference range and type |
| `location.custom_schedule`, `location.sunset`, `location.sunrise` | | `false`, `"20:30"`, `"07:30"` | | `NL-05`, `NL-06` | Night Light page | M8 | Not this file |

Grouping (`REF-12`) differs slightly; see point 13.

## Behaviour

### What the widget shows

States in the order `ww.cpp:91-130` tests them.

| State | Reference, horizontal | Reference, vertical | Shelly |
|---|---|---|---|
| `[weather] enabled = false` | `cloud` + "Weather off" | `cloud` + "-" | Does not exist |
| No location | `cloud` + "No location" | `cloud` + "-" | **Nothing, no space** (`WGT-03`, `WX-05`). The widget editor's row shows a hint, e.g. "Needs a location". |
| Data | condition glyph + "5°C Overcast" (defaults) | condition glyph over "5°" | condition glyph + "5°C"; vertical: glyph over "5°" |
| No data, fetching | `cloud` + "Weather…" | `cloud` + "..." | Point 1 |
| No data, last attempt failed | `cloud` + "Weather err" | `cloud` + "-" | Point 1 |
| No data, nothing running (momentary) | `cloud` + "Weather" | `cloud` + "-" | As "fetching" |
| Data, last attempt failed | The last data, unchanged; the error shows only in the dropped tab | same | The last data (`WX-05`); the tooltip says when it was fetched (below) |

**Temperature text** (`ww.cpp:108-121`; `ws.cpp:361-368`):

- Value: `current.temperature_2m`, converted first, then rounded with `std::lround` (half away from zero) to an integer. Conversion before rounding matters: 0.4 °C shows `0°C` but `33°F` (32.72), not `32°F`.
- Format horizontal: `{value}{unit}` with no space: `5°C`, `-3°C`, `41°F`. Unit is U+00B0 followed by `C` or `F`.
- Format vertical: `{value}°`, no letter: `5°`.
- `std::lround` returns an integer, so `-0.4` shows `0`, never `-0`.

**Layout** (`ww.cpp:36-87`; `widget.cpp:259-300`):

| Aspect | Reference | Shelly |
|---|---|---|
| Order | Glyph, then text (default `glyph_position`) | Same |
| Gap | 4 px × content scale (`Style::spaceXs`), only when there is text | Shelly's spacing token for glyph and value |
| Glyph | 16 px × content scale (`Style::baseGlyphSize`), colour `on_surface` (or the widget's `icon_color`) | Glyph size token; the bar's foreground (`BAR-04`) |
| Text | 14 px × font scale (`Style::fontSizeBody`), the bar's weight; colour `on_surface`; one line; start-aligned on a horizontal bar | The bar's font size and weight (`WGT-02`) |
| Vertical bar | `vertical = height > width`; glyph above text, text centred, text width up to the bar's thickness; no rotation | Same (no `RotatedBin`; the text is at most 4 characters) |
| Cross-axis | Both centred across the bar | Same |
| Width | Measured text width; no tabular figures | Tabular figures and, since D252, no reserved width (point 15) |

### Weather codes: glyph and description

Day and night differ only for codes 0, 1 and 2. Glyph names are the reference's aliases resolved through `lib/render/text/glyph_registry.cpp:122-133`, i.e. the names in the font; each was checked in the font's name list. All are outline glyphs; no `-filled` name is involved (`DS-32`).

| Reference alias | Font name (Shelly) |
|---|---|
| `weather-sun` | `sun` |
| `weather-moon` | `moon` |
| `weather-cloud-sun` | `cloud-sun` |
| `weather-moon-stars` | `moon-stars` |
| `weather-cloud` | `cloud` |
| `weather-cloud-haze` | `cloud-fog` |
| `weather-cloud-rain` | `cloud-rain` |
| `weather-cloud-snow` | `cloud-snow` |
| `weather-cloud-lightning` | `cloud-bolt` |
| `weather-cloud-off` (shortcut tile only, not the widget) | `cloud-off` |
| `weather-sunrise`, `weather-sunset` (Weather tab only) | `sunrise`, `sunset` |

The complete mapping (`ws.cpp:370-461`). "Short" is what the bar tooltip shows (`ww.cpp:175`); "Full" is used only by the dropped Weather tab. Meanings are Open-Meteo's WMO table.

| Code | Open-Meteo meaning | Glyph by day | Glyph by night | Short | Full |
|---|---|---|---|---|---|
| 0 | Clear sky | `sun` | `moon` | Clear | Clear sky |
| 1 | Mainly clear | `cloud-sun` | `moon-stars` | Mostly clear | Mainly clear |
| 2 | Partly cloudy | `cloud-sun` | `moon-stars` | Cloudy | Partly cloudy |
| 3 | Overcast | `cloud` | `cloud` | Overcast | Overcast |
| 45, 48 | Fog, depositing rime fog | `cloud-fog` | `cloud-fog` | Fog | Fog |
| 51, 53, 55 | Drizzle: light, moderate, dense | `cloud-rain` | `cloud-rain` | Drizzle | Drizzle |
| 56, 57 | Freezing drizzle | `cloud-rain` | `cloud-rain` | Drizzle | Drizzle |
| 61, 63, 65 | Rain: slight, moderate, heavy | `cloud-rain` | `cloud-rain` | **Drizzle** | **Drizzle** |
| 66, 67 | Freezing rain | `cloud-rain` | `cloud-rain` | **Drizzle** | **Drizzle** |
| 71, 73, 75 | Snow fall | `cloud-snow` | `cloud-snow` | Snow | Snow |
| 77 | Snow grains | `cloud-snow` | `cloud-snow` | Snow | Snow |
| 80, 81, 82 | Rain showers | `cloud-rain` | `cloud-rain` | Showers | Rain showers |
| 85, 86 | Snow showers | `cloud-snow` | `cloud-snow` | Snow showers | Snow showers |
| 95 | Thunderstorm | `cloud-bolt` | `cloud-bolt` | Storm | Thunderstorm |
| 96, 99 | Thunderstorm with hail | `cloud-bolt` | `cloud-bolt` | Storm | Thunderstorm |
| 46, 47 (not WMO codes Open-Meteo sends) | — | `cloud-fog` | `cloud-fog` | Weather | Unknown |
| 52, 54, 58 to 60, 62, 64 | — | `cloud-rain` | `cloud-rain` | Drizzle | Drizzle |
| 72, 74, 76 | — | `cloud-snow` | `cloud-snow` | Snow | Snow |
| 97, 98 | — | `cloud-bolt` | `cloud-bolt` | Storm | Thunderstorm |
| Anything else (4 to 44, 49, 50, 68 to 70, 78, 79, 83, 84, 87 to 94, negative, above 99) | — | `cloud` | `cloud` | Weather | Unknown |

The ranges in the code are 45 to 48 for the fog glyph but `45 || 48` for the fog text; 51 to 67 and 80 to 82 for the rain glyph; 71 to 77 and 85 to 86 for snow; 95 to 99 for the storm. Rain and freezing rain are called "Drizzle" (point 4).

**Day or night** is Open-Meteo's `current.is_day` for the current 15-minute step, nothing computed locally (`ws.cpp:608`). It accepts `1`/`0` or `true`/`false`; a missing or other value means day. The glyph therefore changes only when a fetch lands: up to 30 minutes (plus Open-Meteo's 15-minute step) after sunrise or sunset.

### Tooltip

Reference rows, in order (`ww.cpp:158-215`). The reference draws them as a two-column table: key, then value (`bar.md`, Tooltips, "Table form").

| # | Key (`en.json`) | Value | Shown when |
|---|---|---|---|
| 1 | Condition | Short description of `current.weather_code` | Always |
| 2 | Temperature | `{lround(T)}{unit}` | Always |
| 3 | Feels Like | `{lround(apparent)}{unit}` | `current.apparent_temperature` is a number |
| 4 | Low | today's `temperature_2m_min`, same format | A daily entry for today exists |
| 5 | High | today's `temperature_2m_max` | same |
| 6 | Humidity | `{relative_humidity_2m}%` (integer; missing = 0) | Always |
| 7 | Wind | `{lround(speed)} {km/h or mph} {dir}`; mph = km/h × 0.621371; `dir` on 8 points: `N NE E SE S SW W NW`, index `lround(((deg mod 360) + 360) mod 360 / 45) mod 8` (`ww.cpp:21-26`) | Always (missing = `0 km/h N`) |
| 8 | UV Index | `uv_index` with one decimal (`{:.1F}`); missing or null = `0.0` | Always |
| 9 | Sunrise | today's `sunrise` as `%H:%M`, the **place's** local time | today exists and the string is non-empty |
| 10 | Sunset | today's `sunset` as `%H:%M` | same |

- "Today" is the first daily entry left after dropping dates before the place's current date (`dropPastForecastDays`, `ws.cpp:83-98`; the date uses `utc_offset_seconds`).
- The temperature rows use the same conversion and rounding as the bar.
- Sunrise and sunset go through `formatIsoTime(iso, "%H:%M")` (`time_format.cpp:428`): an unparsable string is shown as it is.
- With no data the reference has **no tooltip** (`ww.cpp:158-161`).
- The tooltip text is rebuilt on every update and replaced in place while it shows (`bar.md`).

**Shelly** (§6.3: "place name, condition, and whatever else the reference shows"; `WX-05`):

1. The place name, from `location.name`, read live. If it is empty while coordinates are set (hand-edited file): `"{lat:.4f}, {lon:.4f}"`, the reference's label for manual coordinates (`ls.cpp:94`). The reference's bar tooltip has no place line; this is Shelly's.
2. Rows 1 to 10 as above, labels in Shelly's sentence case ("Feels like", "UV index"). Wind unit: point 3. Null UV: point 17. Polar sunrise and sunset: point 14.
3. **"Updated"** with the fetch time, when the data shown did not come from a successful fetch of the current cycle: the last attempt failed, or the cache is shown before the first fetch returns (`WX-05`; point 2). New in Shelly: the reference shows no time anywhere, not even in its Weather tab.
4. No data yet: point 1.

Tooltip shape: point 8. Attribution: point 9.

### Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | `panel-toggle control-center weather` (`widget_gesture_defaults.cpp:97`, `121`) | None (`DS-44`) |
| Middle click | `settings-open-widget`, every widget's default (`:14-18`) | None |
| Right click, scroll | None | None |

The hover tint applies as on every bar widget (`DS-40`, `bar.md`). With no action bound there is no pointing-hand cursor (`widget.cpp:423-426`, per `bar.md`).

### Availability

- **Reference:** the weather service has a location when the location service publishes one: IP, geocoded address, or both manual coordinates valid (`ls.cpp:75-97`; `app.cpp:1871-1891`). It fetches whenever `[weather] enabled` is on, whether or not a bar widget exists (the tab, the lock screen and the shortcut tile use it too).
- **Shelly:** a location is set when `location.latitude` and `location.longitude` are both present, finite and in range. A name without coordinates is no location; one coordinate without the other is no location (as `location.mdx` says), and `--check-config` should say so.
- The widget shows when `widget.weather.visible` is on **and** a location is set; otherwise it renders nothing (`WGT-03`).
- The service fetches only while the widget is visible and a location is set (`NFR-02`: hidden widgets do not poll; `NFR-05`). Point 11.

### Refresh

| Trigger | Reference | Source |
|---|---|---|
| Start-up | Load the cache, then fetch **at once**, whatever the cache's age | `ws.cpp:268-273` |
| Successful fetch | Next fetch `max(5, refresh_minutes)` = 30 minutes later | `ws.cpp:667` |
| Location coordinates change (more than 1e-6°) | Fetch at once | `ws.cpp:292-303` |
| Location removed | Clear the data; no further fetches | `ws.cpp:283-289`, `332-338` |
| Resume from suspend | Fetch at once | `app.cpp:1274` |
| `[weather]` changes with data present (e.g. `unit`) | No fetch; the next one is recomputed from the fetch time | `ws.cpp:463-488` |
| Weather re-enabled | Reload the cache and fetch | `ws.cpp:478-481` |

- Deadlines are wall-clock (`system_clock`), turned into a poll timeout for the main loop (`ws.cpp:307-323`; `weather_poll_source.h`).
- One request at a time. A refresh asked for during a request is queued and runs when it returns (`m_refreshQueued`, `ws.cpp:325-348`).
- Shelly: 30 minutes after each success (`WX-03`); at start-up and when the widget becomes visible, fetch at once as the reference does; on resume, point 16.

### Retry after a failure

`ws.cpp:27-28`, `678-682`.

- **Failure** is any of: a transport error or timeout; an HTTP status of 400 or more (`CURLOPT_FAILONERROR`, `http.cpp:225`); a parse error (below).
- **Delays:** 30 s, then doubled after each further failure, capped at 5 minutes: 30, 60, 120, 240, 300, 300, … seconds.
- **Reset** to 30 s by a successful fetch only. Not by a location change (quirk; Shelly resets it there too, point 7).
- A failure clears a refresh that was queued meanwhile (`ws.cpp:679`); it is replaced by the retry.
- On failure the old data stays (`m_snapshot` untouched), forecast days and hours already past are dropped from it, and the error text is set: "Weather fetch failed" or "Could not parse weather response" (`ws.cpp:534-541`, `670-675`). Only parse errors are logged by the service; transport errors are logged by the HTTP client with the URL and status (`http.cpp:664-668`).

### Cache

| Aspect | Reference | Shelly |
|---|---|---|
| File | `$XDG_CACHE_HOME/noctalia/weather.json`, else `~/.cache/noctalia/weather.json`, else `/tmp/noctalia-weather-cache.json` (`ws.cpp:695-703`) | `$XDG_CACHE_HOME/shelly/weather.json` (`CFG-01`; `paths::cache_dir()`) |
| Also | The raw response is downloaded to `/tmp/noctalia-weather/forecast.json` via a `.part` file (`ws.cpp:506-508`, `693`; `http.cpp:202`) | Nothing in `/tmp`: the body is read in memory |
| Content | The whole parsed snapshot: place name, source label, latitude, longitude, generation time, UTC offset, time zone and abbreviation, elevation, units, current conditions, up to 168 hours and 7 days, `fetched_at` in Unix seconds (`ws.cpp:809-885`) | Proposal: `{"version":1,"latitude":…,"longitude":…,"fetched_at":…,"response":<Open-Meteo body>}`. The body is parsed by the same parser as a fresh response: one code path, one set of tests. |
| Written | After every successful fetch, synchronously, `json.dump(2)` through `std::ofstream`: not atomic, default mode | After every successful fetch, on a worker (`SerialWorker`), temporary file and rename, mode 0600 (it holds coordinates; D20) |
| Read | At start-up and when weather is re-enabled, synchronously (`ws.cpp:707-807`) | At start-up and when the widget becomes visible, off the main loop |
| Trusted | **Any age, any place.** It is shown at once, and its coordinates even become the service's location until the location service says otherwise. A fetch is started at once anyway. Past days and hours are dropped on load. | Only when its coordinates equal `location.latitude` and `location.longitude` (within 1e-6); any age; a fetch is started at once; the "Updated" line shows its age (point 5) |
| Location cleared | The file stays | Delete the file (`NFR-05`) |

The location service keeps its own cache, `location.json` (geocoded coordinates per address, `ls.cpp:287-370`). Shelly has no run-time geocoding, so nothing replaces it.

### When the location changes

**Reference** (`ws.cpp:277-305`; `app.cpp:1871-1891`):

- New coordinates: a fetch is queued. The old place's data stays on the bar until the new response arrives.
- If a request for the old coordinates is in flight, its response is **accepted and labelled with the new place's name and coordinates** (`ws.cpp:565-568`); the queued refresh then fetches again.
- Name changed, same coordinates: no fetch; the new name reaches the snapshot only with the next fetch.
- Location removed: data and error cleared, widget shows "No location".

**Shelly** (proposal, point 7):

- The location search writes `location.name`, `location.latitude` and `location.longitude` **in one write** (`Store::set_all`, D13), so the shell never acts on a half-changed location.
- New coordinates: cancel the request in flight, drop the data and the cache, reset the retry delay, fetch at once. The widget shows the "fetching" state of point 1 until the response arrives, never the old place's weather under the new name.
- Name changed only: the tooltip follows at once (`CFG-06`); no fetch.
- Location cleared (the search's clear action resets all three keys in one write): cancel, drop data, delete the cache, hide the widget (`WGT-03`); no further requests (`NFR-05`).

### Unit change

Conversion is local; the API is always asked for °C and km/h (`ws.cpp:361-368`; `ww.cpp:166-170`). A change of `widget.weather.unit` re-renders the bar text and tooltip at once (`CFG-06`) and sends no request.

## Implementation notes for the port

### The forecast request (reference)

`ws.cpp:509-517`. One GET, no custom headers:

```
https://api.open-meteo.com/v1/forecast?latitude={lat}&longitude={lon}
  &current=temperature_2m,apparent_temperature,wind_speed_10m,wind_direction_10m,weather_code,is_day,uv_index,relative_humidity_2m
  &hourly=temperature_2m,relative_humidity_2m,precipitation_probability,weather_code,is_day,wind_speed_10m
  &daily=temperature_2m_max,temperature_2m_min,weather_code,sunrise,sunset
  &forecast_days=7&forecast_hours=168&timezone=auto
```

(Shown on several lines; it is one URL without spaces.)

| Parameter | Value | Notes |
|---|---|---|
| `latitude`, `longitude` | `std::format("{:.4F}", v)`: four decimals, e.g. `52.5244`, `-79.3986` (`ws.cpp:705`) | About 11 m. Open-Meteo snaps to its grid and echoes other coordinates; the reference ignores the echo. |
| `current` | 8 variables | Units are Open-Meteo's defaults: °C, km/h, degrees, %, and a unitless UV index |
| `hourly` | 6 variables | Only the dropped Weather tab and lock screen use them |
| `daily` | 5 variables | Today's entry feeds Low, High, Sunrise, Sunset |
| `forecast_days`, `forecast_hours` | 7, 168 | |
| `timezone` | `auto` | Times come back in the place's local time, without an offset |
| `temperature_unit`, `wind_speed_unit` | **not sent** | Conversion is local |

**Shelly's request** (proposal, point 6): the same, without `hourly` and `forecast_hours`, and with `forecast_days=2`. The bar never reads hourly data; two days keep a "today" after the place's midnight until the next fetch. Coordinates formatted the same way.

```
https://api.open-meteo.com/v1/forecast?latitude=52.5244&longitude=13.4105&current=temperature_2m,apparent_temperature,wind_speed_10m,wind_direction_10m,weather_code,is_day,uv_index,relative_humidity_2m&daily=temperature_2m_max,temperature_2m_min,weather_code,sunrise,sunset&forecast_days=2&timezone=auto
```

### Response fields read

`ws.cpp:543-662`. "Required" means a missing or mistyped value fails the whole response (parse error, retry).

| Field | JSON type | Required | Reference default | Used by the bar widget |
|---|---|---|---|---|
| `current` | object | yes (`json.at`) | | yes |
| `current.temperature_2m` | number | yes | | text, row 2 |
| `current.weather_code` | **integer** (`is_number_integer`; `3.0` fails) | yes | | glyph, row 1 |
| `current.is_day` | integer 0/1, or bool | no | day | glyph |
| `current.apparent_temperature` | number or null | no | absent: row 3 hidden | row 3 |
| `current.relative_humidity_2m` | integer | no | 0 | row 6 |
| `current.wind_speed_10m` | number | no | 0 | row 7 |
| `current.wind_direction_10m` | integer | no | 0 | row 7 |
| `current.uv_index` | number or null | no | 0 | row 8 |
| `current.time`, `current.interval` | string, integer | no | | no |
| `daily` | object with arrays `time`, `temperature_2m_max`, `temperature_2m_min`, `weather_code`, `sunrise`, `sunset` | **all required** (`json.at`) | | rows 4, 5, 9, 10 |
| `daily` entry `i` | `time` string, max and min numbers, code a number (here `is_number`, not integer); sunrise and sunset strings or anything | | entry skipped if any of the first four is mistyped; sunrise/sunset non-string becomes `""` | |
| `hourly` | object with six arrays | **all required** in the reference | | no |
| `utc_offset_seconds` | integer | no | 0 | "today" |
| `timezone`, `timezone_abbreviation`, `elevation`, `generationtime_ms`, `*_units` | | no | | no (tab only) |

- Arrays of different lengths: the shortest wins (`std::min` of all lengths and the requested count).
- If Shelly drops `hourly` from the request (point 6), the parser must not require it.
- Booleans (`readBool`, `ws.cpp:165-177`): a bool, or an integer where non-zero is true; anything else is the fallback.
- Optional numbers: a non-number, `null` included, is the fallback (`readOptionalNumber`, `ws.cpp:125-131`).

### Sample responses (for `TEST-01`)

Forecast, Shelly's request above, live on 2026-11-17 (Berlin). The `current_units` and `daily_units` objects are shortened.

```json
{
  "latitude": 52.528915, "longitude": 13.423877, "generationtime_ms": 0.311,
  "utc_offset_seconds": 3600, "timezone": "Europe/Berlin", "timezone_abbreviation": "GMT+1", "elevation": 46.0,
  "current_units": {"time": "iso8601", "interval": "seconds", "temperature_2m": "°C", "wind_speed_10m": "km/h", "weather_code": "wmo code", "is_day": ""},
  "current": {"time": "2026-11-17T10:15", "interval": 900, "temperature_2m": 5.1, "apparent_temperature": 2.5,
              "wind_speed_10m": 6.5, "wind_direction_10m": 161, "weather_code": 3, "is_day": 1,
              "uv_index": 1.05, "relative_humidity_2m": 85},
  "daily_units": {"time": "iso8601", "temperature_2m_max": "°C", "sunrise": "iso8601"},
  "daily": {"time": ["2026-11-17", "2026-11-18"],
            "temperature_2m_max": [8.7, 10.5], "temperature_2m_min": [4.7, 8.0],
            "weather_code": [80, 80],
            "sunrise": ["2026-11-17T07:31", "2026-11-18T07:33"],
            "sunset": ["2026-11-17T16:10", "2026-11-18T16:09"]}
}
```

Expected: bar `cloud` + `5°C` (or `41°F`); tooltip Berlin, Germany / Overcast / 5°C / Feels like 3°C / Low 5°C / High 9°C / Humidity 85% / Wind 7 km/h S / UV index 1.1 (`1.05` is stored as 1.05000000000000004, so it rounds up; prefer values away from a half in tests) / Sunrise 07:31 / Sunset 16:10. With the reference request the response also has `hourly_units` and `hourly` (168 entries, starting at the current hour); about 8 KB in all.

Forecast error (HTTP 400): `{"reason":"Latitude must be in range of -90 to 90°. Given: 95.0.","error":true}`

Polar night (Longyearbyen, 2026-11-17): `"daily":{"time":["2026-11-17"],"sunrise":["2026-11-17T00:00"],"sunset":["2026-11-17T00:00"]}`. Polar day (McMurdo): `"sunrise":["2026-11-17T00:00"],"sunset":["2026-11-18T00:00"]`.

### Day and night, time zones

- Day or night: `current.is_day` only (above). The reference never compares with sunrise and sunset.
- All times in the response are the **place's** local time (`timezone=auto`), without an offset. Sunrise and sunset are shown as they come, so a place in another zone shows its own local times.
- "Today" for the daily entries is the place's date: now + `utc_offset_seconds`, formatted `%Y-%m-%d` in UTC (`ws.cpp:65-72`). The offset is the one at fetch time; a daylight-saving change between fetches can shift it by an hour until the next fetch.
- The fetch time (`fetched_at`) is the system clock; the "Updated" line formats it in the **system's** zone.

### Unit conversion

`ws.cpp:361-368`; `ww.cpp:166-170`.

- °F = 32 + °C × 1.8, on the unrounded value, then `lround`.
- mph = km/h × 0.621371, then `lround`. Applies when the unit is imperial (point 3).
- Symbols: `°C`, `°F`; wind `km/h`, `mph`; humidity `%`; UV one decimal.

### Geocoding: what the reference calls, and the replacement

**Reference, to be replaced** (`ls.cpp:180-250`):

| Call | Response read | Label |
|---|---|---|
| `GET https://api.noctalia.dev/geolocate` | `lat`, `lng` (numbers, required), `city`, `country` | `"{city}, {country}"`, else "Current location" |
| `GET https://api.noctalia.dev/geocode?city={url-encoded address}` | `lat`, `lng`, `name`, `country` | `"{name}, {country}"` (`compactLocationLabel`, `ls.cpp:301-309`), else the address as typed |

Both are forbidden (`REF-20`). The second is replaced by Open-Meteo's search, made from Settings while the user types; nothing is geocoded at run time.

**Replacement request:**

```
GET https://geocoding-api.open-meteo.com/v1/search?name={query}&count=10&language=en&format=json
```

| Parameter | Value | Notes (Open-Meteo documentation) |
|---|---|---|
| `name` | The trimmed query, percent-encoded as UTF-8 (`São Paulo` → `S%C3%A3o%20Paulo`, `Toronto, ON` → `Toronto%2C%20ON`) | Empty and one-character queries return nothing; two characters match a name exactly; three or more match by normalised prefix, case- and diacritic-insensitive. A qualifier after a comma (country, ISO code, admin1 or its abbreviation) narrows the results and must match exactly. A postal code also works. |
| `count` | `10` | Default 10; 1 to 100, else HTTP 400 |
| `language` | `en` | UI is English only (§1.4); names are translated where available (`München` → "Munich") |
| `format` | `json` | The alternative is protobuf |
| `countryCode`, `apikey` | not sent | |

Sample (live, 2026-11-17), `name=Berlin&count=2`:

```json
{"results":[
  {"id":2950159,"name":"Berlin","latitude":52.52437,"longitude":13.41053,"elevation":74.0,"feature_code":"PPLC",
   "country_code":"DE","admin1_id":2950157,"admin3_id":6547383,"admin4_id":6547539,"timezone":"Europe/Berlin",
   "population":3426354,"postcodes":["10967","13347"],"country_id":2921044,"country":"Germany",
   "admin1":"State of Berlin","admin3":"Berlin, Stadt","admin4":"Berlin"},
  {"id":5083330,"name":"Berlin","latitude":44.46867,"longitude":-71.18508,"elevation":311.0,"feature_code":"PPL",
   "country_code":"US","admin1_id":5090174,"admin2_id":5084973,"admin3_id":5083340,"timezone":"America/New_York",
   "population":9367,"postcodes":["03570"],"country_id":6252001,"country":"United States",
   "admin1":"New Hampshire","admin2":"Coos","admin3":"City of Berlin"}],
 "generationtime_ms":0.209}
```

- **No match:** HTTP 200 and no `results` key at all: `{"generationtime_ms":0.10}`.
- **Bad request:** HTTP 400, `{"reason":"Parameter count must be between 1 and 100.","error":true}`; a missing `name` gives the same shape.
- Every `admin*`, `population` and `postcodes` key may be absent (empty ones are left out, not sent as `""`).

| Field | Type | Use |
|---|---|---|
| `name` | string | Picker row, first line; stored name |
| `admin1` | string, may be absent | Picker row, second line; stored name (point 12) |
| `country` | string, may be absent | Picker row, second line; stored name |
| `latitude`, `longitude` | number | Stored; a result without both is skipped |
| `id` | integer | Row identity in the list only |
| `country_code`, `timezone`, `population`, `admin2..4`, `feature_code`, `elevation`, `postcodes` | | Not used |

**Picker behaviour** (proposal; `WX-01`, `NFR-06`): search 400 ms after the last keystroke or at once on Enter; no request below two characters; a new query cancels the one in flight and late responses are ignored; up to ten rows, keyboard-selectable; inline messages for "No places found" and a network failure (the reference's text is "Address lookup failed"). Picking a row writes the three keys in one write (D13). The row shows the stored name, with a clear action that unsets all three in one write.

**Stored name** (point 12): `name`, `admin1` and `country` joined with `", "`, leaving out empty parts and leaving out `admin1` when it contains `name` ("Berlin, Germany", "Portland, Oregon, United States", "Munich, Bavaria, Germany"). Coordinates are stored as received; D112 writes them with six significant digits (about 10 m, 100 m past ±100° longitude).

### HTTP client

| Aspect | Reference (libcurl) | Shelly (libsoup 3, D2) |
|---|---|---|
| User-Agent | `noctalia/5.5.0` (`"noctalia/" NOCTALIA_VERSION`, `http.cpp:18`, `120`) | `shelly/<version>` (`shelly/0.1.0` now): the `user-agent` property of the `SoupSession`. No Noctalia name (`REF-22`). |
| Connect timeout | 10 s (`http.cpp:227`) | `SoupSession:timeout` = 10 s (covers connecting and each read) |
| Total timeout | 30 s (`http.cpp:226`) | libsoup has none: a 30 s timer that cancels the request's `GCancellable` |
| Redirects | followed | libsoup's default (followed) |
| HTTP errors | status ≥ 400 is a failure (`FAILONERROR`) | Treat any non-2xx status as a failure; a 400 body has `reason`, worth logging once (`NFR-07`) |
| Headers | none besides User-Agent | Same; libsoup adds `Accept-Encoding` |
| DNS | curl's threaded resolver; `CURLOPT_QUICK_EXIT` so a stuck lookup never stalls cleanup on the main loop (`http.cpp:124-128`) | `GResolver` (threaded inside GIO) |
| TLS | libcurl's, optional CA bundle path | GIO's TLS backend: **glib-networking must be installed at run time**, or every HTTPS request fails. Record with libsoup in the dependency table (§8). |
| Offline mode | `[shell] offline_mode` | None (dropped) |
| Concurrency | Downloads to the same file are merged (`http.cpp:193-200`) | One request in flight per service; a new one cancels the old |

Both processes need HTTP: the shell for weather, `shelly-settings` for the search (it already links the services library, D111). One `SoupSession` per process.

### Main loop (`NFR-01`)

The reference blocks its main loop in small ways that Shelly must not copy:

| Reference | Where | Shelly |
|---|---|---|
| Reads and parses the downloaded file with `std::ifstream` on the main loop | `ws.cpp:543-545` | `soup_session_send_and_read_async` gives the body in memory; parsing about 2 KB of JSON (8 KB with `hourly`) on the main loop is negligible |
| Writes the cache synchronously, not atomically | `ws.cpp:879-884` | `SerialWorker`, temporary file and rename |
| Reads the cache synchronously at start-up | `ws.cpp:707-717` | Read on a worker or with `Gio::File::load_contents_async`, result marshalled back |
| `create_directories` for `/tmp/noctalia-weather` before each fetch | `ws.cpp:506-507` | Not needed |
| Writes the download to a file with `fwrite` from curl's callback | `http.cpp:223` | In memory |

Use the reference's names for nlohmann/json reads (Shelly already depends on it, D59), and keep the MIT notice on the ported service (`REF-21`).

### Night light (M8): what `computeSolarTimes` needs

`day_night_schedule.cpp:42-97`. Inputs: `latitude` and `longitude` in degrees and the current time; it reads the **system's** local time (`localtime_r`) for the day of the year (`tm_yday`) and the UTC offset (`tm_gmtoff`). Output: sunrise and sunset in minutes after local midnight, rounded and wrapped to 0 to 1439; `{0, 0}` means polar night and `{0, 1440}` polar day. It uses no network and no Open-Meteo data. So M8 needs only `location.latitude` and `location.longitude` (`NL-11`), and the times it computes can differ by a minute or two from Open-Meteo's (different formula), and by whole hours when the place is in another time zone than the system.

## Dropped, and why

| Reference feature | Why |
|---|---|
| IP geolocation (`auto_locate`, `api.noctalia.dev/geolocate`) | `REF-20`, `NL-13` |
| Address geocoding through `api.noctalia.dev/geocode` | `REF-20`; replaced by Open-Meteo's search (`WX-01`) |
| Run-time geocoding and its 6-hour, 5-minute and 30-day timers, `location.json` cache | Shelly stores coordinates once picked; nothing to resolve at run time |
| Location source labels ("Auto", "Address", "Manual") | Only one source |
| Control center Weather tab: 7-day forecast, hourly rows, time zone and elevation rows, weather effects | Control center is a non-goal (§1.3); no forecast popup (§11 row 11) |
| `hourly` and 5 of the 7 forecast days in the request | Only the dropped tab reads them (point 6) |
| Lock screen weather card, desktop weather widget, control center shortcut tile | Not in §6.6; desktop widgets and the control center are non-goals |
| `[weather] enabled`, `effects`, `refresh_minutes`; `[shell] show_location`, `offline_mode` | See Settings |
| `[widget.weather]` `max_length`, `show_condition`, `show_temperature`, `glyph_position`, `peek`, `peek_delay_ms` and the common keys | See Settings; §6.3 fixes the display |
| Condition text on the bar ("5°C Overcast") | §6.3: glyph and temperature only |
| "Weather off" and "No location" texts on the bar | No switch; no location hides the widget (`WGT-03`) |
| Left click to the Weather tab; middle click to the widget's settings | `DS-44` |
| Raw download in `/tmp/noctalia-weather/` | In memory; nothing world-readable in `/tmp` |
| Cache fallbacks to `~/.cache` and `/tmp` | `paths::cache_dir()` |

## Edge cases to test

**Unit tests (`TEST-01`, no display, no network):**

- Parse the sample above: 5.1 °C, code 3, day, humidity 85, wind 6.5 km/h at 161°, apparent 2.5, today 4.7 to 8.7, sunrise `07:31`, sunset `16:10`.
- Parse failures, each a failure that schedules a retry: invalid JSON; no `current`; no `daily` or one of its six arrays; no `current.temperature_2m`; `current.weather_code` as `3.0`.
- `is_day`: `1`, `0`, `true`, `false`, missing (day), `"1"` (day: a string is not accepted).
- `apparent_temperature: null`: no "Feels like" row. `uv_index: null`: point 17.
- Daily arrays of unequal length; an entry with a null temperature is skipped.
- "Today" by the place's offset: `utc_offset_seconds` = 50400 (Kiritimati, +14 h) and −36000 (Honolulu) around UTC midnight; an entry dated yesterday is dropped; no entry left: Low, High, Sunrise, Sunset rows absent.
- Conversion and rounding: 0 → 32; 100 → 212; −40 → −40; 37 → 99 (98.6); 0.4 °C → `0°C` and `33°F`; −17.8 °C → `0°F` (−0.04), not `-0`; 2.5 → `3`; −2.5 → `-3`; −0.4 → `0`.
- Wind: 6.5 km/h → `7 km/h`, `4 mph`; direction 0 → N, 22.4 → N, 22.5 → NE, 161 → S, 337.5 → N, 359 → N, −45 → NW, 720 → N.
- UV: 1.26 → `1.3`; 0 → `0.0`.
- Code table: every integer from −1 to 100, by day and by night, against the table above.
- Request URL: coordinates `52.52437`, `13.41053` → `latitude=52.5244&longitude=13.4105`; `-79.39864` → `-79.3986`.
- Geocoding: the Berlin sample (two rows, labels "Berlin, Germany" and "Berlin, New Hampshire, United States"); no `results` key → empty list; HTTP 400 with `reason` → error; a row without `admin1` or `country`; a row without `latitude` skipped; percent-encoding of `São Paulo`, `Toronto, ON`, `a&b`.
- Retry with a fake clock: 30, 60, 120, 240, 300, 300 s; back to 30 after a success; back to 30 after a location change (point 7).
- Cache: round trip; cache for other coordinates ignored; corrupt or truncated file ignored without a crash (`NFR-04`); file written with mode 0600.
- Polar sunrise and sunset pairs (samples above): rows omitted (point 14).

**Manual (`TEST-02`):**

- No location: the widget takes no space; the editor row shows the hint. Pick a place in Settings with the eye on: the widget appears within about 200 ms with the fetching state, then data.
- `--verbose`: no request while the widget is hidden or no location is set (`NFR-02`, `NFR-05`); exactly one weather request after picking a place (one write, D13); none after changing the unit.
- Offline at start-up with a cache: cached data shows, tooltip has "Updated". Offline without a cache: point 1. Network back: data within 5 minutes at most.
- Change the place while a request is in flight (throttle the network): the new place's name never shows the old place's weather.
- Clear the location: the widget disappears, the cache file is gone, no further requests.
- Suspend for over 30 minutes, resume: fresh data shortly after (point 16).
- Vertical bar (left and right): glyph over `5°`; the bar does not change width.
- Width: `9°C` to `10°C` to `-1°C` does not move neighbours (`DS-04`).
- A place in another time zone (e.g. Tokyo from Europe): sunrise and sunset are Tokyo's local times; Low and High are Tokyo's today.
- Search: one character sends nothing; fast typing shows only the last query's results; keyboard only (`NFR-06`); no network: inline message, Settings stays responsive.
- Glyphs by day and night at a clear-sky place (code 0 and 1 or 2).
- Missing glib-networking: weather fails with a logged TLS error, nothing crashes.

## Points to decide

Where the reference and the requirements pull apart or leave a gap. Each has a proposal (`SCOPE-03`); "Owner" says whether it needs the owner's answer or can be recorded as a decision.

| # | Requirement | Reference | Proposal | Owner |
|---|---|---|---|---|
| 1 | `WGT-04` (every widget has a tooltip), `WX-05`; nothing says what shows before the first data | Bar text "Weather…" while fetching, "Weather err" after a failure ("..." and "-" on a vertical bar), `cloud` glyph, **no tooltip** | Show the `cloud` glyph alone, no text. Tooltip: the place name, then "Fetching weather…" or the reference's error text ("Weather fetch failed", "Could not parse weather response"). Copying "Weather err" onto the bar would be the strict port, at odds with G2. | **Yes** |
| 2 | `WX-05`: "the tooltip shows when it was last updated" | Nothing shows a time | Last line "Updated 14:05" (`%H:%M`, system zone) when fetched today, else "Updated 16 Nov 14:05". Shown when the last attempt failed and while start-up shows the cache. | No |
| 3 | `WX-02` is a "Temperature unit" | `imperial` also turns the wind into mph | Fahrenheit also shows mph, Celsius km/h, as the reference's unit system does. Alternative: always km/h. | **Yes** (small) |
| 4 | `WX-03`: port the code-to-description mapping | Rain and freezing rain (61 to 67) are "Drizzle"; partly cloudy (2) is "Cloudy" in the short table the tooltip uses | Copy verbatim (parity). If the owner prefers, correct to "Rain", "Freezing rain", "Partly cloudy" (three strings). | **Yes** (optional) |
| 5 | `WX-05`, `CFG-01` (cache) | The cache is shown whatever its age and place; its coordinates even stand in for the location | Use it only when its coordinates match `[location]`; any age; fetch at once anyway; the "Updated" line shows its age | No |
| 6 | §11 row 11 (no forecast popup); `NFR-02` | Requests 168 hours and 7 days for the tab | Drop `hourly`, ask `forecast_days=2`. Invisible on screen; reverts in one line if the forecast popup alternative is ever chosen. | No |
| 7 | `CFG-06`, `WX-04` | A response for the old coordinates is stored under the new name; the retry delay survives a location change | Cancel the request in flight, clear data and cache, reset the retry delay, fetch at once | No |
| 8 | `DS-41` ("single-line where possible"), `DESIGN.md` Tooltip ("Text only") | A two-column key and value table of ten rows | A custom tooltip content (GTK 4: `query-tooltip` with `Gtk::Tooltip::set_custom`): the place on the first line, then a two-column grid of labels. Text only, no controls. Needs a line in `DESIGN.md`, which the owner agreed (D38). | **Yes** |
| 9 | `REF-21`; Open-Meteo's licence | The data are CC BY 4.0: "include a link next to any location Open-Meteo data are displayed", e.g. "Weather data by Open-Meteo.com"; geocoding data from GeoNames (CC BY). The reference only says "via open-meteo.com" in a Settings description. | A caption with the link on the Weather sub-page ("Weather data by Open-Meteo.com, places by GeoNames"), and both in `THIRD_PARTY_NOTICES.md` and the README. Nothing in the bar tooltip (tooltips hold no controls). | **Yes** |
| 10 | `NFR-05`: requests "only once a location has been set" | — | A search necessarily sends the typed text before a location exists. Read it as: geocoding only from Settings, only while the user types in the search (debounced, two characters or more); the shell sends nothing until coordinates are set. Record as a decision. | No |
| 11 | `NFR-02`: hidden widgets do not poll | Fetches whenever `[weather] enabled`, widget or not | Fetch only while `widget.weather.visible` is on and a location is set; when the eye turns on, use the cache and fetch at once | No |
| 12 | `WX-01`: "the chosen place name is shown" | Label "name, country"; two Portlands in one country look the same | "name, admin1, country", leaving out empty parts and an `admin1` that contains the name | No |
| 13 | `REF-12`: grouped as the reference's Settings | Group "Location" (place, coordinates, schedule) and group "Weather" (unit) | On the Weather sub-page, put `location.*` in a group "Location" and the unit in "Weather". The schema now has all three in "Weather". | No |
| 14 | `WX-03` | In polar night or day the tooltip shows "Sunrise 00:00, Sunset 00:00" | Omit both rows when sunrise equals sunset, or sunset is the next day at 00:00 | No |
| 15 | `DS-04` names temperature: tabular figures and the widest value's width | Neither | Tabular figures; reserve the wider of `-88°C` and `888°C` (with `F` in Fahrenheit), which covers −99 to 999 | No |
| 16 | `WX-03` (refresh), `NFR-01` | Fetches on resume; wall-clock deadlines | GLib timeouts are monotonic and do not count suspended time, so a 30-minute timer can fire up to 30 minutes late after resume. Subscribe to logind's `PrepareForSleep(false)` in the weather service from M3 (one asynchronous D-Bus signal) and fetch on it. | No |
| 17 | `WX-03` | A null `uv_index` shows "0.0" | Omit the row, as "Feels like" is omitted for a null apparent temperature | No |
| 18 | `CFG-03`, `CFG-07` | One coordinate without the other is ignored silently | No location; `--check-config` reports the missing half | No |
