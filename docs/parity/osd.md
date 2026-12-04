# Parity: OSD

Parity record for the on-screen display (`REF-10`): the `[osd]` and `[osd.kinds]` keys, the OSD surface, and what triggers each kept kind (`OSD-01` to `OSD-04`, `MON-04`). Reference version: Noctalia **5.5.0** (D31). The notification feature, whose Do Not Disturb flag is one of the kinds, is in `notifications.md`.

## Source

Read from the local checkout `../noctalia-main` on 2026-11-18 by a helper, and summarised with line citations; the schema and the Settings registry were also read directly. Short names:

| Short name | File |
|---|---|
| `ov.cpp`, `ov.h` | `src/shell/osd/osd_overlay.cpp`, `.h` |
| `ao.cpp` | `src/shell/osd/audio_osd.cpp`, `.h` |
| `bo.cpp` | `src/shell/osd/brightness_osd.cpp`, `.h` |
| `lk.cpp` | `src/shell/osd/lock_keys_osd.cpp`, `.h`; `src/system/lock_keys_service.cpp` |
| `ai.h` | `src/app/application_internal.h` (content of the simple kinds) |
| `events.cpp` | `src/app/application_events.cpp` (Bluetooth, power profile origins) |
| `schema.cpp` | `src/config/schema/config_schema_notifications.cpp` (`osdSchema`, `osdKindsSchema`) |
| `types.h` | `src/config/config_types.h:858-897` |
| `reg.cpp` | `src/shell/settings/settings_registry_notifications.cpp:17-237` |
| `shell.mdx` | `docs/user/configuration/shell.mdx`, OSD section |

## Settings

### `[osd]`

| Key | Type | Default | Range | Effect | Shelly |
|---|---|---|---|---|---|
| `enabled` | bool | `true` | | Master switch; off shows nothing and drops the surfaces | Kept (`REF-11`; `OSD-01` does not name it). In Settings the other rows show only while it is on, as in the reference |
| `position` | string | `top_center` | `top_right`, `top_left`, `top_center`, `bottom_right`, `bottom_left`, `bottom_center`, `center_right`, `center_left`, `center` | Where a horizontal OSD sits. `example.toml` writes `top_right`; the code's default wins (`REF-03`) | Kept as a choice |
| `position_vertical` | string | `top_center` | same | Where a vertical OSD sits | Kept |
| `orientation` | string | `horizontal` | `horizontal`, `vertical` | Vertical applies only to OSDs with a level bar; text OSDs stay horizontal | Kept |
| `hide_delay_ms` | int | `1400` | 250 to 10000, step 50 | Time shown after the last change, read at each show | Kept |
| `scale` | float | `1.0` | 0.5 to 2.5, step 0.05 | Multiplies every size | Kept (no `ui_scale` in Shelly) |
| `background_opacity` | float | `0.97` | 0 to 1 | Alpha of the card fill (`surface`) | Kept |
| `border` | bool | `true` | | | Kept |
| `border_color` | colour spec | `outline_variant` | role or hex | | Kept, as `[notification]` (`notifications.md`, point 24) |
| `border_width` | float | `1.0` | 0 to 6, step 0.5 | × scale | Kept |
| `follow_focused_output` | bool | `false` | | Shows on the focused output, chosen when nothing is showing; overrides `monitors` | Kept |
| `offset_x` | int | `20` | ≥ 0 (Settings 0 to 200) | Card distance from the side edge (left and right positions) | Kept, 0 to 200 |
| `offset_y` | int | `8` | ≥ 0 (Settings 0 to 200) | Margin from the top or bottom edge (top and bottom positions) | Kept, 0 to 200 |
| `monitors` | string list | `[]` | selectors | As `[notification] monitors`; none connected means all | Kept |

### `[osd.kinds]` (all bool, default `true`)

| Key | Shelly |
|---|---|
| `volume` | Kept: master of both audio sides |
| `volume_output`, `volume_input` | Kept: each needs `volume` too; shown in Settings only while `volume` is on, as in the reference |
| `brightness`, `bluetooth`, `power_profile`, `dnd`, `lock_keys` | Kept (`OSD-02`) |
| `nightlight` | Kept (`OSD-02`); its trigger and its Settings row came with night light in M8 (D231) |
| `wifi`, `caffeine`, `keyboard_layout`, `media`, `media_volume`, `privacy`, `keyboard_backlight`, `custom` | **Dropped** (`OSD-03`) |

### Settings page (`REF-12`, `reg.cpp:17-237`)

OSD page, two groups in the reference's order: **General** (`enabled`, `orientation`, `position`, `position_vertical`, `hide_delay_ms`, `scale`, `offset_x`, `offset_y`, `background_opacity`, `border`, `border_color`, `border_width`, `follow_focused_output`, `monitors` while `follow_focused_output` is off) and **Kinds** (`volume`, `volume_output`, `volume_input`, `brightness`, `bluetooth`, `power_profile`, `nightlight`, `dnd`, `lock_keys`). Labels and descriptions from `en.json` (`settings.schema.shell.osd-*`).

## Surface

- One layer surface per output that qualifies (`monitors`, or the focused one with `follow_focused_output`), namespace `noctalia-osd` (Shelly `shelly-osd`), layer `overlay`, keyboard none, **empty input region** (clicks pass through), exclusive zone 0 (`center`: −1, so bars do not push it). Created when an OSD shows, destroyed once hidden on every output (`ov.cpp:577-663, 1016-1024`). Hotplug adds a surface to a visible OSD and removes it with its output.
- Anchors: `top_left` T+L, `top_center` T, `top_right` T+R, `bottom_*` alike with B, `center_left` L, `center_right` R, `center` none (centred). `offset_y` is the top or bottom margin of top and bottom positions; `offset_x` the card's distance from a side edge; neither applies to `center`.
- All outputs show the same content at once.

## Content

Card at scale 1: horizontal 252 × 46 (row of glyph 20, level bar 6 high and flexible, value 14 bold right-aligned and as wide as "100%"); text OSDs: glyph and text centred, the text ellipsized; vertical 66 × 252 (glyph, vertical bar, value). Fill `surface` at `background_opacity`, border, radius 12. Accent (glyph and bar fill): `error` when over the limit, else `on_surface_variant` when inactive, else `primary`; the value text `error`, `on_surface_variant` or `on_surface` likewise. The bar track is `surface_container`.

| Kind | Glyph | Text | Bar | Inactive |
|---|---|---|---|---|
| Output volume | `volume-off` when muted or 0 %, `volume-2` below 0.4, else `volume`; on headphones `headset-off` and `headset` (Shelly's `AUD-05`, D305) | "45%" | level, full above 100 % (text and accent in `error`) | muted |
| Output device changed | as volume at 100 % (or muted) | the device's name | none | muted |
| Input volume | `microphone-off` when muted or 0 %, else `microphone` | "45%" | level | muted |
| Input device changed | as input | the device's name | none | muted |
| Brightness | `brightness-down-filled` below 0.4, else `brightness-up-filled` | "45%" | level | never |
| Bluetooth | `bluetooth` / `bluetooth-off` | "Bluetooth On" / "Bluetooth Off" | none | off |
| Power profile | `gauge` performance, `leaf` power saver, `scale` balanced (and unknown) | "Performance", "Power Saver", "Balanced", or the raw name | none | never |
| Night light | `moon-stars` forced, `moon-off` off, `moon` on | "Always On", "Night Light Off", "Running" / "Scheduled" | none | off |
| DND | `bell-off` on, `bell` off | "DND On" / "DND Off" | none | off |
| Lock keys | `keyboard` | "Caps Lock On", "Num Lock Off", … | none | off |

## Showing and hiding (`ov.cpp:348-372, 978-1029`)

- One content for all kinds: the newest show replaces whatever is shown; no queue.
- A show while hidden reveals over 200 ms (clip growing from the anchored side, content fading in from 15 %); while revealing the reveal continues; while shown the content changes in place. Every show restarts the hold timer of `hide_delay_ms`; when it ends the OSD hides over 200 ms.
- A change of position, orientation, bar or no bar rebuilds the surfaces.

## Triggers

- **Audio** (`ao.cpp:147-231`): nothing until PipeWire is connected, then nothing for 2 s while the first state settles. On each change, the first that applies: the default output changed → its name; output level (moved by more than 0.003) or mute changed → output OSD; the default input changed → its name; input level or mute changed → input OSD. Input OSDs are held back for 500 ms after an output OSD and 400 ms after the output device changed. A default output that disappears shows nothing. Shelly's own writes also show at once ("preview"), and their echo then shows nothing new.
- **Brightness** (`bo.cpp`): a per-display rounded-percent snapshot; an OSD when some display's percent changes (the last such display if several); a new display is taken silently. The reference's scheduled brightness is not in Shelly.
- **Bluetooth** (`events.cpp:172-189`): adapter power only, after a first baseline. Changes from outside and from the widget's right click show it; the panel's switch does not (point 3).
- **Power profile** (`events.cpp:191-212`): the active profile, after a baseline; changes from outside and from IPC show it; the popup's control does not (point 3).
- **Night light**: every explicit toggle (`gamma_service.cpp:93-145`), not schedule transitions. In Shelly the toggles are the config's `enabled` and `force` (D231; `nightlight.md`, point 5).
- **DND**: only the IPC and the widget's right click; not the panel's button (point 3).
- **Lock keys** (`lk.cpp`, `lock_keys_service.cpp`): sysfs LEDs `/sys/class/leds/*::capslock|numlock|scrolllock/brightness`, polled every 200 ms while the kind is on; a key is on when any matching LED is lit; the first read is a baseline; several changes at once show one, Caps before Num before Scroll; both on and off show (point 4).

## Points to decide

| # | Point | Reference | Proposal |
|---|---|---|---|
| 1 | Look | Its sizes: card 252 × 46, glyph 20, bar 6, value 14 bold | `DESIGN.md`: a Panel, radius 16, glyph 24 (`icon-size-large`), progress bar 4 px, value in body size, semibold, tabular figures, reserving the width of "100 %"; padding 12. Horizontal 256 × 48, vertical 64 × 256; × `scale`. Percentages read "45 %" with a space (D125) |
| 2 | Motion | Clip growing from the anchored side, 200 ms | As toasts: fade and 8 px slide from the anchored side over `--shelly-motion-popup`, and out the same way |
| 3 | Who triggers | Bluetooth, power profile and DND changed from the shell's own panels show nothing | `OSD-04`: an OSD for every change, whoever made it, panels included. Audio and brightness already behave so in the reference |
| 4 | Lock-key polling | sysfs LEDs every 200 ms | `NFR-02` allows no polling faster than once a second. The LEDs are read once a second, on a worker, only while `osd.enabled` and `lock_keys` are on, so the OSD can trail the key by up to a second. Asked as a question; reading keyboard events (evdev) would be immediate but needs the `input` group and sees every key press, so it is not proposed |
| 5 | Filled glyphs | `brightness-down-filled`, `brightness-up-filled` | `DS-32` allows outline glyphs only: `brightness-down`, `brightness-up` |
| 6 | Positions | Unknown strings act as `top_right` | Validated as a choice; an unknown one is reported and replaced by the default (D21) |
| 7 | `center` | Margins computed from the output size | Layer-shell centring: no anchors, exclusive zone −1 |
| 8 | Device-name OSD | Shows the new default device's name | Kept |
| 9 | While locked | Hidden by the compositor (inferred) | `LOCK-24` (M7) suppresses OSDs while locked |

## Dropped, and why

| What | Why |
|---|---|
| Kinds `wifi`, `caffeine`, `keyboard_layout`, `media`, `media_volume`, `privacy`, `keyboard_backlight`, `custom` | `OSD-03` |
| The EasyEffects profile OSD | No EasyEffects in Shelly (`OSD-03`'s reasoning) |
| `osd-*`, `volume-osd`, `brightness-osd` IPC and the runtime enable override | `IPC-01`, `SCOPE-01` |
| The volume click sound | No sounds (`notifications.md`, point 6) |
| Blur region | Compositor rules on the `shelly-osd` namespace do this (`ARCH-25`) |

## Edge cases to test

- `wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%+` from a terminal: the OSD shows the new level; `set-mute toggle`: the muted glyph and dim colours; above 100 % in pavucontrol: error colour, full bar.
- `wpctl set-default <id>`: the device name.
- Scroll on the Audio widget: one OSD that follows each notch, hidden 1.4 s after the last.
- Brightness written to sysfs by another program; scroll on the Battery widget.
- `bluetoothctl power off`; `powerprofilesctl set performance`; DND from the widget's right click and from the panel.
- Caps Lock with the kind on: OSD within a second; with it off, no polling.
- `osd.enabled = false`: nothing, and no surfaces.
- Two outputs: both show; `follow_focused_output`: only the focused one, which stays while shown.
- Position `center`, `bottom_left`, vertical orientation (a level OSD vertical, a text OSD horizontal).

## Notes for the port

- Keep the triggering rules pure and tested in `core/` (thresholds, settle and hold-back windows, baselines, which kind wins), fed by the services' signals with an injected clock.
- The surface is click-through: set an empty input region on the `GdkSurface`.
- Lock-key LED discovery and reads run on a `SerialWorker` (`NFR-01`).
- Keep the MIT notice on ported code (`REF-21`).

## Resolved in M5

| Point | Decision |
|---|---|
| 1, 2, 5 to 8 | D174 |
| 3, 4 | D175; asked as Q41, Q40 |
| 9 | Left for M7 (`LOCK-24`) |
