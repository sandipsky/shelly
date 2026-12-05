# Parity: Audio widget, Output/Input popup and audio service

Parity record for `AUD-01` to `AUD-04` (`REF-10`), with the Audio row of `DS-44`, `NFR-01` and `NFR-04`. The widget's settings are `[NEW]`; the service is ported from the reference (`AUD-04`). The volume OSD (`OSD-02`, `OSD-04`) is noted only; it gets its own parity file with M5. Reference version: Noctalia **5.5.0** (D31).

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0) on 2026-11-17. Paths are relative to it.

| File | Read | What it holds |
|---|---|---|
| `src/pipewire/pipewire_service.h`, `.cpp` | in full (2674 lines; the privacy, camera, link, client and program-stream parts read but not recorded here) | The audio service: libpipewire connection, registry, nodes, devices, routes, `default` metadata, state, writes, reconnect, IPC |
| `src/pipewire/wireplumber_mixer.h`, `.cpp` | in full | Device volume and mute through WirePlumber's `mixer-api`; default selection through `default-nodes-api` |
| `src/pipewire/pipewire_context.h`, `pipewire_poll_source.h`, `pipewire_error.h`, `.cpp` | in full | `module.rt = false`; poll-loop glue; error classification |
| `src/pipewire/audio_glyphs.h`, `.cpp` | in full | Glyph per level and mute |
| `src/pipewire/audio_media_class.h`, `.cpp` | in full | Which node classes are tracked |
| `src/pipewire/audio_route_selection.h`, `.cpp` | in full | Active route of a node or card |
| `src/shell/bar/widgets/volume_widget.h`, `.cpp` | in full | Bar widget |
| `src/shell/bar/widgets/volume_widget_definition.h`, `.cpp` | in full | Its settings |
| `src/shell/bar/widget_gesture_defaults.cpp` | in full | Click and scroll actions |
| `src/shell/bar/widget_factory.cpp` | 342 to 347 | Widget creation |
| `src/shell/control_center/tabs/audio_tab.h` | in full | Control center Audio tab |
| `src/shell/control_center/tabs/audio_tab.cpp` | **in part**: 1 to 56, 730 to 850, 1395 to 1480, 1649 to 2121, 2350 to 2566 | Output and Input cards, slider throttling, empty states. **Not read:** 56 to 730, 850 to 1395, 2121 to 2350 (application volumes, app identity matching, EasyEffects) |
| `src/shell/osd/audio_osd.h`, `.cpp` | in full | What triggers the volume OSD (note only) |
| `src/app/application_services.cpp` 1585 to 1595, `application_poll_sources.cpp` 50 to 60 and 100 to 110, `application_ui.cpp` 1150 to 1175, `application_ipc.cpp` 545 to 590 | in part | How service, mixer, OSD and IPC are wired |
| `src/config/config_types.h` 1553 to 1569; `src/config/schema/config_schema_system.cpp` 20 to 34; `src/config/schema/ranges.h` (`kUnitRange`, `kSpectrumFrameRateRange`) | in part | `[audio]` keys, defaults, ranges |
| `src/shell/settings/settings_registry_services.cpp` 160 to 200; `widget_settings_registry.cpp:259` | in part | How the reference's Settings shows `[audio]` and the widget |
| `lib/render/text/glyph_registry.cpp` | aliases (25 to 110), `contains`/`lookup` (228 to 265) | Glyph aliases |
| `tests/audio_glyphs_test.cpp`, `audio_media_class_test.cpp`, `audio_route_selection_test.cpp`, `pipewire_error_test.cpp` | in full; `pipewire_route_cache_test.cpp` in part | Behaviour the reference pins |
| `docs/user/services/audio.mdx`, `docs/user/bar/widgets/volume.mdx` | in full | User documentation |
| `example.toml` | 229 to 257 (`[osd]`), 324 to 334 (`[audio]`), 628 to 629 | Examples |
| `assets/translations/en.json` | `bar.widgets.volume.*`, `control-center.audio.*` | Strings |
| `meson.build:84`, `PACKAGING.md:161`, `CONTRIBUTING.md:37` | lines | Dependencies: `libpipewire-0.3`, `wireplumber-0.5` |

**Outside the reference:** WirePlumber's `modules/module-mixer-api.c` (GitHub mirror, `master`, 2026-11-17, read through a summary) for what `get-volume` and `set-volume` do internally. Verify against the installed 0.5 release when porting.

**Not read** (not on the volume path): `pipewire_spectrum.*`, `pipewire_spectrum_poll_source.h`, `sound_player.*`, `privacy_*`, `src/system/v4l2_camera.*`, `src/system/easyeffects_service.*`, `osd_overlay.cpp`, `src/ipc/ipc_arg_parse.*`.

## Settings

### Reference: the `volume` widget (`[widget.volume]`)

Defaults are the `VolumeWidget::Options` initialisers (`volume_widget.h:24-38`); keys from `volume_widget_definition.cpp:94-173`; `volume.mdx:10-24`.

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `device` | string | `"output"` | `output`, `input` | Dropped: Shelly's widget is the output only ("a speaker glyph", §6.3); the input is a popup row (`AUD-03`), and there is one Audio widget (`WGT-01`) |
| `show_glyph` | bool | `true` | — | Dropped: not in §6.3; the glyph is always shown |
| `glyph` | string | `""` | glyph name | Dropped: not in §6.3 |
| `mute_glyph` | string | `""` | glyph name | Dropped: not in §6.3 |
| `effects_profile_glyphs` | table | `{}` | profile → glyph | Dropped: EasyEffects is not in the requirements |
| `custom_image`, `custom_image_colorize` | string, bool | `""`, `false` | — | Dropped: not in §6.3 |
| `show_label` | bool | `true` | — | **Kept** as `widget.audio.show_percentage` (`AUD-01`), default **off** (`[ASSUMED]`, §11 row 6) |
| `glyph_position` | string | `"before"` | `before`, `after` | Dropped: not in `AUD-01` (as in `network.md`) |
| `peek`, `peek_delay_ms` | bool, int | `false`, `100` | delay 0 to 2000 | Dropped: Shelly has no peek |
| `mute_color` | colour | `error` role | role or hex | Dropped as a setting; its default effect is kept (point 9) |
| `hide_when_inactive` | bool | `false` | input only | Dropped: needs the input widget and the privacy signal (§1.3 privacy indicator) |
| Common widget keys (`font_weight`, `scale`, `capsule`, `actions`, …) | | | | As in `clock.md`; Shelly keeps only `widget.audio.visible` (`WGT-01`) |

Validation in the reference: `show_glyph` and `show_label` cannot both be false (`volume_widget_definition.cpp:167-172`). Not applicable in Shelly.

### Reference: `[audio]`

`config_types.h:1553-1569`, `config_schema_system.cpp:20-34`, `audio.mdx:12-32`.

| Key | Type | Default | Range | Meaning | Shelly |
|---|---|---|---|---|---|
| `enable_overdrive` | bool | `false` | — | Ceiling 1.5 instead of 1.0 for sliders and volume commands (`maxAudioVolume`) | Dropped: `AUD-02` caps at 100 %. Shelly behaves as `false` everywhere |
| `colorize_icons` | bool | `false` | — | Tint application icons in the control center mixer | Dropped: per-application streams are not in `AUD-03`; control center is a non-goal |
| `enable_sounds` | bool | `true` (`example.toml:327` writes `false`) | — | Master switch for shell sounds | Dropped: the reference's sounds are not ported. Shelly's own event sounds (§6.11, since 2026-11-30) have one file setting per event and none of these keys |
| `enable_volume_sounds`, `enable_notification_sounds`, `enable_power_sounds`, `enable_screenshot_sounds` | bool | `true` | — | Per-event sounds | Dropped with `enable_sounds` |
| `sound_volume` | float | `0.5` | 0.0 to 1.0, step 0.01 | Sound level | Dropped with `enable_sounds` |
| `sound_theme` | string | `"freedesktop"` | installed theme | Sound theme | Dropped with `enable_sounds` |
| `spectrum_frame_rate` | int | `60` | 30 to 240 | Visualizer rate | Dropped: audio visualizer is a non-goal (§1.3) |

`[osd.kinds]` `volume`, `volume_output`, `volume_input` (all `true`, `example.toml:245-247`) belong to the OSD parity file (`OSD-02`).

Shelly's only audio key stays `widget.audio.show_percentage` (plus `visible`). Nothing is added (`SCOPE-01`).

## Behaviour

### Bar widget

**Glyph** (`audio_glyphs.cpp:12-23`, pinned by `tests/audio_glyphs_test.cpp`). `v` is the default sink's perceptual volume (see "Volume scale"), `pct = round(max(0, v) × 100)`.

| State, in this order | Reference name | Font name (`glyph_registry.cpp`) |
|---|---|---|
| Muted, or `pct == 0` (so `v < 0.005`) | `volume-mute` | `volume-off` |
| `v < 0.4` (raw value, not `pct`) | `volume-low` | `volume-2` |
| otherwise | `volume-high` | `volume` |

Shelly adds a headset while the output is headphones, wired or Bluetooth: `headset`, or `headset-off` in the first row's state (`AUD-05`, D304, D305). The reference has no such rule.

Input, used in the popup: muted or `pct == 0` → `microphone-mute` = `microphone-off`; else `microphone`. All four font names exist in `tabler.ttf` and are outline glyphs; none is `-filled`. (`volume-3` is the crossed speaker; the reference does not use it.)

**Colour.** Muted: glyph and label in `mute_color`, default the `error` role (`volume_widget.cpp:139`, `148`). Otherwise the widget foreground.

**Label** (`show_label`, Shelly `show_percentage`). Horizontal bar: `"{pct}%"` at body size. Vertical bar: `"{pct}"` without the sign, at caption size (`volume_widget.cpp:145-147`). Shown also while muted, in the mute colour.

**No default sink** (`volume_widget.cpp:97-99`, `168-170`): volume 0, not muted, so `volume-mute` glyph and "0%"; no tooltip. The reference never hides the output widget.

**Tooltip** (`volume_widget.cpp:152-171`), rows: "Volume" `{pct}%` ("Mic" for an input widget); "Device" the device label, middle-ellipsised; "Effects" the EasyEffects profile when one is active. The tooltip does not mention mute.

**Gestures** (`widget_gesture_defaults.cpp:84-89`; actions run through the IPC handlers, `pipewire_service.cpp:2519-2674`):

| Gesture | Reference (output widget) | Shelly (`DS-44`) |
|---|---|---|
| Left click | `panel-toggle control-center audio` | Toggle the audio popup (`AUD-03`) |
| Right click | `volume-mute` (toggle mute) | Toggle mute of the default output (D266) |
| Middle click | open the widget's settings | — |
| Scroll up / down | `volume-up` / `volume-down` | Volume up / down (`AUD-02`) |

### Scroll step and cap

`volume-up` without an argument (`pipewire_service.cpp:2546-2566`, `2217-2240`, `2413-2422`):

```cpp
constexpr float kVolumeStepDefault = 0.05F;                   // 5 % of the perceptual scale
constexpr auto kVolumeHoldWindow = 800ms, kVolumeHoldMinIpcInterval = 50ms;
// gesture: 1 = sink up, 2 = sink down (3, 4 = mic)
float relativeAdjustTarget(int gesture, float step, float dir, float current, float max) {
  held = same gesture && now - lastAt <= 800ms;
  if (held && now - lastAt < 50ms) return target;             // event swallowed
  gesture = g; lastAt = now;
  target = clamp((held ? target : current) + dir * step, 0, max);   // max = 1.0, or 1.5 with overdrive
  return target;
}
setVolume(clamp(target, 0, 1.5)) → setNodeVolume(defaultSink) + emitVolumePreview (OSD)
```

- No default sink: nothing happens ("error: no default output").
- The step is not snapped to multiples of 5: 53 % goes to 58 %.
- The bar turns wheel and touchpad input into steps first (`bar.md`, `DS-43`, D113); each step is one `volume-up`. `scroll_repeat = auto` runs volume actions on every step.
- A level above the cap (set by another program, e.g. 130 %) is clamped by **either** direction to 100 % (point 3).

### Popup (reference: control center Audio tab, Output and Input cards)

`audio_tab.cpp:1671-1833` (card), `1851-1906` (the two cards), `1961-2072` (sync), `2486-2566` (writes). Shelly's popup has the two cards too, as Cards from `ui/components` (D308). Each card, top to bottom:

1. Title "Output" / "Input", bold, title size.
2. Device label, caption size, one line, **middle** ellipsis, full name as tooltip: `audioDeviceLabel()` of the default sink / source; with none, "No output device selected" / "No input device selected".
3. A `more-vertical` (`dots-vertical`) button opening the device picker; disabled when there are no devices. **Dropped** (below).
4. A row: slider 0 to 1.0 (1.5 with overdrive), step 0.01, growing; a bold right-aligned value label `"{:.0f}%"` whose minimum width is that of `"888%"` measured in the label's font; a mute button.
5. An EasyEffects profile row. **Dropped.**

| Item | Behaviour |
|---|---|
| Slider position | The live level, clamped to the slider's maximum. Not moved while dragging. Re-synced when the level moves by ≥ 0.005 or the thumb is ≥ 0.01 away from it. |
| Value label | The live level, **not** clamped: 130 % shows "130%" with the thumb at the end. While dragging, the dragged value. |
| Dragging | Each value change queues the value; writes go out at most every **16 ms** (`kVolumeCommitInterval`) while dragging, with a trailing timer so the last value lands; drag end and closing the panel flush at once (`force`). Each write is `setSinkVolume(id, v)` / `setSourceVolume(id, v)` plus a volume preview (OSD). |
| Mute button | Glyph shows the **state**: output `volume-high` (`volume`) when unmuted, `volume-mute` (`volume-off`) when muted; input `microphone` / `microphone-mute` (`microphone-off`). Variant Default, or Destructive while muted. Click: `setSinkMuted(id, !muted)` / `setSourceMuted`. No tooltip in the reference. |
| No default device | Slider and mute button disabled, label "No … device selected", value "0%". |
| PipeWire unavailable | A lost connection only empties the state, so the cards look like "no default device". The strings "Audio unavailable" / "PipeWire is not active." are used only when the service object does not exist at all, and only in the device lists (`audio_tab.cpp:2367-2391`). |

### Device name

At registration: `node.description`, else `node.nick`, else `node.name` (`pipewire_service.cpp:1274-1281`). Later `info` events replace the description only with a non-empty `node.description` (`1465-1468`). Displayed: `audioDeviceLabel(n) = description.empty() ? name : description` (`1197`). The card or device description (`device.description`) is not used.

## Implementation notes for the port

### Architecture in one paragraph

The reference opens **two PipeWire connections**, both on its own single-threaded poll loop, **no worker thread**:

1. **libpipewire native API** (`PipeWireService`): `pw_loop` + `pw_context` + `pw_core`, registry, bound `Node`, `Device` and `Metadata "default"` proxies. It tracks the graph, the defaults, routes and mute state, and writes nothing for device volume.
2. **WirePlumber** (`WirePlumberMixer`, libwireplumber 0.5): a private `WpCore` that loads the client-side modules `libwireplumber-module-mixer-api` and `libwireplumber-module-default-nodes-api` into the shell's process (as `wpctl` does). **All device volume reads and writes and all device mute writes go through `mixer-api`.** `default-nodes-api` only sets the default device (the picker, dropped in Shelly).

No command-line tool is run. Both are needed in Shelly as well; only the loop glue changes (below).

### Objects and keys

| Object | How | Used for |
|---|---|---|
| Context properties | `{"module.rt": "false"}` on both `pw_context_new` and `wp_core_new` (`pipewire_context.h`) | Keeps `libpipewire-module-rt` from rewriting `RLIMIT_RTTIME` from the realtime portal; a portal reporting 0 gets the shell **SIGKILLed**. Keep. |
| Registry global `PipeWire:Interface:Node` | `media.class`, normalised: `Audio/Sink/Virtual` → `Audio/Sink`, `Audio/Source/Virtual` → `Audio/Source`; anything ending `/Internal` is ignored (`audio_media_class.cpp`) | Shelly needs `Audio/Sink` and `Audio/Source` only |
| Node global props read | `object.serial`, `node.name`, `node.description`, `node.nick`, `device.id`, `card.profile.device` (often absent here) | Identity, default matching, route binding |
| Node proxy | `pw_registry_bind(…, PW_VERSION_NODE, …)`, `pw_node_add_listener` (`info`, `param`), `pw_node_subscribe_params({SPA_PARAM_Props, SPA_PARAM_Route}, 2)` | |
| Node `info` | Props as above (here `card.profile.device` arrives); when `change_mask & PW_NODE_CHANGE_MASK_PARAMS`: clear the node's routes, then `pw_node_enum_params(proxy, 0, id, 0, UINT32_MAX, nullptr)` for each **readable** `Props` and `Route` param | |
| Registry global `PipeWire:Interface:Device` | bind `PW_VERSION_DEVICE`, listener (`info`, `param`), `pw_device_subscribe_params({SPA_PARAM_Route}, 1)`; on `info` with `PW_DEVICE_CHANGE_MASK_PARAMS`: clear routes, `pw_device_enum_params(…, SPA_PARAM_Route, …)` if readable | Card route mute |
| Registry global `PipeWire:Interface:Metadata` with `metadata.name == "default"` | bind `PW_VERSION_METADATA`, `pw_metadata_add_listener` (`property`), then `pw_core_sync(core, PW_ID_CORE, 0)` | Default sink and source |
| Metadata keys | `default.audio.sink`, `default.audio.source` (the **effective** defaults, not `default.configured.*`) | |
| Client, Link globals; `Stream/*` nodes; `target.object` metadata | tracked by the reference | **Not needed in Shelly** (program streams, privacy) |

### Default sink and source

```cpp
// metadata property(subject, key, type, value)
if (key == "default.audio.sink" || key == "default.audio.source") {
  if (value == nullptr) return;                 // a cleared default keeps the last name
  name = extractDefaultMetadataNodeName(value); // {"name":"alsa_output.pci-…"} or a bare node.name
  if (!name.empty() && name != current) { current = name; enumParamsOfDeviceNodes(); rebuild(); }
}
// rebuild(): sink.isDefault = (node.name == defaultSinkName); same for sources
```

`extractDefaultMetadataNodeName` (`pipewire_service.cpp:194-237`): find `"name"`, skip `:` and blanks, take the quoted string; otherwise trim whitespace and one pair of quotes and accept the rest unless it starts with `{` or `[`. A name that matches no node (device unplugged) leaves no default; the same name reappearing is default again.

### Volume scale and formulas

- **Perceptual ("cubic") scale everywhere in the UI.** `v ∈ [0, 1.5]`; PipeWire's linear `channelVolumes` = `v³`; `v = cbrt(linear)`.
- `mixer-api` is switched to cubic right after activation: `g_object_set(mixer, "scale", 1 /* SCALE_CUBIC */, nullptr)`. Its default is linear.
- **Read** (`mixer-api` `get-volume`): `volume = cbrt(channelVolumes[0])` (first channel, not an average; falls back to the scalar `volume` prop with no channels), plus `mute`. The reference clamps to `[0, 1.5]` (`onMixerVolumeChanged`, `1835`).
- **Write** (`set-volume` with `{"volume": d}`): `mixer-api` cubes the value and writes it to **every** channel, so a left/right balance is lost (as with `wpctl set-volume`). It writes the **device `Route` param** (with `save: true`) when the node's `device.id` and `card.profile.device` match an active route of the card, otherwise the node's `Props`. `mute` goes to the same place.
- **Percentage:** `pct = round(max(0, v) × 100)` (`std::round`, half away from zero) in the bar, OSD and glyph test. The popup uses `std::format("{:.0f}%")` instead (point 12).
- An optimistic local update is applied on write when `|v_new − v_old| ≥ 0.0001` (`kVolumeChangeEpsilon`).

### Device volume and mute: the read path

Device nodes (`Audio/Sink`, `Audio/Source`) **ignore** volume and mute from `SPA_PARAM_Props` and from the props dictionary (`pipewire_service.cpp:1585-1588`, `1322-1323`). They start at `volume = 1.0`, `swMute = false` and are set only by the mixer:

```cpp
// WirePlumberMixer: on activation, after flushing queued writes
connect(mixer, "changed", [](GObject*, guint id) { pushVolume(id); });
sweep: for every node in its own WpObjectManager whose media.class starts "Audio/Sink" or "Audio/Source": pushVolume(id)
pushVolume(id): GVariant* v; g_signal_emit_by_name(mixer, "get-volume", id, &v);
                g_variant_lookup(v, "volume", "d", &vol); g_variant_lookup(v, "mute", "b", &mute);
                → PipeWireService::onMixerVolumeChanged(id, vol, mute)
// onMixerVolumeChanged: ignore unknown ids and non-device nodes; volume = clamp(vol, 0, 1.5);
//                       swMute = mute; recomputeEffectiveMute(); rebuild() if anything changed
```

**Effective mute** (`recomputeEffectiveMute`, `2089-2121`):

```text
muted = swMute                                       // mixer-api mute
     || nodeRoute.muted                              // active route among the node's own Route params
     || deviceRoute.muted                            // active route of the card (device.id) for this node
     || (Audio/Source && no node route && monitorMute)
```

Active route (`audio_route_selection.cpp`): among routes with `index ≥ 0`, `direction` matching (`Audio/Sink` ↔ `SPA_DIRECTION_OUTPUT` (1), `Audio/Source` ↔ `SPA_DIRECTION_INPUT` (0); careful: INPUT is 0), `available != SPA_PARAM_AVAILABILITY_no`, and for card routes `route.device == card.profile.device` (any when the node has none, `-1`). Prefer `available == yes`, then the higher `priority`.

**Route param parsing** (node and device alike, `1595-1625`, `1758-1794`):

```cpp
spa_pod_parse_object(param, SPA_TYPE_OBJECT_ParamRoute, nullptr,
    SPA_PARAM_ROUTE_index, SPA_POD_Int(&index), SPA_PARAM_ROUTE_direction, SPA_POD_Id(&direction),
    SPA_PARAM_ROUTE_device, SPA_POD_Int(&device), SPA_PARAM_ROUTE_priority, SPA_POD_Int(&priority),
    SPA_PARAM_ROUTE_props, SPA_POD_Pod(&props));             // all required: a route lacking one is skipped
available = SPA_PARAM_ROUTE_available (Id, optional, default unknown);
muted = SPA_PROP_mute (Bool) inside props;
upsert by index (device params fall back to the enum index when index < 0)
```

`monitorMute`: for an `Audio/Source` without a node route, `SPA_PROP_monitorMute` (Bool) from its `Props` param (`1648-1659`). Route-less virtual sources (EasyEffects, null-audio-sink) capture from monitor ports, which ignore `SPA_PROP_mute`.

### Device volume and mute: the write path

```cpp
setVolume(v):       sink = defaultSink(); if (!sink) return;
                    v = clamp(v, 0, 1.5);   // callers clamp to 1.0 first in Shelly
                    if (|sink.volume - v| >= 0.0001) { mixer.setVolume(id, v); local.volume = v; rebuild(); }
                    emitVolumePreview(output, id, v)
setMuted(m) / setSinkMuted(id, m) / setSourceMuted(id, m):
                    mixer.setMuted(id, m);
                    if (Audio/Source without route)          // also stop capture at the monitor port
                      pw_node_set_param(proxy, SPA_PARAM_Props, 0,
                        spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props,
                                                   SPA_PROP_monitorMute, SPA_POD_Bool(m)));
                    local.swMute = m; recompute; if effective mute flipped: preview + rebuild()
mixer.setVolume(id, v): builder a{sv} {"volume": <double v>}; g_signal_emit_by_name(mixer, "set-volume", id, variant, &ok)
mixer.setMuted(id, m):  same with {"mute": <bool m>}
```

- Writes made before `mixer-api` is active (about 1 s after start) are queued per node id, latest value wins, flushed on activation (`wireplumber_mixer.cpp:293-301`, `419-433`).
- There is **no write guard for device nodes**: the mixer's echo of an older write can briefly overwrite a newer optimistic value. The scroll's gesture accumulator hides that for scrolling.
- The reference's raw `Props`/`Route` mute fallback (`2306-2364`) runs only when no mixer object exists; in production one always exists. Shelly need not port it.
- The `Props` `channelVolumes` writer (`2187-2207`) is for program streams only. Not needed.

### Order of events

1. Start: `pw_init`; `pw_loop_new`; `pw_context_new(loop, {module.rt=false})`; `pw_loop_enter(loop)` once for the loop's lifetime; `connectRemote()`.
2. `connectRemote`: `pw_context_connect(context, nullptr, 0)` (null: daemon absent → schedule reconnect); core listener (`info`, `done`, `error`); `pw_core_get_registry`; registry listener; `seq = pw_core_sync(core, PW_ID_CORE, 0)`; drain `pw_loop_iterate(loop, 0)` until it returns ≤ 0.
3. Registry `global` events: devices, nodes, the `default` metadata are bound as they come. Each new device node sets "enumerate params later".
4. `core.done(PW_ID_CORE, seq)`: enumerate `Props` and `Route` of every device node; mark connected (`hasConnected`), emit change. Metadata properties may arrive after this (a second, untracked sync follows the metadata bind), so the default can be unknown for a moment.
5. Separately: `WpCore` connects, loads both modules asynchronously, activates them (about 1 s); then sets the cubic scale, connects `changed`, flushes queued writes, sweeps all device nodes. A 5 s watchdog only logs if they are not ready.
6. From then on, every PipeWire event updates the model and calls `rebuildState()`, which builds sorted `sinks` and `sources`, compares with the last state, and emits one change only if different.

### Threading and the GLib main loop

The reference has its own `poll()` loop. Both connections are dispatched on the **main thread**: `pw_loop_get_fd(loop)` (an epoll fd, constant across reconnects) is added to the poll set and drained with `pw_loop_iterate(loop, 0)`; the `WpCore` runs on a private `GMainContext` that the reference pumps by hand with `g_main_context_prepare/query/check/dispatch` (`wireplumber_mixer.cpp:505-555`), with `g_main_context_push_thread_default` around setup and dispatch so GTasks complete on it, and a 4 ms floor on a 0 timeout to stop spinning (`571-577`). `docs/ARCHITECTURE.md` §8 ("PipeWire: its own loop … marshalled to the main loop") does not match this (point 2).

For Shelly:

| Reference | Shelly |
|---|---|
| `PipeWirePollSource` (fd + `dispatch()`) | `g_unix_fd_add(pw_loop_get_fd(loop), G_IO_IN, cb)` for the loop's lifetime; `cb` drains `while (pw_loop_iterate(loop, 0) > 0 && !lossPending)`, treats a negative result other than `-EINTR` as connection loss, then runs the post-dispatch steps (loss handling, deferred param enumeration). |
| Private `GMainContext` + hand-pumped bridge + 4 ms floor | `wp_core_new(nullptr /* default context */, nullptr, props)`: `WpCore` attaches its sources to GTK's own main context. No bridge, no `push_thread_default`, no `g_main_context_wakeup`. |
| `pollTimeoutMs()` deadlines for reconnect | `g_timeout_add` |
| Camera `std::async` scan | Dropped (privacy) |

State lives on the main thread; no locks.

**What blocks:** `pw_context_new` reads `client.conf` and `dlopen`s modules synchronously (once); `pw_context_connect` and `wp_core_connect` are synchronous local socket connects; `wp_core_load_component` loads a shared object. All are short, but run them after the bar is on screen (`NFR-03`). Everything else is event-driven; nothing polls (`NFR-01`, `NFR-02`).

### Reconnect

| | libpipewire connection | WirePlumber connection |
|---|---|---|
| Loss detected by | `core.error` with `id == PW_ID_CORE && res == -EPIPE`, or `pw_loop_iterate` < 0 (≠ `-EINTR`) | `WpCore` signal `disconnected` |
| Other errors | `-ENOENT`, `-ESTALE`: stale object, debug log; anything else: warning (`pipewire_error.cpp`) | load or activation failure: warning, no retry until the next disconnect |
| On loss | Destroy every proxy and listener, clear defaults, `rebuildState()` (emits the empty state), schedule reconnect | Cancel the `GCancellable`, drop plugins, object manager and core, **discard queued writes**, schedule reconnect |
| Backoff | 250 ms, doubling, max 5 s; reset to 250 ms after a successful `pw_context_connect` | 250 ms, doubling, max 5 s; reset after `startSession` |
| Stale callbacks | n/a | async completions compare their source with the current core/plugin and are ignored if different |

Node ids are recycled: per-id state must be dropped on `global_remove`. The `default` metadata's removal is not handled by the reference (its proxy stays until the next disconnect); a new `default` metadata global is simply bound again.

### Dependencies

`libpipewire-0.3` and `wireplumber-0.5` (0.4 is not enough, `PACKAGING.md:161`); headers `pipewire/*.h`, `spa/param/{props,route}.h`, `spa/pod/{builder,parser,iter}.h`, `wp/wp.h`. Runtime: the WirePlumber **module files** (`libwireplumber-module-mixer-api.so`) must be installed; `mixer-api` runs inside the shell on its own PipeWire connection, not in the WirePlumber daemon, but the `default` metadata is maintained by the session manager. Ported files keep the MIT notice (`REF-21`).

### Testability

Split as the compositor backends: a pure model (node and device tables, route selection, effective mute, default-name extraction, the scroll target, glyph and percentage) fed with plain structs and unit-tested (`TEST-01`); a thin driver for libpipewire and `WpCore`. The reference does the same in `tests/pipewire_route_cache_test.cpp`, calling `onNodeInfo`, `onDeviceParam` and `onMixerVolumeChanged` on a service with fake proxies and no daemon.

### Volume OSD (note only, M5)

Two triggers (`application_ui.cpp:1150-1175`, `audio_osd.cpp`):

1. **Preview** from the service on every volume write (`setVolume`, `setSinkVolume`, popup drag) and when a mute write flips the default device's effective mute: shown at once with the requested value.
2. **State diff** on every service change: ignored for 2 s after the first connection; output shown when the default sink's volume moves by more than 0.003 or its mute changes; a changed default sink shows its **name**; input changes are suppressed for 500 ms after an output OSD (400 ms after a sink change). This is what gives `OSD-04` (hardware keys bound to `wpctl`, other programs).

The OSD shows `pct` and the same glyph rule. Its click sound is dropped with `[audio]` sounds.

## Dropped, and why

| Reference feature | Why |
|---|---|
| Device pickers (`more-vertical` menu, label folding, `setDefaultSink`/`Source`, `default-nodes-api`, device lists, route availability filtering) | `AUD-03` shows the default device only. Default devices are changed elsewhere (pavucontrol, `wpctl`). |
| Application volumes (program streams, per-stream routing via `target.object`, app icon and desktop entry matching, MPRIS) | Not in `AUD-03`; control center is a non-goal |
| EasyEffects profiles (row, `effects_profile_glyphs`, tooltip row) | Not in the requirements |
| Privacy tracking (links, clients, camera V4L2 scan, `hide_when_inactive`) | Privacy indicator is a non-goal (§1.3) |
| Spectrum (`PipeWireSpectrum`), `spectrum_frame_rate` | Audio visualizer is a non-goal |
| Sound player and every sound key | Not ported. §6.11's sounds are Shelly's own: a PipeWire stream per WAV file (`services/sound_player.*`, D278) |
| Overdrive (`enable_overdrive`, 150 % ceiling) | `AUD-02` caps at 100 % |
| Middle click settings | `DS-44` (right click mute is kept, D266) |
| IPC `volume-set`, `volume-up`, `volume-down`, `volume-mute`, `mic-*`, `volume-osd`, `mic-volume-osd` | Not in `IPC-01` (`SCOPE-01`) |
| Input-device bar widget | One Audio widget (`WGT-01`) |
| Widget appearance keys (`glyph`, `mute_glyph`, `custom_image*`, `glyph_position`, `peek*`, `mute_color`) | Not in `AUD-01` |

## Edge cases to test

- PipeWire not running at start: no crash; widget hidden; it appears within the backoff after `pipewire` starts.
- `systemctl --user restart pipewire pipewire-pulse wireplumber` with the popup open: no crash, clean under ASan; the UI hides or disables and comes back with the right level and name.
- Only WirePlumber restarted: the PipeWire connections survive; defaults follow once the new `default` metadata appears.
- `mixer-api` module missing: no crash; behaviour per point 7; one log line (`NFR-07`).
- Start-up: no frame shows 100 % before the mixer has reported (point 8).
- No sinks at all (headless); no sources: the Output or Input row disabled with its text.
- Default sink changed by `wpctl set-default` or pavucontrol: widget, tooltip and popup follow; OSD (M5) shows the name.
- USB headset that is the default unplugged and plugged back: no default meanwhile, then default again.
- `pactl set-sink-volume @DEFAULT_SINK@ 130%`: label and popup show 130 %, thumb at the end; scroll per point 3.
- Unbalanced channels (left 50 %, right 100 %): level shows the first channel; a scroll or drag sets both equal.
- Mute and unmute from a hardware key, from pavucontrol, from the popup: glyph, colour and button agree; a port (route) mute shows as muted.
- Route-less virtual source (EasyEffects) muted from the popup: capture stops (`monitorMute`).
- Fast wheel: every notch counts (`DS-43`, point 4); a touchpad swipe gives a few steps, not twenty.
- Drag the Output level fast: about 60 writes a second at most, the last value lands, closing the popup mid-drag still writes it.
- Glyph boundaries: 0.004 → `volume-off`, 0.006 → `volume-2`, 0.399 → `volume-2` with "40%", 0.4 → `volume`.
- A device without `node.description`: `node.nick`, then `node.name`.
- Vertical bar with "Show percentage" on: number without "%".

## Points where the reference and the requirements part, or leave a gap

Proposals; the one marked ★ needs the owner's answer, the others are recorded as decisions when the feature is built and are cheap to reverse.

1. ★ **WirePlumber as a dependency.** §3.1 says "PipeWire, as in the reference" and §8 lists PipeWire only; the reference also needs `wireplumber-0.5` for every device volume and mute write and read. `SCOPE-01` forbids unlisted dependencies, while §8 asks to adjust the list to what the ported code needs. **Proposed:** add `wireplumber-0.5` (`mixer-api` only; `default-nodes-api` is not needed without the picker) and record it under Dependencies. The alternative, writing the card `Route` param and node `Props` directly from libpipewire, re-implements `mixer-api` and is what the reference moved away from because it left pavucontrol out of step.
2. **Threading.** `docs/ARCHITECTURE.md` §8 assumes a PipeWire thread with state marshalled to the main loop. The reference has no such thread. **Proposed:** no thread; the `pw_loop` fd is a GLib fd source and `WpCore` uses the default main context (table above). Correct `ARCHITECTURE.md` §8.
3. **Scroll above 100 %.** With overdrive off, the reference clamps every scroll target to 1.0, so a scroll **up** at 130 % lowers the volume to 100 %. `AUD-02` only says "capped at 100 %". **Proposed:** a scroll up never lowers the level (nothing happens at or above 100 %); a scroll down goes to `clamp(v − 0.05, 0, 1.0)`.
4. **The 50 ms floor.** `relativeAdjustTarget` swallows a same-direction event less than 50 ms after the last one (made for held media keys). Wheel notches can come faster, against `DS-43` and D113. **Proposed:** keep the 800 ms gesture accumulator (it hides mixer echoes), drop the 50 ms floor.
5. **Right click.** The reference mutes; `DS-44` says "—" and calls itself complete, unlike Network and Bluetooth where it says "As reference". **Proposed:** nothing on right click; mute is in the popup.
6. **Tooltip.** The reference shows "Volume" and "Device" rows and never "Muted"; §6.3 asks for "output device and level, or Muted", and `DS-41` prefers one line. **Proposed:** one line, `"{device} · {pct}%"`, or `"{device} · Muted"` while muted; the device name cut in the middle; with no default sink, "No output device".
7. **Unavailable states (`WGT-03`, `NFR-04`).** The reference never hides the widget: without PipeWire or a default sink it shows a muted glyph and 0 %. **Proposed:** the service is *available* when the PipeWire connection has finished its first sync **and** `mixer-api` is active. Unavailable → the widget renders nothing, its editor row says "not available", an open popup closes, scroll does nothing. Available but no default sink → widget shown with `volume-off`, no percentage, tooltip "No output device"; the popup opens with the Output row disabled. `mixer-api` not active 5 s after connecting → treated as unavailable, logged once.
8. **Start-up value and a race.** Device nodes start at 1.0 until the mixer reports, so the reference can show 100 % for about a second. And a mixer `changed` for a node the libpipewire side has not registered yet is dropped, leaving 1.0 until the next change. **Proposed:** a device node's volume is "unknown" until the mixer has reported it (the widget waits, point 7); when the libpipewire side registers a device node while the mixer is active, ask `get-volume` for it at once. This replaces the reference's sweep through its own object manager.
9. **Mute colour.** `mute_color` is dropped as a setting (`AUD-01`). **Proposed:** keep its default effect: glyph and percentage in the `error` token while muted.
10. **Popup range.** **Proposed:** the level runs 0 to 100 % (overdrive dropped); a level above 100 % set elsewhere is shown as it is, with the thumb at the end, as in the reference.
11. **Mute button tooltip.** Icon-only controls need a tooltip and an accessible name (`DS-41`, `NFR-06`); the reference has neither. **Proposed:** "Mute" / "Unmute" by state, with "output" or "input" in the accessible name. The level is keyboard-operable: arrows 1 %, Page Up/Down 5 %.
12. **Rounding.** The popup label uses `std::format("{:.0f}")` (ties to even) while the bar, OSD and glyph use `std::round`. **Proposed:** `std::round` everywhere, so bar and popup never disagree.
13. **Drag write rate.** The reference writes at most every 16 ms; Shelly's config sliders use 100 ms (D91), but this is a PipeWire write, not a config write. **Proposed:** 16 ms, last value always written.
14. **Balance.** Every volume write sets all channels equal (inherited from `mixer-api`, as `wpctl`). **Proposed:** accept, as the reference does; noted for the owner.
15. **Vertical bar.** **Proposed:** as the reference, the percentage without "%" at the vertical label size (`bar.md` row 12 leaves it to the widget).
16. **OSD before M5.** `AUD-02` asks for the volume OSD on scroll; the OSD arrives in M5, the widget in M3. **Proposed:** the service emits the reference's "preview" signal from M3; the OSD connects to it in M5. Until then scrolling changes the level without an OSD.
