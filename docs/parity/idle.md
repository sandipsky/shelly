# Parity: idle and power

Parity record for §6.9 Power (`PWR-01` to `PWR-24`, `REF-10`). The feature is `[NEW]`: its settings and behaviour are specified in full by the requirements. One part is a port: "Idle detection uses `ext-idle-notify-v1` and respects idle inhibitors, both Wayland inhibitors and `org.freedesktop.ScreenSaver` D-Bus inhibits. Port the reference's idle service for this" (`PWR-10 [REF]`). §2.5 maps Power to the reference's `[idle]`, "mechanics only; the settings model is Shelly's own". Game controllers (`PWR-20` to `PWR-24`) have no counterpart in the reference. Reference version: Noctalia **5.5.0** (D31).

## Files read

Read from `../noctalia-main` on 2026-11-19.

| Short name | File | Lines | Why |
|---|---|---|---|
| `im.cpp`, `im.h` | `src/idle/idle_manager.cpp`, `.h` | in full | The idle service: notifications, ScreenSaver inhibits, lock state |
| `ss.cpp` | `src/dbus/idle/screensaver_service.cpp`, `.h` | in full | `org.freedesktop.ScreenSaver` and logind's idle block |
| `ii.cpp` | `src/idle/idle_inhibitor.cpp` | in full | Shelly's own inhibitor: caffeine (dropped) |
| `go.cpp` | `src/idle/idle_grace_overlay.cpp`, `.h` | skimmed | The pre-action fade (dropped) |
| `ipc.cpp` | `src/app/application_ipc.cpp` | 752 to 799 | `setOutputPower`, `runIdleAction` |
| `out-*.cpp` | `src/compositors/{hyprland,niri,mango,ext_workspace}/*_output_backend.cpp` | `setOutputPower` | Screens on and off per compositor |
| `types` | `src/config/config_types.h` 327 to 384, `config_types.cpp` 230 to 260 | | `[idle]` keys and action kinds |
| `schema` | `src/config/schema/config_schema_system.cpp` | 290 to 360 | `[idle]` schema |
| `idle.mdx` | `docs/user/services/idle.mdx` | in full | User documentation |

## The reference's settings, and what Shelly keeps

| Key | Type | Default | Shelly |
|---|---|---|---|
| `[idle] behavior_order` | string list | | Dropped: Shelly has two fixed actions (§2.5: "the settings model is Shelly's own") |
| `[idle] pre_action_fade_seconds` | float, 0 to 120 | `2.0` | Dropped: a full-screen dim before the action is not in §6.9; `PWR-17`'s 2 s after screen-off plays that part (point 9) |
| `[idle.behavior.<name>]` `enabled`, `timeout`, `action`, `command`, `resume_command`, `lock_before_suspend`, `locked_timeout` | | built-in `lock`, `screen-off`, `suspend` behaviours, disabled | Replaced by `[power.battery]` and `[power.plugged_in]` `screen_off_after` and `suspend_after` (Appendix A, `PWR-01` to `PWR-04`); commands are a non-goal (hooks, §1.3); a lock timeout of its own is excluded by the owner (§11, row 19); `locked_timeout` contradicts `PWR-16`; `lock_before_suspend` is `[lockscreen]`'s (`PWR-12`) |

Shelly's keys are in the schema since M0; the Power page shows them from M8.

| Key | Type | Default | Values | Requirement |
|---|---|---|---|---|
| `power.battery.screen_off_after` | int, seconds | `300` | 0 (Never), 60, 120, 180, 300, 600, 900, 1200, 1800, 2700, 3600, 7200 | `PWR-01` |
| `power.battery.suspend_after` | int, seconds | `900` | same | `PWR-02` |
| `power.plugged_in.screen_off_after` | int, seconds | `600` | same | `PWR-03` |
| `power.plugged_in.suspend_after` | int, seconds | `0` | same | `PWR-04` |

## Behaviour of the reference (`im.cpp`, `ss.cpp`)

1. **One `ext_idle_notification_v1` per behaviour**, made with `get_idle_notification(timeout, seat)` on the shell's seat (`im.cpp:236-266`). `idled` runs the action; `resumed` runs the resume action (screen-off's is "screens on", `types:242-247`). A notification counts from the moment it is made. Wayland idle inhibitors are honoured by the compositor itself: `get_idle_notification` (unlike version 2's `get_input_idle_notification`) does not fire while one is active.
2. **A heartbeat notification of 1 s** tracks how long the session has been idle, for a live status in the reference's UI (`im.cpp:200-223`, `503-525`). Nothing in Shelly shows that status.
3. **ScreenSaver inhibits** (`im.cpp:77-134`): while at least one is held, `idled` is ignored and left idled; the notification cannot fire again before activity. A release counts only after it has lasted 1 s (browsers renew their inhibit by dropping and taking it again, gaps of 370 to 660 ms); then every waiting notification is made again, so its countdown starts at the release. Notifications whose action already ran are kept, so their `resumed` still comes.
4. **The ScreenSaver service** (`ss.cpp`) owns `org.freedesktop.ScreenSaver` on the session bus at `/org/freedesktop/ScreenSaver` and `/ScreenSaver`: `Inhibit(application_name, reason_for_inhibit) → cookie`, `UnInhibit(cookie)`, signal `ActiveChanged(b)`. Each inhibit is remembered with its sender; a sender that leaves the bus loses its inhibits (`NameOwnerChanged`). An unknown cookie is logged and ignored. If another program owns the name, the service stays off, with a warning.
5. **logind's idle block** (`ss.cpp:170-221`): `BlockInhibited` on `org.freedesktop.login1.Manager` containing `idle` (`systemd-inhibit --what=idle`) counts as one more inhibit; it is read again from logind on each `PropertiesChanged`, not taken from the signal.
6. **Locked session** (`im.cpp:136-150`): a behaviour switches to `locked_timeout` while locked; unlocking makes every notification anew, running the resume action of those that had fired (so screens come back on).
7. **Actions** (`ipc.cpp:775-799`): `Lock` does nothing when the lock screen is off; `ScreenOff` and `ScreenOn` go through the compositor; `Suspend` is logind's; `LockAndSuspend` locks, waits for the lock to show, then suspends (`docs/parity/session.md`, point 1). Locking does not count as activity (`idle.mdx`).
8. **Screens on and off** (`out-*.cpp`): Hyprland `dispatch dpms off|on` (`hl.dsp.dpms({ action = "disable"|"enable" })` with a Lua config); niri `{"Action":{"PowerOffMonitors":{}}}` and `PowerOnMonitors`; Mango `dispatch sleep_monitor,<connector>` and `wakeup_monitor,<connector>` for every connector it has ever seen; anything else runs `wlr-randr --off|--on`. Before turning screens off the reference asks the lock screen to paint a last frame (`ipc.cpp:752-771`).
9. **The pre-action fade** (`go.cpp`, `im.cpp:352-475`): a full-screen overlay fades in over `pre_action_fade_seconds` before the action; activity during it cancels the action.

## Points to decide

| # | Point | Reference | Proposal |
|---|---|---|---|
| 1 | Which notifications | One per behaviour | **One per distinct timeout of both power sources**, all made at the same moment: the screen-off and suspend values of Plugged in, and of On battery when the machine has a battery (`PWR-14`). At most four. An `idled` is acted on only when its timeout is the current source's for that action. When the power source changes, the other pair's notifications have counted from the same moment, so the new timeouts take effect "measured against the time already spent idle" (`PWR-13`) with the compositor's own timing and its inhibitors. No heartbeat (point 2): it would wake the shell after every second-long pause in typing (`NFR-02`). |
| 2 | An action that already ran when the source changes | — | It stays done until the next activity: screens that are off stay off when the charger is plugged in. |
| 3 | Screens on and off | Per compositor; `wlr-randr` elsewhere | The reference's commands for Hyprland, niri and Mango, through each backend's IPC (`ARCH-11`). **Elsewhere `wlr-output-power-management-v1`** on GDK's connection (`ARCH-12`, `ARCH-21`; the reference has no such path, see `REFERENCE.md`); without it the screen-off rows are disabled with the reason (`SET-15`) and the action, with its lock, does not happen. `wlr-randr --off` disables outputs (the layout changes), which is not "screen off": not used. Screens come back on at the next activity (`PWR-11`) through the same path, also on niri, which wakes its monitors by itself. |
| 4 | Lock after screen-off (`PWR-17`) | A separate `lock` behaviour | 2 s after Shelly turns the screens off, it locks, without a transition (screens are off, `LOCK-07`). Activity in between (keyboard, pointer, or a controller) turns them on and cancels the lock. Nothing locks when the lock screen is off or unavailable (`LOCK-20`), or when screen-off is Never; nothing new when already locked. The 2 s are one constant, `idle::kLockAfterScreenOffMs`. |
| 5 | Suspend (`PWR-12`) | `LockAndSuspend` | The session service's Suspend: with `[lockscreen] enabled` and `lock_before_suspend`, lock first (without a transition while screens are off) and suspend once the lock shows; otherwise a plain suspend (D214). |
| 6 | Locked (`PWR-16`) | `locked_timeout` | Nothing changes when the session locks or unlocks: the same timeouts apply. |
| 7 | ScreenSaver and logind inhibits | Point 3 to 5 | Ported as they are, including the 1 s release debounce, both object paths, `ActiveChanged` (sent when the lock screen locks and unlocks; `docs/parity/lockscreen.md`, row "ScreenSaver ActiveChanged"), the sender tracking and logind's `BlockInhibited`. The name is queued for when another owner (hypridle, a desktop's power manager) has it, as the notification daemon does. |
| 8 | Wayland inhibitors | Honoured by `get_idle_notification` | The same: nothing to do in Shelly. |
| 9 | Pre-action fade | Point 9 | Dropped (`SCOPE-01`): §6.9 does not ask for it; `PWR-17`'s 2-second window is where activity cancels. |
| 10 | Waking from sleep | Notifications stay idled until activity | After `PrepareForSleep(false)` the screens come on if Shelly had turned them off, and every notification is made anew, so a machine woken without input (an RTC alarm, a lid without a key press) suspends again after the timeout instead of staying awake. |
| 11 | Settings changes | Every behaviour made anew | The same: a changed timeout restarts every countdown; screens Shelly turned off come back on. |
| 12 | Game controllers (`PWR-20` to `PWR-24`) | None | A gamepad service on libudev and libevdev (§3.1): joystick-class event nodes (`ID_INPUT_JOYSTICK=1`, `/dev/input/event*`), hot-plugged ones from a udev monitor; accelerometer nodes (`ID_INPUT_ACCELEROMETER=1` or `INPUT_PROP_ACCELEROMETER`) skipped. Buttons count; an analogue axis counts once it moves more than its dead zone from where it was last counted, the dead zone being 10 % of its range or the driver's `flat` if larger; hats (a range of 2 or less) count on any change. Read on the main loop without blocking; after counting input it reads that device again 1 s later, so play costs at most one wake-up per second per controller. A node that cannot be opened (permissions) is logged once and the feature carries on without it (`PWR-24`). It runs only while some timeout is set. |
| 13 | Combining the sources (`PWR-23`) | — | As written: on `idled` for timeout T, if the controller was used less than T ago, wait until T after that input and check again; `resumed` cancels; controller input while Shelly has the screens off turns them on, and they go off again T after the controller's last input while the compositor still reports idle. |

## Dropped, and why

| Item | Why |
|---|---|
| Caffeine (`ii.cpp`, `msg caffeine-*`, logind `idle` inhibitor of Shelly's own) | Non-goal (§1.3) |
| Custom behaviours, commands, `resume_command` | Hooks are a non-goal (§1.3); §6.9 has two actions |
| `locked_timeout` | `PWR-16`: the same timeouts while locked |
| Pre-action fade and its overlay | Not in §6.9 (point 9) |
| Live idle seconds (heartbeat) | Only feeds the reference's UI (point 1) |
| `wlr-randr` fallback | Disables outputs rather than powering them down (point 3) |
| IPC `dpms-on`, `dpms-off` | Not in `IPC-01` |

## Edge cases to test

- Each timeout fires at its value on mains and on battery; Never does nothing; screen-off and suspend independently (`PWR-15`).
- Unplugging after 7 minutes idle with 5 on battery: screens off at once; plugging in with screens off keeps them off (point 2).
- A desktop without a battery uses the Plugged in pair; UPower appearing later with a battery brings the other pair in.
- Activity within 2 s of screen-off: screens on, no lock. After 2 s: locked, no transition; activity shows the lock screen's cover.
- A video with a ScreenSaver inhibit: nothing happens while it is held; a renewal within 1 s does not restart countdowns; a release does. A client that crashes while inhibiting releases its inhibit. `systemd-inhibit --what=idle` the same.
- A controller in use defers screen-off and suspend; a controller lying still (or a drifting stick within its dead zone) does not; a controller pressed while screens are off turns them on; hot-plugging a controller; unreadable nodes logged once.
- Suspend locks first and waits for the lock, also while screens are off; after waking, the screens come on.
- The compositor without `ext-idle-notify-v1`: logged once; nothing happens on idle; the Power page says why.
