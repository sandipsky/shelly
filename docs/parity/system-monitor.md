# Parity: CPU and RAM widgets, system monitor service

Parity record for `CPU-01`, `RAM-01`, `SYS-01` and `SYS-02` (`REF-10`), with `NFR-01`, `NFR-02` and `DS-04` as they apply here. Shelly's CPU and RAM widgets have `[NEW]` settings and `[REF]` data: each is a glyph with an optional percentage. The reference has one `sysmon` widget that shows any of sixteen stats, fed by one sampling service; only the CPU-usage and RAM-percentage paths of both are ported. Reference version: Noctalia **5.5.0**. What the bar does for every widget (hover, tooltip placement, fonts) is in `bar.md`.

**Amended on 2026-12-04**, on the owner's request: both widgets have a second value and a click that switches to it, their glyphs changed, and there are a GPU widget and a Disk widget. These parts are `[NEW]` and specified in full in §6.3 (`CPU-02`, `RAM-02`, `GPU-01` to `GPU-13`, `DISK-01` to `DISK-10`, `SYS-03` to `SYS-07`); what they mean for this record is in "After M9" at the end. Everything above that section describes the CPU-usage and RAM-percentage port as it was built in M3.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `svc.cpp`, `svc.h` | `src/system/system_monitor_service.cpp`, `.h` |
| `stat.cpp`, `stat.h` | `src/system/cpu_stat.cpp`, `.h` |
| `sysmon.cpp`, `sysmon.h` | `src/shell/bar/widgets/sysmon_widget.cpp`, `.h` |
| `def.cpp` | `src/shell/bar/widgets/sysmon_widget_definition.cpp` |
| `units.cpp` | `src/system/format_units.cpp` |
| `types.h` | `src/config/config_types.h` |
| `mon.mdx` | `docs/user/services/system-monitor.mdx` |
| `sysmon.mdx` | `docs/user/bar/widgets/sysmon.mdx` |

| File | Read | What it holds |
|---|---|---|
| `src/system/system_monitor_service.h` | in full | `SystemStats`, the service interface, retain counts |
| `src/system/system_monitor_service.cpp` (1988 lines) | **in part**: 1 to 50, 110 to 149, 165 to 189, 560 to 604, 984 to 1083, 1200 to 1655, 1928 to 1988 | Poll clamping, ZFS ARC, start and stop, the sampling loop, `/proc/meminfo`, `/proc/net/dev`, `/proc/loadavg` |
| `src/system/cpu_stat.h`, `.cpp` | in full | `/proc/stat` parsing and the delta |
| `src/system/sysmon_threshold_profile.h` | in full | Default activity and critical thresholds |
| `src/system/cpu_freq.cpp` | in full | CPU frequency (read on every CPU tick; dropped) |
| `src/system/format_units.h`, `.cpp` | in full | MiB and GiB formatting |
| `src/shell/bar/widgets/sysmon_widget.h`, `.cpp` | in full | The bar widget |
| `src/shell/bar/widgets/sysmon_widget_definition.h`, `.cpp` | in full | Its settings |
| `src/shell/bar/widget_gesture_defaults.cpp` | lines 14 to 18, 81, 117 | Default actions of `sysmon` |
| `src/shell/bar/widget.cpp` | lines 405 to 427 | Hand cursor over a widget with a button action |
| `src/config/config_types.h` | lines 1477 to 1551 | `SystemConfig::MonitorConfig` and its defaults |
| `src/config/schema/config_schema_system.cpp` | lines 46 to 96 | `[system.monitor]` keys; no ranges attached |
| `src/shell/settings/settings_registry_system.cpp` | lines 57 to 150 | The reference's Settings GUI: groups, slider ranges |
| `src/shell/settings/widget_settings_registry.cpp` | line 253 | The widget picker's glyph for `sysmon` |
| `src/app/application_services.cpp` | lines 1134 to 1168 | Who creates and reconfigures the service |
| `lib/render/text/glyph_registry.cpp` | lines 22 to 30, 69 to 77 | Glyph aliases |
| `lib/render/core/color.cpp` | lines 146 to 191 | `lerpHsvChromaWeighted`, the tint blend |
| `lib/ui/style.h` | lines 24, 34, 37, 38 | Gap, glyph and text sizes |
| `tests/cpu_stat_test.cpp`, `tests/format_units_test.cpp` | in full | Behaviour the reference pins with tests |
| `docs/user/services/system-monitor.mdx`, `docs/user/bar/widgets/sysmon.mdx` | in full | User documentation |
| `example.toml` | lines 274 to 284 | `[system.monitor]` |
| `assets/translations/en.json` | `bar.widgets.sysmon.*`, `settings.widgets.*` (sysmon keys), `settings.schema.services.system-monitor.*` | UI strings |

**Not read:** the GPU readers (NVML, ROCm SMI, `intel_gpu.*`, the rest of `svc.cpp` 604 to 984 and 1658 to 1929), `cpu_temp_sensor.*`, `disk_mounts.*`, the disk `statvfs` helper, the control center's `system_tab.cpp`, the desktop and lock-screen sysmon widgets. All feed stats or surfaces Shelly does not have.

## Settings

### Reference: the `sysmon` widget, `[widget.<name>] type = "sysmon"`

Defaults are the member initialisers of `SysmonWidget::Options` (`sysmon.h:52-73`); keys from `def.cpp:31-278`; documented in `sysmon.mdx:10-31`.

| Key | Type | Default | Range or values | Shelly |
|---|---|---|---|---|
| `stat` | string | `"cpu_usage"` | 16 values: `cpu_usage`, `cpu_temp`, `cpu_freq`, `gpu_temp`, `gpu_usage`, `gpu_vram`, `gpu_vram_used`, `ram_used`, `ram_pct`, `swap_pct`, `disk_used_pct`, `disk_used`, `disk_free_pct`, `disk_free`, `net_rx`, `net_tx` (`def.cpp:32-117`) | Not a setting. The CPU widget is fixed to `cpu_usage`, the RAM widget to `ram_pct` (the percentage; `ram_used` feeds the tooltip). The other fourteen stats are dropped: `WGT-01` lists exactly two such widgets. |
| `path` | string | `"/"` | a mount path | Dropped: disk stats only |
| `interface` | string | `""` | an exact `/proc/net/dev` name | Dropped: network stats only |
| `network_speed_unit` | string | `"auto"` | `auto`, `kb`, `mb` | Dropped: network stats only |
| `network_speed_compact` | bool | `false` | | Dropped: network stats only |
| `network_speed_decimal_places` | int | `1` | 0 to 3 | Dropped: network stats only |
| `visualization` | string | `"gauge"` | `gauge`, `graph`, `none` | Dropped. §6.3: "each a glyph with an optional percentage", which is the reference's `none`. Note that the reference's **default** draws a gauge. |
| `show_cpu_cores` | bool | `false` | | Dropped with `visualization` |
| `show_value` | bool | `true` | | **Kept** as `widget.cpu.show_percentage` and `widget.ram.show_percentage`, default `true` (`CPU-01`, `RAM-01`; `src/core/config/schema.cpp:434-445`). The key name is Shelly's: Appendix A fixes the keys of `[NEW]` settings. Default matches the reference. |
| `label_show_units` | bool | `true` | | Dropped: the `%` is always shown, as the reference's default |
| `label_min_width` | int (`sysmon.mdx` says float) | `0` | 0 to 200 px, step 1 | Dropped as a setting: `DS-04` reserves the width automatically (point 5) |
| `show_glyph` | bool | `true` | | Dropped: always shown (`SYS-02`: "the glyph alone") |
| `glyph` | string | `""`: the stat's glyph | a glyph name | Dropped: fixed glyph (`DS-32`) |
| `custom_image`, `custom_image_colorize` | string, bool | `""`, `false` | | Dropped: not in §6.3 |
| `custom_label` | string | `""` | | Dropped: not in §6.3 (as in `bar.md`) |
| `glyph_position` | string | `"before"` | `before`, `after` | Dropped: not in §6.3; fixed `before` |
| `peek`, `peek_delay_ms` | bool, int | `false`, `100` | 0 to 2000 ms | Dropped (as in `network.md`) |
| `highlight_color` | colour role or hex | `"error"` | | Dropped as a setting; the tint itself is point 1 |

The keys every reference widget has (`type`, `enabled`, `scale`, `font_scale`, `font_family`, `font_weight`, `color`, `icon_color`, `anchor`, `interactive`, `show_tooltip`, `scroll_repeat`, `capsule*`, `actions`) are treated as in `clock.md`, "Keys every reference widget has": dropped, with `enabled` replaced by `visible` (`WGT-01`). CPU and RAM have no `font_weight` of their own (`WGT-02`: the bar's).

Validation: the reference rejects a widget with glyph, label, value and visualization all off (`def.cpp:287-293`). Shelly's glyph is always shown, so this cannot happen.

### Reference: the service, `[system.monitor]`

Defaults from `types.h:1485-1543` and `src/system/sysmon_threshold_profile.h:31-62`; keys from `src/config/schema/config_schema_system.cpp:49-88`; documented in `mon.mdx:8-17`, `119-174`. The schema attaches **no range**: poll values are clamped when used (`svc.cpp:116-124`), thresholds not at all. The reference's Settings GUI puts these under Services, groups "monitor", "monitor-polling", "monitor-thresholds" (`settings_registry_system.cpp:57-137`).

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `enabled` | bool | `true` | | Dropped. Shelly polls exactly while a CPU or RAM widget is shown (`NFR-02`); the widgets' `visible` flags take this key's role. |
| `cpu_temp_sensor_path` | string | `""` | a `temp*_input` path | Dropped: no temperature stat |
| `cpu_poll_seconds` | float | `2.0` | `0` disables; anything else clamped to 1 to 120 at use. GUI slider 0 to 120, step 1. | The **value** is kept as a fixed 2 s (`SYS-01`). Not a setting (point 2). |
| `memory_poll_seconds` | float | `2.0` | as above | As above: fixed 2 s |
| `gpu_poll_seconds` | float | `5.0` | as above | Dropped: no GPU stat |
| `network_poll_seconds` | float | `3.0` | as above | Dropped: no throughput stat (the Network widget is another feature) |
| `disk_poll_seconds` | float | `10.0` | as above | Dropped: no disk or swap stat |
| `cpu_usage_activity_threshold`, `cpu_usage_critical_threshold` | float | `50`, `90` (%) | GUI: one range slider 0 to 100, step 1, handles cannot cross. A critical value of `0` turns the tint off (`mon.mdx:155`). | Point 1 |
| `ram_pct_activity_threshold`, `ram_pct_critical_threshold` | float | `60`, `90` (%) | as above | Point 1 |
| `cpu_temp_*` (60/85), `cpu_freq_*` (2.5/4.5), `gpu_temp_*` (60/85), `gpu_usage_*` (50/95), `gpu_vram_*` (50/90), `swap_pct_*` (20/80), `disk_used_pct_*`, `disk_used_*`, `disk_free_pct_*`, `disk_free_*` (80/95 each), `net_rx_*`, `net_tx_*` (1/50 MB/s) | float | as listed | | Dropped: stats not in Shelly |

Shelly's own keys, from Appendix A and `src/core/config/schema.cpp`: `widget.cpu.visible` (`false`), `widget.cpu.show_percentage` (`true`), `widget.ram.visible` (`false`), `widget.ram.show_percentage` (`true`). Sub-pages "CPU" and "RAM", group "Display", label "Show percentage". Nothing else is added (`SCOPE-01`).

## Behaviour

### What each widget shows

| State | Reference (`sysmon`) | Shelly |
|---|---|---|
| Value known, value shown | Glyph, 4 px gap, `23%` (`sysmon.cpp:326`, `1144-1145`) | Glyph and `23 %` (point 3) |
| Value shown off | Glyph alone (`show_value = false`) | Glyph alone (`SYS-02`) |
| Before the first CPU sample | `0%`: the initial `SystemStats` is zero and is formatted like any other (`sysmon.cpp:1108-1114`) | Glyph and an empty, width-reserved slot (point 6) |
| `[system.monitor] enabled = false` | `--` (`sysmon.cpp:1109-1111`) | Not applicable |
| `/proc/stat` or `/proc/meminfo` unreadable | `0%` forever; the service still counts as running | Widget renders nothing (`WGT-03`; point 7) |
| A later read fails | The previous value stays | The previous value stays |
| A CPU window with no ticks, or counters that went backwards | The previous value stays (`stat.cpp:53-56`) | The same |
| Widget hidden (`visible = false`) | n/a (a widget either exists or not) | Nothing on the bar, and **no polling** for that metric (`NFR-02`) |

RAM shows `ram_pct`. The reference's `ram_used` stat (`6.2 GiB`) appears in Shelly only in the tooltip.

### Glyphs

| Widget | Reference name (`sysmon.cpp:1288-1317`) | Resolved through `lib/render/text/glyph_registry.cpp` | In Shelly's font, outline | Shelly |
|---|---|---|---|---|
| CPU | `cpu-usage` | `brand-speedtest` (`:69`) | yes | **`brand-speedtest`** |
| RAM | `memory` | `cpu` (`:72`) | yes | **`cpu`** |

(Changed on 2026-12-04, D285: Shelly now draws `cpu` for CPU, `memory` for RAM and `gpu` for GPU; see "After M9".)

So the reference draws a **speedometer for CPU and a chip for memory**. `DS-32` asks for the reference's choices; the widget editor already uses the same two (`src/settings/widget_editor.cpp:31-32`, D90). Neither is a `-filled` glyph. The reference's widget picker shows `sysmon` as `cpu-usage` (`widget_settings_registry.cpp:253`).

### Colour

- **Reference:** glyph, text and gauge share one colour, blended from the widget's foreground (`on_surface` by default) towards `highlight_color` (`error`) as the value rises (`sysmon.cpp:387-417`). Factor, with `a` the activity and `c` the critical threshold (`sysmon.cpp:82-104`):
  - `c ≤ 0` or value `≤ 0`: 0 (no tint); value `≤ a`: 0; value `≥ c`: 1;
  - otherwise `0.25 + 0.75 × (value − a) / (c − a)`: a visible jump to a quarter tint at the threshold, then a ramp.
  - The blend is HSV with the hue weighted by each end's chroma (`lib/render/core/color.cpp:170-191`).
  - CPU uses 50 and 90 %, RAM 60 and 90 % of the RAM percentage.
- **Shelly:** the bar's foreground (`BAR-04`), unless the tint is kept (point 1).

### Tooltip

- **Reference** (`sysmon.cpp:1264-1286`, `1220-1262`): a two-column table (key in `secondary`, value right-aligned, monospace; `bar.md` Tooltips). First row: this widget's stat and its value as on the bar (`CPU` / `23%`). Then every other stat that has a value at the moment, in the fixed order of `sysmon.cpp:118-123`: CPU Temp (only if some widget shows it), CPU Freq (always, from `/sys/devices/system/cpu/cpu*/cpufreq`), GPU rows (only if some widget shows a GPU stat), `RAM` / `6.2 GiB`, **a second** `RAM` / `40%` (both stats use the label "RAM"), Swap (if swap exists), Disk rows (only for paths a disk widget watches), Download, Upload. It is rebuilt on every widget update, so it refreshes every 2 s while open.
- **Shelly** (§6.3, fixed): one line, `CPU 23 %` and `RAM 6.2 of 15.5 GiB (40 %)`. Same text with the percentage on or off (`SYS-02`). Updated in place while it shows (`bar.md`, Tooltips).

### Gestures

| Gesture | Reference | Shelly |
|---|---|---|
| Left click | `panel-toggle control-center system` (`widget_gesture_defaults.cpp:81`, `117`) | None (`DS-44`); the control center is a non-goal |
| Middle click | `settings-open-widget`, every widget's default (`widget_gesture_defaults.cpp:14-18`) | None (`DS-44`) |
| Right click, scroll | None | None |

The reference shows a hand cursor because a button action is bound (`src/shell/bar/widget.cpp:423-426`). Shelly binds none: the hover tint applies as to every bar widget (`DS-40`), the cursor stays an arrow.

### Layout

| | Reference | Source |
|---|---|---|
| Order | Glyph, then value (`glyph_position = before`) | `sysmon.cpp:327-336` |
| Gap | 4 px, on horizontal **and** vertical bars (unlike the volume widget's 0 on a vertical bar, `bar.md`) | `sysmon.cpp:326`, `679`; `lib/ui/style.h:24` |
| Glyph | 16 px | `sysmon.cpp:259`; `style.h:34` |
| Text | 14 px; 13 px on a vertical bar. The `%` is kept on a vertical bar. | `sysmon.cpp:318`, `691`, `854`; `style.h:37-38` |
| Alignment | Right-aligned within `label_min_width` on a horizontal bar, centred on a vertical one | `sysmon.cpp:686-687` |
| Tabular figures | **No**: the label sets no `tnum` (the clock does) | `sysmon.cpp:315-324` |
| Reserved width | None by default (`label_min_width = 0`); `5%` and `100%` differ in width | `sysmon.h:68` |
| Vertical bar | Glyph above value, each centred | `sysmon.cpp:764-797` |

## Implementation notes for the port

### CPU usage

From `stat.cpp:24-75` and `svc.cpp:1326-1336`. Read only the **first line** of `/proc/stat`:

```
cpu  user nice system idle iowait irq softirq steal guest guest_nice
```

- The label must be exactly `cpu` (the aggregate row; never `cpu0`). `user nice system idle` are mandatory, else the line is rejected; `iowait irq softirq steal` are optional and count as 0 when missing (old kernels). `guest` and `guest_nice` are **not** read: the kernel already includes them in `user` and `nice` (`stat.h:18-21`). All counters are unsigned 64-bit, in USER_HZ ticks.
- Per sample:

```
idle  = idle + iowait
total = user + nice + system + idle + iowait + irq + softirq + steal
```

- Between the previous sample `p` and the current `c`:

```
if c.total <= p.total:  no value; keep the previous percentage   (empty window, suspend, reset)
dIdle = c.idle >= p.idle ? c.idle - p.idle : 0
cpu%  = clamp(100 * (1 - dIdle / (c.total - p.total)), 0, 100)       (doubles)
```

- `steal` counts as busy. An idle counter that goes backwards while the total rises reads as 100 % for that window (`tests/cpu_stat_test.cpp:82-84`); a reference quirk, copied.
- The current sample becomes the new `p` whenever it was read, even when it produced no value (`svc.cpp:1334-1336`).
- The window is whatever time passed between the two reads; it need not be exactly 2 s.

### RAM

From `svc.cpp:1606-1651`, `570-598`, `1399-1410`:

- Read `/proc/meminfo`, keys `MemTotal:` and `MemAvailable:`, values in kB (= KiB). The reference reads `key value unit` triples and stops after `SwapFree:`. That only works because every line before `SwapFree` has a unit; later lines (`HugePages_Total:`) do not. **Parse line by line instead.**
- Reject the reading when `MemTotal` is 0, `MemAvailable` is 0 or missing (kernels before 3.14), or `MemAvailable > MemTotal`. The previous value then stays.
- **ZFS ARC:** if `/proc/spl/kstat/zfs/arcstats` exists, take its `size` and `c_min` rows (columns: name, type, value in bytes). Evictable ARC = `(size − c_min) / 1024` kB when `size > c_min`, else 0. Missing file: 0. Then `available = min(available + arc, total)`. This counts the ZFS cache as available, like the page cache. Kept (`SYS-01`).
- Figures:

```
usedKb   = totalKb - availableKb
ram%     = 100.0 * usedKb / totalKb              (double, from kB)
usedMiB  = usedKb / 1024                         (integer division: truncates)
totalMiB = totalKb / 1024                        (integer division)
GiB text = std::format("{:.1f}", MiB / 1024.0)
```

- "Total" is `MemTotal`, the RAM the kernel can use, so a 16 GB machine reads about 15.5 GiB. That matches the requirement's example. "Used" is the same as `free` (procps-ng 4) prints.
- The reference formats GiB only through `formatBinaryMibAsGib` (`units.cpp:42-44`). For `ram_used` below 1024 MiB it prints `512 MiB` instead (`units.cpp:35-40`); Shelly's tooltip always uses GiB (`0.8 of 15.5 GiB`), as the requirement writes it.

### Formatting

| What | Reference | Shelly |
|---|---|---|
| Percentage on the bar | `std::format("{:.0F}%", v)`: no width, no padding, no space (`sysmon.cpp:1145`, `1188`) | `23 %` (point 3), from the same rounding |
| Rounding | `std::format` precision rounding: correctly rounded, an exact `.5` goes to the even digit (`12.5` → `12`, `99.5` → `100`). `F` differs from `f` only for inf and NaN. | Use `std::format("{:.0f}")`, not `std::lround` (which rounds `.5` up) |
| GiB | One decimal, `{:.1F}` (`units.cpp:42-50`) | `{:.1f}` |
| CPU tooltip | Table, see above | `CPU 23 %` |
| RAM tooltip | Table, see above | `RAM {used} of {total} GiB ({ram%} %)`, e.g. `RAM 6.2 of 15.5 GiB (40 %)` |

**Locale:** the reference sets `LC_NUMERIC` to `C` (`clock.md`, Locale). GTK sets the whole locale from the environment, so `printf`, `g_strdup_printf` or `Glib::ustring::format` would print `6,2` under `de_DE`. `std::format` without `L` is locale-independent: use it (the UI is English only, §1.4).

### Sampling: reference

- **One `std::thread`** samples every metric group on its own deadline (`svc.cpp:1262-1598`), waiting on a condition variable until the earliest deadline or a config change (`svc.cpp:1577-1596`). Next deadline = start of this sample + interval (`svc.cpp:1357`, `1408`), so it does not drift.
- **CPU every 2 s**, also reading `/proc/loadavg` and the `cpufreq` files of every CPU (`svc.cpp:1338-1364`); **memory every 2 s**; network every 3 s; disk and swap every 10 s; a 120-sample history ring for graphs every 2 s (the fastest interval, `svc.cpp:126-142`, `1558-1575`).
- **It never stops while `enabled = true`** (the default), whether or not any widget shows a stat. Only GPU, CPU temperature, per-core and disk reads are reference-counted by the widgets that show them (`sysmon.cpp:185-243`). Created at start-up, reconfigured on every config reload (`application_services.cpp:1134-1168`).
- **First sample:** the thread reads a CPU baseline as it starts, then samples at once (`svc.cpp:1267`, `1270`). The window is microseconds long, so it nearly always gives no value, and `0.0` is published as the first sample. The first real CPU value arrives after 2 s. Memory has no delta: its first value is immediate.
- **The widget** reads a copy of the latest stats under a mutex and schedules its own update 20 ms after the next expected sample (`sampledAt + 2 s + 20 ms`); before the first sample it retries every 250 ms, when late every 25 ms (`sysmon.cpp:70-72`, `905-916`). So the bar changes every 2 s.
- **What blocks the reference's main thread** (Shelly must not copy it, `NFR-01`):
  - `start()` calls `logDetectedSources()` on the caller's thread, the main loop: it reads `/proc/stat`, `/proc/meminfo`, `/proc/net/dev`, `/proc/loadavg` and probes CPU temperature sensors by scanning hwmon (`svc.cpp:1204-1260`). This happens at start-up and on every re-enable.
  - `stop()` joins the sampling thread on the main thread (`svc.cpp:1220-1230`), waiting for an in-flight sample to end; a GPU probe through NVML or ROCm SMI can take long. A config reload calls `applyConfig()`, which may stop the thread this way (`svc.cpp:1004-1029`).

### Sampling: Shelly

Proposed; the parts marked as points are open.

- **One service, a main-thread object** (`docs/ARCHITECTURE.md` §6, §8), shared by every CPU and RAM widget on every bar.
- **Watchers, like `TimeService::Watch`** (`src/services/time_service.hpp`): a widget holds a watch for CPU or RAM **only while `widget.<id>.visible` is true** (the widget subscribes to that key). The widget otherwise exists hidden (`src/ui/bar/widget_host.cpp:87`), so it must drop its watch itself. With no CPU watcher, `/proc/stat` is not read; with no RAM watcher, `/proc/meminfo` is not; with neither, there is **no timer at all** (`NFR-02`).
- **Interval 2 s** for both (`SYS-01`), never below 1 s (`NFR-02`). A whole-second GLib timeout (`Glib::signal_timeout().connect_seconds(…, 2)`) lets GLib group the wake-up with the clock's.
- **On the first watcher:** read at once. RAM has a value immediately; the CPU reading is only the baseline, and the first CPU percentage comes at the first tick (point 6).
- **After a pause** (all watchers gone, then one back): discard the old CPU baseline. A delta across the pause would average over minutes. The reference does the same for its per-core samples (`svc.cpp:1294-1299`).
- **Reads off the main loop** (point 8): each tick hands the reads of the needed files to a worker (`g_task_run_in_thread`) and gets the raw numbers back on the main context. At most one read in flight; a tick that finds one still running is skipped. When the last watcher goes, cancel and ignore a late result (a generation counter). The baseline, the delta, the formatting and the signals stay on the main thread.
- **Pure code in `core/`**, unit-tested from text without a display: parse the `cpu` line, the delta, parse `meminfo` and `arcstats` text, format the label and both tooltips. Port `cpu_stat.*` as it is and keep the MIT notice (`REF-21`); its test cases (`tests/cpu_stat_test.cpp`) carry over to Catch2.
- **Logging (`NFR-07`):** one domain for the service. A read failure is logged once, not every 2 s; log again only after it recovers and fails anew.
- **Suspend:** GLib timeouts run on the monotonic clock, which stops during suspend, and so do the `/proc/stat` counters. The first tick after resume computes a normal delta. Nothing to force.

### Bar and width

- **Tabular figures:** already on for the whole bar (`data/css/bar.css:18`).
- **Reserved width (`DS-04`, point 5):** the value never exceeds `100 %`. Reserve the width of that text, measured with the label's own font (family `DS-12`, bar size and weight), and right-align the value in it, as the reference aligns within `label_min_width`. Measure again when `bar.font_size`, `bar.font_weight` or the font family changes.
- The tooltip and the label are recomputed only when a new sample arrives, and a label is set only when its text changed.

## Dropped, and why

| Reference feature | Why |
|---|---|
| Fourteen of the sixteen stats (temperatures, frequency, GPU, `ram_used` on the bar, swap, disk, network throughput), and their keys `path`, `interface`, `network_speed_*`, `cpu_temp_sensor_path`, `gpu_poll_seconds`, `network_poll_seconds`, `disk_poll_seconds` | `WGT-01`: exactly a CPU and a RAM widget; §6.3 describes nothing else |
| Several `sysmon` instances (`type = "sysmon"`) | Each widget exists once (`WGT-01`) |
| `visualization` (gauge, graph), `show_cpu_cores`, the history ring, graph scrolling | §6.3: a glyph with an optional percentage |
| `label_show_units`, `label_min_width`, `show_glyph`, `glyph`, `custom_image*`, `custom_label`, `glyph_position`, `peek*` | `[NEW]` settings, specified in full by `CPU-01` and `RAM-01`; `DS-04` replaces `label_min_width` |
| `highlight_color` as a setting; 24 of the 28 threshold keys | Their stats are gone. The tint and the CPU and RAM thresholds: point 1 |
| `[system.monitor] enabled` | Polling follows widget visibility (`NFR-02`) |
| `cpu_poll_seconds`, `memory_poll_seconds` as settings | Point 2 |
| Sampling while nothing shows a stat; reading `/proc/loadavg`, `cpufreq` and `/proc/net/dev` without a consumer | `NFR-02` |
| The multi-row tooltip | §6.3 fixes the tooltip text |
| Left click to the control center's System tab | Control center is a non-goal (§1.3); `DS-44` has no CPU or RAM gesture |
| Middle click to the widget's settings | Not in `DS-44` |
| Desktop `sysmon` widget, lock-screen widgets, control center System tab | Desktop widgets and the control center are non-goals; Shelly's lock screen has no widgets (§6.6) |
| Plugin and script access to the stats (`noctalia.systemStats()`, `setGpuMonitoring`) | Plugins are a non-goal |
| `logDetectedSources()` on the main thread, `stop()` joining a thread | `NFR-01` |

## Edge cases to test

Unit tests (`core/`, text fixtures):

- `cpu  100 20 30 700 50 5 5 10`: idle 750, total 920. The label is pinned: a `cpu0` line is not the aggregate. A line with seven numbers (no `steal`) still parses (total 910). `intr …` is not a CPU line.
- Delta: 100 ticks with 25 idle → 75 %; all idle → 0 %; none idle → 100 %; equal totals → no value; totals going backwards → no value; idle going backwards with total rising → 100 %.
- `meminfo` with `MemAvailable` missing, 0, or larger than `MemTotal` → no value. Lines without a unit after `SwapFree` do not upset the parser.
- ZFS: `size` above `c_min` adds the difference; available is capped at total; no `arcstats` → no change.
- Formatting: `0.4` → `0 %`; `12.5` → `12 %`; `99.5` → `100 %`; `100` → `100 %`. `MemTotal` 16252948 kB, `MemAvailable` 9752948 kB → `RAM 6.2 of 15.5 GiB (40 %)`. Under `LC_ALL=de_DE.UTF-8`: still `6.2`.

In the shell:

- Both widgets hidden: no wake-up from the service at all (count timer callbacks, or `strace -e openat` shows no `/proc/stat`).
- CPU hidden, RAM shown: only `/proc/meminfo` is read. Then show CPU: a percentage within 2 s; RAM's value appears at once when it is shown.
- Hide and show CPU after a minute: the first value is a fresh 2 s figure, not a one-minute average.
- Percentage off: glyph only; the tooltip still shows and refreshes.
- `9 %` → `10 %` → `100 %`: neighbours in the lane do not move; also after changing the bar font size and the font family.
- Vertical bar, left and right: layout per point 4; nothing cut off at the default thickness.
- Two outputs: one timer serves both bars; both show the same value.
- Tooltip open while a sample arrives: text replaced in place.
- Suspend and resume: no 0 % or 100 % spike, no stall.
- `/proc` not mounted or unreadable (a minimal container or sandbox): the widgets render nothing (`WGT-03`), one log line, no crash (`NFR-04`).
- A sustained load: CPU at 100 % shows `100 %` without overflowing its slot.
- A ZFS machine: RAM matches `free`'s used plus the evictable ARC treated as available.

## Points to decide

Where the reference and the requirements pull apart, or the requirements leave a gap. Each has a proposal (`SCOPE-03`). **Only point 1 needs the owner's answer**; the porter can decide the others and record them in `docs/DECISIONS.md`.

| # | Requirement | Reference | Proposal | Who |
|---|---|---|---|---|
| 1 | §6.3 says nothing about colour. `DS-02`: accent colour signals state, never decoration. | Glyph and value tint towards `error` above a threshold: CPU from 50 % (a quarter tint at once), full at 90 %; RAM 60 % and 90 %. Thresholds are settings under `[system.monitor]`, the colour a per-widget setting. | **Keep the tint as fixed behaviour, with no settings:** the reference's thresholds and blend, towards the `error` token. It signals a state (a busy CPU, low memory), which `DS-02` allows, and it is the reference's look. The alternative is to drop it: a calmer bar, and §6.3 says only "a glyph with an optional percentage". Check contrast if kept: the bar colour is free (`BAR-04`), and `error` (#ED8296) is weak on a light bar. | **Owner** |
| 2 | `SYS-01`: "polling interval come from the reference". Settings for CPU and RAM are `[NEW]`, specified in full: only Show percentage. | `cpu_poll_seconds` and `memory_poll_seconds`, 2 s, adjustable 0 to 120 s under Services | Fixed 2 s, no setting. `SCOPE-01`; the `[NEW]` tag settles that `CPU-01` and `RAM-01` are the only settings. | Porter |
| 3 | §6.3 gives the tooltips (`CPU 23 %`); the bar's text is not given. | `23%` | `23 %` with a space, the same as the tooltip and `DESIGN.md`'s bar mock-up (`87 %`). | Porter |
| 4 | `BAR-12`: text on a vertical bar is handled per widget; `bar.md` point 12 leaves it to each parity file. | `sysmon` keeps `23%` at 13 px with a 4 px gap; the volume widget, model for Battery and Audio, drops the sign (`42`) with no gap. | One rule for the four percentage widgets (CPU, RAM, Battery, Audio): on a vertical bar the number alone, no sign, centred under the glyph; the tooltip carries the unit. `100 %` would not fit a narrow bar. | Porter |
| 5 | `DS-04`: tabular figures and the width of the widest value | No `tnum`, no reserved width (`label_min_width = 0`) | Tabular figures (already on the bar) and the width of `100 %`, right-aligned; see "Bar and width". Unlike the clock (D84, V3), the widest value is known. | Porter |
| 6 | Not stated: what shows before the first CPU value | `0%` for the first 2 s | Glyph and an empty slot of the reserved width; tooltip `CPU` alone until the first value, at most 2 s after polling starts. Not `0 %`, which reads as a real value. (A first tick after 1 s instead of 2 would also respect `NFR-02`.) | Porter |
| 7 | `WGT-03`: a widget whose service is unavailable renders nothing, and the widget editor shows "not available" | Shows `0%` forever when `/proc` cannot be read | Unavailable when the first read of its file fails: CPU on `/proc/stat`, RAM on `/proc/meminfo`. Tried again the next time polling starts. Settings runs in another process: it checks that the same file is readable to show the editor's hint (cheap, no service needed). | Porter |
| 8 | `NFR-01`: the main loop never blocks on I/O | Reads on its own thread; but its start-up probe and its thread join block the main thread | Reads on a worker per tick (`g_task_run_in_thread`), results on the main context. A procfs read never waits on a disk, but generating `/proc/stat` grows with the CPU and interrupt count, and `NFR-01` is worded without exceptions. | Porter |
| 9 | `NFR-02`: hidden widgets do not poll. A widget with the percentage off is still shown. | n/a | Keep polling while shown, whatever Show percentage says: the tooltip needs a current value, and with point 1 the glyph's colour does too. Polling only on hover would make the tooltip wait for a CPU delta. | Porter |

Settled by the requirements, no decision needed:

- RAM shows the percentage (`ram_pct`); the reference's default example (`sysmon.mdx:52-54`) uses `ram_used`.
- Polling stops when no CPU or RAM widget is shown, unlike the reference, which samples always (`NFR-02`).
- The tooltip is the one-line text of §6.3, not the reference's table.
- No gestures (`DS-44`); the hover tint applies (`DS-40`).
- Glyphs `brand-speedtest` and `cpu`, the reference's (`DS-32`, D90), odd as the pairing looks.

Differences inside the reference (`REF-03`, the source wins): `example.toml:278` says `cpu_poll_seconds` covers "CPU usage, CPU temperature, and load average", `mon.mdx:12` adds frequency; `sysmon.mdx:22` types `label_min_width` as float, the source as int (`sysmon.h:68`).

## After M9: the second values, the click and the GPU widget (2026-12-04)

Asked for by the owner; specified in §6.3 as `[NEW]`. **The reference checkout was not on the machine this was built on**, and the files this record lists as not read (`cpu_temp_sensor.*`, the GPU readers for NVML, ROCm SMI and `intel_gpu.*`) are still not read. Nothing below is ported; where it agrees with the reference, that is from the settings table above, which was written from the source in M3.

| Topic | Reference, as far as this record has it | Shelly |
|---|---|---|
| Which stat a widget shows | The `stat` setting, one of sixteen, per widget instance | Two per widget: CPU `cpu_usage` or `cpu_temp`, RAM `ram_pct` or `ram_used`, GPU `gpu_usage` or `gpu_temp`, chosen by `widget.<id>.value` and switched by a left click (`SYS-03`, D286). The reference's left click opens the control center's System tab instead ("Gestures" above) |
| Glyphs | `cpu-usage` → `brand-speedtest`, `memory` → `cpu` (the table under "Glyphs"); its GPU glyph was not looked up | `cpu`, `memory`, `gpu` (`SYS-07`, D285). `memory` here is Tabler's own glyph of that name, added to the font (D284), not the reference's alias for the chip |
| CPU temperature | `cpu_temp_sensor_path` overrides a sensor found by scanning hwmon (`svc.cpp:1204-1260`, read only as far as that it scans) | Chosen by chip name and label, no setting (`SYS-05`, D288) |
| Thresholds for the tint | `cpu_temp_*` 60 and 85, `gpu_temp_*` 60 and 85, `gpu_usage_*` 50 and 95, as settings | The same numbers, fixed (D290) |
| GPU polling | `gpu_poll_seconds`, 5 s by default | The monitor's 2 s; an idle discrete card that may power down every 30 s, and never while it is powered down (`GPU-12`, D295). What the reference does about sleeping cards is not known here |
| GPU readers | NVML, ROCm SMI, `intel_gpu.*` (not read) | NVML through `dlopen` (D294); AMD's `gpu_busy_percent` and hwmon; Intel's per-client engine time (D293) |
| Which card | Not known here | Discrete or integrated by setting, discrete by default (`GPU-03`, `GPU-10`, D292) |
| Tooltip | The table of every stat that has a value | One line with both values of the widget (`SYS-04`, `GPU-06`) |
| Temperature unit | Not known here | Celsius only (D287, Q78) |
| Disk | Four stats (`disk_used_pct`, `disk_used`, `disk_free_pct`, `disk_free`) of the mount in `path`, `"/"` by default; asked every `disk_poll_seconds`, 10 s; thresholds 80 and 95 for each. `disk_mounts.*` and the `statvfs` helper are not read, so how it counts "used" and which glyph it draws are not known here | One Disk widget for `/` alone, with the percentage or the amount in use (`DISK-01` to `DISK-10`, D298). Every 10 s; the tint from 80 %, full at 95 %. Counted as `df` counts (D299). Glyph `database` (D300) |

To do when a reference checkout is at hand again: read `cpu_temp_sensor.*` and the GPU readers and compare the sensor order, the Intel usage source and the handling of a powered-down card with D288, D293 and D295; read the disk `statvfs` helper and the glyph registry and compare how "used" is counted and which glyph the disk stats get with D299 and D300. Differences found then go here and, where Shelly should change, to the owner.

Amendments to the sections above:

- "Dropped, and why": of the fourteen dropped stats, `cpu_temp`, `ram_used` (on the bar), `gpu_usage`, `gpu_temp`, `disk_used_pct` and `disk_used` are now shown, built anew; the key `path` stays dropped, the Disk widget being for `/` only. `gpu_vram`, `gpu_vram_used`, frequency, swap, the two free-space stats and network stay dropped.
- "Settled by the requirements": "No gestures" no longer holds: `DS-44` now gives the three widgets a left click. The glyph pair is replaced as above.
- `/proc/stat` and `/proc/meminfo` handling, the 2 s interval, the worker thread and polling only while a widget is shown are unchanged and now also carry the temperature and GPU reads.
