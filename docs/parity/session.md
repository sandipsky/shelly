# Parity: Session widget and panel

Parity record for the Session feature (`SES-01` to `SES-07`): the bar widget, the session panel, the five actions and how each is carried out, and the logind integration behind them. Reference version: Noctalia **5.5.0**.

The feature is tagged `[NEW]`: its settings and its panel are specified in full by the requirements, so the reference's session options are listed here but not kept (`SCOPE-01`). `SES-06` makes one part a port: "Action implementations (logind calls, compositor-native log out, lock before suspend) are ported from the reference". That is what most of this file records. The lock screen (`LOCK-*`, M7) and idle suspend (`PWR-*`, M8) get their own parity files; the parts of them that the session actions touch are recorded here so that M4 builds the right seams.

`[UPSTREAM]` marks a statement about a program outside the checkout (systemd, logind, GLib, GTK) that was not verified here.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `runner.cpp`, `runner.h` | `src/shell/session/session_action_runner.cpp`, `.h` |
| `meta.cpp` | `src/shell/session/session_action_meta.cpp` |
| `panel.cpp`, `panel.h` | `src/shell/session/session_panel.cpp`, `.h` |
| `ring.cpp` | `src/shell/session/countdown_ring.cpp` |
| `ipc.cpp` | `src/shell/session/session_ipc.cpp` |
| `logind.cpp`, `logind.h` | `src/dbus/logind/logind_service.cpp`, `.h` |
| `widget.cpp`, `widget.h` | `src/shell/bar/widgets/session_widget.cpp`, `.h` |
| `gestures.cpp` | `src/shell/bar/widget_gesture_defaults.cpp` |
| `glyphs.cpp` | `lib/render/text/glyph_registry.cpp` |
| `platform.cpp` | `src/compositors/compositor_platform.cpp` |
| `pm.cpp` | `src/shell/panel/panel_manager.cpp` |
| `lock.cpp` | `src/shell/lockscreen/lock_screen.cpp` |
| `services.cpp`, `ui.cpp`, `app_ipc.cpp` | `src/app/application_services.cpp`, `application_ui.cpp`, `application_ipc.cpp` |
| `types.h`, `types.cpp` | `src/config/config_types.h`, `.cpp` |
| `schema.cpp` | `src/config/schema/config_schema_shell.cpp` |
| `style.h` | `lib/ui/style.h` |
| `shell.mdx` | `docs/user/configuration/shell.mdx` |
| `session.mdx` | `docs/user/bar/widgets/session.mdx` |
| `en.json` | `assets/translations/en.json` |

| File | Read | What it holds |
|---|---|---|
| `src/shell/session/*` (runner, meta, panel, countdown ring, IPC, all headers) | in full | Actions, labels, glyphs, the panel, the countdown, `msg session` |
| `src/dbus/logind/logind_service.h`, `.cpp` | in full | Sleep and lock signals, inhibitors, locked hint |
| `src/shell/bar/widgets/session_widget.h`, `.cpp`, `session_widget_definition.cpp`; `src/shell/bar/glyph_button_definition.h` | in full | The bar widget and its three keys |
| `gestures.cpp` | in full | Default click actions |
| `glyphs.cpp` | lines 1 to 134 | Glyph aliases |
| `lib/assets/fonts/tabler.json` | searched | The Tabler names used below exist |
| `schema.cpp` | 94 to 141, 274 to 412, 415 to 491 | `[shell.panel]`, `[shell.session]`, `[[shell.session.actions]]`, `[shell.session.power]` |
| `types.h` | 263 to 314, 640 to 649, 931 to 938, 998 to 1006, 1135 to 1169 | Types and defaults |
| `types.cpp` | 107 to 131, 162 to 187 | Default actions, default key bindings |
| `src/config/config_service.cpp` | 952 to 961, 1912 to 1922 | When the default actions apply |
| `src/config/schema/ranges.h` | line 33 | `grid_columns` range |
| `pm.cpp` | 286 to 379, 690 to 713, 1070 to 1110, 1570 to 1595, 2170 to 2237, 3089 to 3142 | Placement, Escape, close-for-capture, `panel-toggle` |
| `src/shell/screen_position.h` | 60 to 71 | Attached alignment |
| `platform.cpp` | 150 to 176, 1771 to 1819 | Log out |
| `src/system/process.h`, `process.cpp` | `process.h` 50 to 99; `process.cpp` 554 to 557, 835 to 840, 1009 to 1020 | How commands are launched |
| `lock.cpp` | 167 to 204, 645 to 659, 856 to 874 | `lock()`, `prepareForSleep()`, `runAfterSessionLocked()` |
| `services.cpp` | 1181 to 1303 | logind start-up and the `PrepareForSleep` handler |
| `ui.cpp` | 300 to 391 | Lock hooks, logind callbacks, action hooks |
| `app_ipc.cpp` | 775 to 799 | Idle actions that reuse the runner |
| `src/idle/idle_inhibitor.h`, `.cpp` | declaration; 110 to 135 | Who uses logind's idle inhibitor |
| `src/shell/settings/settings_registry_power.cpp` | 1 to 62 | The reference's own Settings for the panel |
| `lib/ui/controls/button.cpp` | 18 to 105 | Button variants |
| `style.h` | constants | Sizes the panel uses |
| `shell.mdx` | 340 to 350, 548 to 612, 617 to 661, 677 to 759 | Panel placement, lock screen, key bindings, "Session panel" |
| `session.mdx` | in full | Widget documentation |
| `en.json` | 1106 to 1121 | Labels and error strings |

**Not read:** `src/shell/lockscreen/lock_surface.cpp` (the session buttons on the lock screen, `LOCK-02`; for the lock-screen parity file), `src/launcher/session_provider.cpp` (the launcher's session provider, excluded by `LCH-08`), the countdown ring's render node, the reference's Settings editor for action rows, the hook manager, and the labwc and Umbriel exit helpers beyond the `switch` in `requestSessionExit()`.

## Settings

### Shelly's keys, `[widget.session]`

Fixed by Appendix A of the requirements and already in the schema (`src/core/config/schema.cpp:186-191`, `509-541`; `src/core/config/schema.hpp:186-189`). A missing action is appended to `actions` and reported (D22; `src/core/config/snapshot.cpp:243-252`).

| Key | Type | Default | Reference counterpart | Note |
|---|---|---|---|---|
| `visible` | bool | `true` | The widget being in a lane | `WGT-01` |
| `actions` | list of ids | `["lock", "logout", "suspend", "reboot", "shutdown"]` | Order of the `[[shell.session.actions]]` rows | `SES-01`. Ids are the reference's, except that the reference's default third row is `lock_and_suspend` (point 1) |
| `hidden_actions` | list of ids | `[]` | A row's `enabled = false` | `SES-01` |
| `display` | `grid` \| `list` | `grid` | None: the reference has only the grid | `SES-02`, `SES-05`; List is new (point 10) |
| `grid_rows` | `single` \| `multiple` | `single` | `grid` (`false`) with `grid_columns` (`3`) | `SES-03` (point 9) |
| `open_near_widget` | bool | `false` | `[shell.panel] open_near_click_session` (`false`) | `SES-04`; "off" differs (point 13) |

### The reference's `[shell.session]`

| Key | Type | Default | Range | Meaning | Source | Shelly |
|---|---|---|---|---|---|---|
| `actions` | array of tables | the five rows below | | Buttons and their order. Absent: the defaults. An explicit `[]`: no buttons. | `schema.cpp:402-405`; `types.h:296`; `src/config/config_service.cpp:1915-1921`; `shell.mdx:720` | Replaced by `actions` and `hidden_actions` |
| `grid` | bool | `false` | | Rows of `grid_columns` instead of one row | `schema.cpp:406`; `types.h:297-299` | Replaced by `grid_rows` |
| `grid_columns` | int | `3` | 1 to 5, step 1 | Buttons per row when `grid` | `schema.cpp:407`; `src/config/schema/ranges.h:33`; `types.h:300` | Dropped as a key; a constant (point 9) |
| `show_shortcuts` | bool | `true` | | Shortcut badge in each button's top right corner | `schema.cpp:408`; `types.h:301`; `shell.mdx:704` | Dropped with the shortcuts (point 6) |
| `power.suspend`, `power.reboot`, `power.shutdown` | string | unset | | A shell command that replaces the built-in suspend, reboot or shut-down for the panel, launcher, IPC and idle | `schema.cpp:368-376`; `types.h:302-311`; `runner.cpp:166-193`; `shell.mdx:683-692` | Dropped: not in `SES-01`–`04` or Appendix A (`SCOPE-01`) |

Each `[[shell.session.actions]]` row (`schema.cpp:294-366`; `types.h:277-293`):

| Key | Type | Default | Meaning | Shelly |
|---|---|---|---|---|
| `action` | string | required | `lock`, `logout`, `suspend`, `lock_and_suspend`, `reboot`, `reboot_uefi`, `shutdown` or `command`; trimmed and lower-cased (`schema.cpp:296-307`); a row with an empty action is dropped (`:402-405`), an unknown one is skipped with a warning (`panel.cpp:63-66`) | The ids of `SES-01` |
| `enabled` | bool | `true` | `false` hides the button | `hidden_actions` |
| `command` | string | unset | Run this shell command instead of the built-in action (`runner.cpp:253-256`); required for `command` rows | Dropped (`SCOPE-01`) |
| `label` | string | unset | Button text | Dropped |
| `glyph` | string | unset | Button glyph | Dropped |
| `variant` | `default` \| `primary` \| `secondary` \| `destructive` \| `outline` \| `ghost` | `default`; `destructive` on the default `shutdown` row | Button style (`types.h:931-938`; `types.cpp:125-128`) | Dropped as a key (point 11) |
| `shortcut` | key chord | `1` to `5` on the default rows | Key that runs the action while the panel is open (`types.cpp:109-129`) | Dropped (point 6) |
| `lockscreen_shortcut` | key chord | unset | Key that runs the action from the lock screen; printable keys rejected (`schema.cpp:332-362`) | Dropped: `LOCK-08` |
| `countdown_seconds` | float | `0` | Above zero, a countdown before the action runs (`types.h:289-290`) | Dropped: `SES-06`, §11 row 16 |

Default rows (`types.cpp:107-131`): `lock` (shortcut `1`), `logout` (`2`), `lock_and_suspend` (`3`), `reboot` (`4`), `shutdown` (`5`, `destructive`). Plain `suspend`, `reboot_uefi` and `command` are opt-in.

### The reference's `[shell.panel]` keys for this panel

| Key | Type | Default | Meaning | Source | Shelly |
|---|---|---|---|---|---|
| `session_placement` | `attached` \| `floating` | `attached` | Attach to the bar's inner edge, or float | `types.h:1148`; `schema.cpp:125`; `shell.mdx:342` | Dropped: `SES-04` decides placement |
| `session_position` | screen position | `auto` | Floating: where on screen (`auto` = bar-relative, `center`, edges, corners). Attached: an end of the bar, else centred along the bar | `types.h:1159`; `schema.cpp:131`; `shell.mdx:344` | Dropped |
| `open_near_click_session` | bool | `false` | A panel opened by a click on the widget appears next to it | `types.h:1166`; `schema.cpp:138`; `shell.mdx:350` | `open_near_widget` |
| `floating_layer`, `floating_offset` | | `overlay`, `8` | Shared by every panel | `types.h:1143`, `1161` | Not session keys; Shelly's 8 px gap is `DS-42` |

The reference's Settings shows these under Power ▸ Session panel (`src/shell/settings/settings_registry_power.cpp:18-61`). Shelly shows its own on the Session widget's sub-page (`SES-01`, `WGT-05`).

### The reference's `[widget.session]`

| Key | Type | Default | Source | Shelly |
|---|---|---|---|---|
| `glyph` | string | `"shutdown"`, an alias of Tabler `power` | `widget.h:16`; `glyphs.cpp:80`; `session.mdx:12` | Dropped: the glyph is fixed ("A power glyph", §6.3) |
| `custom_image` | string | `""` | `src/shell/bar/glyph_button_definition.h`; `session.mdx:13` | Dropped |
| `custom_image_colorize` | bool | `false` | `session.mdx:14` | Dropped |
| Keys every reference widget has | | | See `clock.md`, "Keys every reference widget has" | Dropped for the same reasons |

### Other session keys in the reference

| Key | Shelly |
|---|---|
| `[shell.launcher] show_session_button`, `[shell.launcher.providers.session]` (`schema.cpp:170`; `shell.mdx:146-148`, `392-394`) | Dropped: the launcher has no session provider (`LCH-08`) |
| `[lockscreen] enabled`, `lock_before_suspend` (default `true`; `shouldLockBeforeSuspend` needs both, `types.h:645-649`; `shell.mdx:597-598`) | Kept with the lock screen (`LOCK-07`, M7). They gate the session actions; see "Lock before suspend". |
| `[keybinds]` `validate`, `cancel`, `left`, `right`, `up`, `down`, `tab_next`, … (`types.cpp:162-187`; `shell.mdx:617-661`) | Dropped: not in the requirements; `SES-07` fixes the keys |

## Actions

### Ids, labels and glyphs

| Reference id | Label (`en.json`) | Glyph alias | Tabler glyph | In the reference's defaults | Shelly |
|---|---|---|---|---|---|
| `lock` | Lock | — | `lock` | 1st | Lock |
| `logout` | Log Out | — | `logout` | 2nd | Log out |
| `suspend` | Suspend | `suspend` | `player-pause` | no | Suspend (point 1) |
| `lock_and_suspend` | Lock & Suspend | `suspend` | `player-pause` | 3rd | Suspend (point 1) |
| `reboot` | Reboot | `reboot` | `refresh` | 4th | Reboot |
| `reboot_uefi` | Reboot to UEFI | `reboot-uefi` | `device-desktop-cog` | no | Dropped: not in `SES-01` |
| `shutdown` | Shut Down | `shutdown` | `power` | 5th, `destructive` | Shut down |
| `command` | Custom | — | `terminal` | no | Dropped |
| — | — | `hibernate` | `zzz` | no action uses it | No hibernate (§11 row 16) |

Sources: ids `meta.cpp:9-30`; label keys `meta.cpp:32-55` and `en.json:1107-1116`; glyphs `meta.cpp:57-80`; aliases `glyphs.cpp:80-84`. `lock`, `logout` and `terminal` are Tabler names used directly (all in `lib/assets/fonts/tabler.json`). IPC spells `lock-and-suspend` and `reboot-uefi` with hyphens (`meta.cpp:82-93`).

Shelly's labels are those of `SES-01` in sentence case ("Log out", "Shut down"), already in the schema (`src/core/config/schema.cpp:186-191`).

### What each action runs

`SessionActionRunner::invoke()` (`runner.cpp:252-300`) runs a row's `command` when it has one; otherwise:

| Action | What runs | Where | Hook first | Source |
|---|---|---|---|---|
| `lock` | `LockScreen::lock()`. On failure a notification titled "Lock unavailable": "The session lock protocol is not available." | caller's thread | — | `runner.cpp:294-299`, `201-209`; `en.json:1117-1120` |
| `logout` | `CompositorPlatform::requestSessionExit()` (below) | new detached thread | `logging_out`, blocking | `runner.cpp:263-266`, `211-221`; `ui.cpp:381` |
| `suspend` | Arms "skip the lock on the next sleep", then the first available suspend command | detached thread | — | `runner.cpp:267-270`, `317-331`; `ui.cpp:384-385` |
| `lock_and_suspend` | Locks, and suspends once the lock is shown | lock on the caller's thread, suspend later | — | `runner.cpp:271-276`, `359-363` |
| `reboot` | First available reboot command | detached thread | `rebooting` | `runner.cpp:277-280`, `333-339` |
| `reboot_uefi` | `systemctl reboot --firmware-setup`, only when `/sys/firmware/efi` is a directory and `systemctl` exists; else an error is logged and the hook is skipped | detached thread | `rebooting` | `runner.cpp:281-289`, `195-199`, `96-101` |
| `shutdown` | First available power-off command | detached thread | `shutting_down` | `runner.cpp:290-293`, `350-357` |

A hook that fails is logged and the action still runs (`runner.cpp:211-221`). Every action logs one info line with the compositor, the desktop hint, `XDG_SESSION_ID` and `USER` (`runner.cpp:36-42`).

### Suspend, reboot and shut down: command lists

The reference makes **no logind method call** for these actions. It runs a command from a fixed list:

| Action | Variants, in order | Source |
|---|---|---|
| Suspend | `systemctl suspend` · `loginctl suspend` · `pm-suspend` · `zzz` · `pkexec pm-suspend` · `run0 pm-suspend` · `pkexec sh -c "echo mem > /sys/power/state"` · `run0 sh -c "…"` · `sudo -n pm-suspend` · `sudo -n zzz` · `sudo -n sh -c "…"` | `runner.cpp:71-86` |
| Reboot | `systemctl reboot` · `loginctl reboot` · `reboot` · `/sbin/reboot` · `/usr/sbin/reboot` · `pkexec reboot` · `run0 reboot` · `sudo -n reboot` | `runner.cpp:88-94` |
| Shut down | `systemctl poweroff` · `loginctl poweroff` · `poweroff` · `/sbin/poweroff` · `/usr/sbin/poweroff` · `pkexec poweroff` · `run0 poweroff` · `sudo -n poweroff` | `runner.cpp:103-109` |

How a list is run (`runResolvedPowerCommand`, `runner.cpp:111-164`):

- It starts at the variant that worked last time, wrapping round (`:122-125`). That cache is cleared when the config is reloaded (`setPowerConfig`, `:241-250`) or when every variant fails (`:162`).
- A variant whose executable is not on `PATH` is skipped (`:130-134`).
- Every caller uses the **detached** mode: `process::runAsync(args)`, a double fork with `setsid` and `execvp`. Success means the exec succeeded (`src/system/process.cpp:554-557`, `835-840`). **The command's exit status is never seen.** In practice the first executable on `PATH` wins (`systemctl` on systemd, `loginctl` on elogind), and a suspend that logind refuses is not noticed.
- Blocking variants with a 5 s timeout exist (`runner.cpp:27`, `148-154`, `365-396`) but nothing in the checkout calls them.
- Total failure is logged: "no supported command found" or "all command methods failed" (`:157-161`).
- [UPSTREAM] `systemctl` and `loginctl` `suspend` / `reboot` / `poweroff` call logind's `org.freedesktop.login1.Manager.Suspend`, `Reboot` and `PowerOff`, each with a boolean `interactive` argument that the tool chooses. This is the only way the reference reaches logind for these actions.

### Log out

`CompositorPlatform::requestSessionExit()` (`platform.cpp:1771-1819`), on the action's worker thread:

1. **uwsm.** If `uwsm` is on `PATH` and `uwsm check is-active compositor-only` exits 0 within **2000 ms** (run synchronously), start `uwsm stop` detached and return (`:1775-1780`).
2. **Compositor-native exit.** Each returns its own result; only the cases marked "yes" go on to step 3 when they fail.

| Reference compositor | Shelly backend | Native exit | On failure, step 3? | Source |
|---|---|---|---|---|
| Hyprland | `hyprland` | Request `dispatch exit`, or `dispatch hl.dsp.exit()` with a Lua config. Success is any reply. | no | `platform.cpp:1783-1789`; `compositor-hyprland.md` §7.6 |
| niri | `niri` | Action `{"Quit":{"skip_confirmation":true}}`; **no reply counts as success**, since niri may exit before answering | no | `platform.cpp:1794-1797`; `compositor-niri.md` §12 |
| Mango | `mango` | The program `mmsg dispatch quit`, detached, if `mmsg` is on `PATH` | no (a missing `mmsg` returns false) | `platform.cpp:1798-1799`; `compositor-mango.md` §12 |
| Sway | `generic` | `swaymsg exit` | no | `platform.cpp:1790-1793` |
| labwc | `generic` | `labwc --exit`, `labwc -e`, then a signal to its PID | yes | `platform.cpp:1802-1806`, `150-158` |
| Umbriel | `generic` | IPC `session-quit` with `skip_confirmation` | yes | `platform.cpp:1807-1812` |
| dwl, KDE, unknown | `generic` | none | — | `platform.cpp:1800-1801`, `1813-1815` |

3. **Login-session fallback** (`requestLoginSessionExit`, `platform.cpp:160-176`), the first that launches: `loginctl terminate-session $XDG_SESSION_ID` (when set); `systemctl --user stop graphical-session.target`; `loginctl terminate-user $USER` (when set). As above, "launches" means the exec succeeded.

`skip_confirmation` is set because "the session menu is its own confirmation" (`platform.cpp:1808`). Shelly has no Sway, labwc or Umbriel backend (`ARCH-12`): they get the generic path, which is uwsm then step 3 (`compositor-generic.md:53`).

### Lock before suspend

The reference has three paths.

| Path | Behaviour | Source |
|---|---|---|
| **Lock & Suspend** (panel, idle, `msg session lock-and-suspend`) | `runAfterSessionLocked(suspend)` stores the suspend and locks. The suspend runs after the lock has been shown and acknowledged on every output, or after the transition's duration plus 3 s if rendering stalls. Unlocking cancels it; so does a resume after an outside sleep interrupted the wait. If `lock()` fails, the stored suspend is dropped and **nothing happens**; `lockThenSuspendDetached()` returns true regardless, so no error is shown. With no outputs, the lock is deferred and the suspend runs at once. | `runner.cpp:271-276`, `359-363`; `lock.cpp:856-874`, `194-201`; `shell.mdx:570-572` |
| **Plain Suspend** | Sets `m_skipLockOnNextSleep` before the command, so the `PrepareForSleep` handler releases the sleep inhibitor **without locking**. A failed launch clears the flag; so does the next resume. | `runner.cpp:317-331`; `ui.cpp:384-385`; `services.cpp:1209-1216`, `1255` |
| **Sleep from outside** (lid, `systemctl suspend` elsewhere) | With `lock_before_suspend`, the shell holds a logind `delay` inhibitor for sleep. On `PrepareForSleep(true)` it locks and releases the inhibitor once the lock frames are acknowledged, bounded by logind's `InhibitDelayMaxSec`. On `PrepareForSleep(false)` it takes the inhibitor again. | `services.cpp:1218-1253`, `1258-1260`; `shell.mdx:552`, `574` |

With the lock screen disabled (`[lockscreen] enabled = false`): the panel hides `lock` and `lock_and_suspend` (`panel.cpp:71-75`); IPC and idle turn `lock_and_suspend` into a plain suspend (`ipc.cpp:50-54`; `app_ipc.cpp:792-795`); `msg session lock` answers "error: lock screen disabled" (`ipc.cpp:41-44`).

## logind

What `LogindService` does (`logind.cpp`). The service exists only when `org.freedesktop.login1` has an owner at start-up (`services.cpp:1193-1303`).

| Feature | Interface, member, arguments | Source | Shelly |
|---|---|---|---|
| Find this session | `Manager.GetSession(s $XDG_SESSION_ID)`; failing that `Manager.GetSessionByPID(u getpid())` | `logind.cpp:38-65` | M7 |
| Sleep notification | Signal `Manager.PrepareForSleep(b)` | `logind.cpp:70-74`; handler `services.cpp:1196-1294` | Weather already listens (D137). Lock before suspend: M7. |
| Lock and unlock requests | Signals `Session.Lock`, `Session.Unlock`; `Unlock` is ignored unless its sender owns `org.freedesktop.login1` | `logind.cpp:82-109`; callbacks `ui.cpp:365-377` | M7 (`LOCK-07`, `LOCK-09`) |
| Locked hint | `Session.SetLockedHint(b)` on lock and unlock | `logind.cpp:141-151`; `ui.cpp:327-329`, `345-347` | M7 |
| Lock before sleep | `Manager.Inhibit("sleep", "noctalia", "Lock before sleep", "delay")` returns a file descriptor; it is made close-on-exec, because a child that inherits it holds off the sleep for the whole `InhibitDelayMaxSec` | `logind.cpp:199-243`, `24-36` | M7; `who` becomes "Shelly" (`REF-22`) |
| Caffeine | `Manager.Inhibit("idle", "noctalia", "Caffeine", "block")` | `logind.cpp:153-197`; `src/idle/idle_inhibitor.cpp:122-132` | Dropped: caffeine is a non-goal (§1.3) |
| Turned on and off with `[lockscreen]` | `setSessionLockIntegrationEnabled`, `setLockBeforeSuspendEnabled` | `logind.cpp:111-131`; `ui.cpp:310-314`, `362-364` | M7 |

**Not in the reference:** any call of `Suspend`, `Reboot`, `PowerOff` or `Hibernate`; any `CanSuspend`, `CanReboot`, `CanPowerOff` or `CanHibernate` check; `TerminateSession` or `TerminateUser` over D-Bus; hibernation of any kind. A search of `src/` finds none of these names.

## Session panel

### Which buttons

`effectiveActions()` (`panel.cpp:53-79`) takes the configured rows (or the defaults) and skips disabled rows, unknown ids, `command` rows without a command, and `lock` and `lock_and_suspend` while the lock screen is disabled. The list is built when the panel is created (`:130-132`), so a config change shows at the next opening.

### Layout

| Item | Value | Source |
|---|---|---|
| Container | One grid, uniform cells, items stretched, row and column gap 12 (`spaceMd`) | `panel.cpp:135-142`; `style.h:26` |
| Columns, `grid = false` | All buttons in one row up to five; past five, `min(5, ⌈n/2⌉)` | `panel.cpp:112-122`; `panel.h:54` |
| Columns, `grid = true` | `min(grid_columns, n)` | `panel.cpp:114-117` |
| Rows | `⌈n / columns⌉` | `panel.cpp:124-128` |
| Panel size | columns × 152 + gaps + 2 × 14 wide; rows × 112 + gaps + 2 × 14 high | `panel.cpp:85-101`; `panel.h:52-53`; `style.h:30` |
| Button | Glyph 28 px above the label at 15 px (body + 1), centred; padding 12, gap 8, radius 9; at least 152 × 112 | `panel.cpp:176-214`; `style.h:15`, `25-26`, `38` |
| Shortcut badge | Top right of each button while `show_shortcuts` | `panel.cpp:181-185`, `361-375` |
| Header | None; the panel has the usual decoration (border, shadow) | `panel.h:35` |
| Destructive variant | Error background, `on_error` label, `outline_variant` border; the hover role on hover | `lib/ui/controls/button.cpp:93-105` |
| No buttons | The size uses `max(1, n)`: an empty one-cell panel opens | `panel.cpp:86-92`, `113` |

### Placement

- Reference default: **attached** to the bar's inner edge and **centred along the bar** (`types.h:1148`, `1159`; `pm.cpp:1081-1092`; `src/shell/screen_position.h:60-71`).
- With `open_near_click_session`, a panel opened by a click is centred on the click along the bar, clamped to the bar's ends (`pm.cpp:1077-1084`, `1103-1108`). Panels opened without a click (IPC) keep their position (`shell.mdx:350`).
- Floating with `center` pins it to the middle of the screen (`pm.cpp:705-708`).
- From IPC the output is the one with the focus source, else what the compositor reports (`pm.cpp:3134`).

### Keyboard

The panel takes the keyboard exclusively (`panel.h:36`). Keys from `handleGlobalKey()` (`panel.cpp:461-559`) with the default bindings (`types.cpp:162-183`):

| Key | Nothing selected | A button selected | Source |
|---|---|---|---|
| Escape | Closes the panel | Cancels a running countdown; otherwise closes | `panel.cpp:466-472`; `pm.cpp:2182-2206` |
| A row's shortcut (`1` to `5` by default) | Runs that row (or starts its countdown) | Same | `panel.cpp:478-484` |
| Left | Selects the **last** | Previous; at the first it stays (no wrap) | `panel.cpp:505-513` |
| Right | Selects the **first** | Next; at the last it stays | `panel.cpp:515-523` |
| Up | Selects the last | One row up (index − columns); in the top row it stays | `panel.cpp:525-534` |
| Down | Selects the first | One row down; stays when there is no row below | `panel.cpp:536-545` |
| Enter, keypad Enter, Space | Nothing: the key goes on to the input dispatcher, and no button has focus | Runs the selected button (or starts its countdown) if it is enabled | `panel.cpp:547-556`; `types.cpp:164-169` |
| Tab | Nothing: buttons are not tab stops | Same | `panel.cpp:210` |

- **Nothing is selected when the panel opens** (`panel.cpp:276-283`; `shell.mdx:661`).
- Moving the selection off a button that is counting down cancels its countdown (`panel.cpp:488-495`).
- The keyboard selection uses the button's "selected" state; hover and pressed looks are cleared (`panel.cpp:561-580`).
- The documentation lists Return and keypad Enter for `validate` (`shell.mdx:623`); the source also has Space (`types.cpp:168`). The source wins (`REF-03`).

### Pointer

A click runs the button at once (or starts its countdown) (`panel.cpp:203`). Hovering does not move the keyboard selection.

### Countdown (opt-in, off by default)

With `countdown_seconds > 0` the first activation starts a countdown: a 64 px ring with the remaining whole seconds, over a scrim of the button's pressed colour at 58 % opacity. A second activation of the same button runs it at once; Escape or selecting another button cancels; reaching zero runs it (`panel.cpp:285-313`, `339-351`, `377-459`, `216-266`, `31`; `ring.cpp`). Every default row has `0` (`types.h:290`; `types.cpp:107-131`), so **by default actions run immediately, with no confirmation**, which matches `SES-06` and §11 row 16.

### Running an action

`executeEntry()` (`panel.cpp:315-337`):

1. Ignored if an action has already been queued since the panel opened (`:316`, `326`; reset in `onOpen`, `:279`), so a double press runs once.
2. Deferred to the next main-loop iteration.
3. `lock` and `lock_and_suspend`: the panel is closed "for capture": its frame is cleared before the lock transition takes its snapshot of the desktop, so the panel does not reappear in the unlock animation (`pm.cpp:1570-1595`; `shell.mdx:681`). Then the action runs.
4. Everything else: the panel closes without animation, then the action runs.

## Bar widget

| Item | Reference | Shelly |
|---|---|---|
| Glyph | `shutdown` alias, Tabler `power`; base glyph size 16 × the widget's scale; colour `on_surface` unless `icon_color` is set (`widget.h:16`; `glyphs.cpp:80`; `widget.cpp:16-56`; `style.h:34`) | `power` (as the widget editor already shows, `src/settings/widget_editor.cpp:34`); bar icon size from the bar font (§4.2) |
| Label | None | None |
| Tooltip | None: the widget sets no tooltip | "Session" (§6.3, `DS-41`) |
| Left click | `panel-toggle session` (`gestures.cpp:73`, `115`) | Toggle the session panel (`DS-44`) |
| Middle click | `settings-open-widget`, every widget's default (`gestures.cpp:14-18`) | Dropped: not in `DS-44` |
| Right click, scroll | None | None |

## IPC

| Reference | Behaviour | Shelly |
|---|---|---|
| `noctalia msg panel-toggle session` | Toggles the panel (`pm.cpp:3123-3142`) | `shelly msg session toggle` (`IPC-01`): on the focused output, centred (`IPC-02`) |
| `noctalia msg session lock` | "ok", "error: lock screen disabled" or "error: lock screen unavailable" (`ipc.cpp:41-49`) | `shelly msg lock`, M7 (`LOCK-09`) |
| `noctalia msg session <suspend\|lock-and-suspend\|logout\|reboot\|reboot-uefi\|shutdown>` | Runs the action; an unknown name gets an error listing the valid ones (`ipc.cpp:20-24`, `50-60`) | Dropped: `IPC-01` is the complete set (`SCOPE-01`) |

The documentation says `msg session <action>` uses the configured rows, "including per-row `command` overrides and disabled actions" (`shell.mdx:679`). The source builds a bare built-in row for the action (`ipc.cpp:16-18`, `52`, `55`, `59`), so neither a row's `command` nor its `enabled` is consulted. The source wins (`REF-03`); Shelly drops the command anyway.

Today `shelly msg session toggle` answers with D23's error, naming M4 (`src/app/shell_application.cpp:40-53`).

## What Shelly has today

| Piece | State |
|---|---|
| Settings | All five keys, editable and searchable (`src/core/config/schema.cpp:509-541`) |
| Bar widget | Not built: `src/ui/bar/widget_factory.cpp` has no `session` entry |
| Session service, panel | Not built |
| `compositor::Backend` | `Capabilities::log_out` is declared "for ARCH-11; implemented with their consumers in later milestones" and every backend leaves it `false` (`src/compositor/backend.hpp:56-60`). **There is no log-out request on `Backend`**, no per-backend implementation, and nothing owns the uwsm probe or the login-session fallback. |
| logind | No shared service. Brightness keeps a `Session` proxy on `/org/freedesktop/login1/session/auto` (D128; `src/services/brightness_service.cpp:159-160`); weather keeps a `Manager` proxy for `PrepareForSleep` (D137; `src/services/weather_service.cpp:51-66`). |
| D-Bus helper | `dbus::Proxy::call()` takes no Unix fd list (`src/services/dbus.hpp:112`); `Inhibit` returns a descriptor, so M7 needs a call that receives one |
| IPC | `session toggle` and `lock` are stubs (D23) |
| Design | Grid tiles 96 px square with a 24 px glyph; list rows glyph then label; centred over the scrim unless "Open near widget" (`docs/design/DESIGN.md:179-208`, agreed in D38) |

## Points to decide

Where the reference and the requirements pull apart, or where the requirements leave a gap. None is decided; each has a proposal (`SCOPE-03`).

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | `SES-01` lists "Suspend"; `SES-06` ports "lock before suspend"; `PWR-12` "the session locks first when Lock Screen ▸ lock before suspend is on"; `LOCK-09` "suspend (when enabled)" | Two actions. Default "Lock & Suspend" always locks first; plain "Suspend" (opt-in) explicitly skips the lock, even with `lock_before_suspend` on | One action, labelled **Suspend**, glyph `player-pause`. **M4:** plain suspend (no lock screen yet). **From M7:** when `[lockscreen] enabled` and `lock_before_suspend` are on and locking is available (`LOCK-20`), it takes the reference's Lock & Suspend path: lock, wait for the lock to be shown on every output, then suspend; if the lock fails, do not suspend and log it (as the reference). Otherwise a plain suspend. The skip-lock flag is then not needed: after Lock & Suspend the session is already locked, and with `lock_before_suspend` off `PrepareForSleep` does not lock. |
| 2 | `SES-06` "logind calls"; `PWR-12` "Suspend goes through logind"; `NFR-01` | No logind call: the first of `systemctl`, `loginctl`, `pm-suspend`, … found on `PATH`, launched detached, exit status unseen | Call logind over D-Bus, asynchronously through `dbus::Proxy` on `/org/freedesktop/login1`, interface `org.freedesktop.login1.Manager`: `Suspend(true)`, `Reboot(true)`, `PowerOff(true)`; `interactive = true` so a polkit agent the user runs can ask when policy requires it. A refusal comes back as an error and is logged. **Only when `org.freedesktop.login1` has no owner**, fall back to the reference's command list for that action (table above), first executable on `PATH`, launched detached as the reference does. No override setting (`[shell.session.power]` is dropped). |
| 3 | `NFR-04`, `ARCH-12`: a missing capability disables the dependent UI | No availability check; buttons are always active | Ask `CanSuspend`, `CanReboot`, `CanPowerOff` when the session service starts, when logind's owner changes, and when the panel opens. `"na"` or `"no"`: the button is insensitive. `"yes"` or `"challenge"`: active (`"challenge"` works when the user runs a polkit agent; Shelly has none, §1.3). Without logind: active when the fallback finds an executable, else insensitive. If the owner prefers the reference's behaviour, drop this; it is self-contained. |
| 4 | `SES-06` "compositor-native log out"; `NFR-04`; deferred here by `compositor-niri.md` and `compositor-mango.md` | uwsm probe (blocking, 2 s) → native exit → login-session chain only for some compositors. A failed native exit (Hyprland socket down, niri error, `mmsg` missing) does nothing. | Keep the **uwsm branch**, with the probe run asynchronously (`Gio::Subprocess`, 2 s limit). Native exit through a new `Backend` request; Hyprland, niri and Mango report `log_out = true`. **On failure, fall through** to the login-session chain instead of doing nothing (a small departure, so that Log out never silently fails). Keep the chain's commands and order. Mango: the `mmsg` program as in the reference; whether to use the protocol's own `quit` request instead stays with `compositor-mango.md` point 12. |
| 5 | Plan M4: "The session panel's Lock action stays disabled until M7"; `LOCK-20`: lock actions disabled without the protocol | Lock is **hidden** while the lock screen is disabled; a failed lock raises a notification | M4: Lock is shown insensitive. From M7: hidden while `[lockscreen] enabled = false` (as the reference), insensitive when the compositor lacks `ext-session-lock-v1` (`LOCK-20`). An insensitive button is skipped by the arrow keys and shows its reason as a tooltip ("Arrives with the lock screen" in M4; "This compositor cannot lock the screen" later). |
| 6 | `SES-07`: arrows, Enter, Escape | Digits `1` to `5` run the five default actions directly, with badges (`show_shortcuts`) | Drop. `SES-07` is the complete keyboard for a `[NEW]` feature, and with no confirmation (`SES-06`) one stray digit would shut the machine down. |
| 7 | `SES-07`; `DS-22` focus ring | Nothing selected on open; the first Right or Down selects the first button, Left or Up the last; Enter does nothing until then | Copy. It also guards against an auto-repeated Enter from the key binding that opened the panel. GTK must not give the first button focus when the panel maps; the panel handles the arrows itself so the rules hold for both layouts. |
| 8 | `SES-07`: "Enter activates" | Return, keypad Enter **and Space** | Return, keypad Enter and Space: the reference's set, and what a GTK button does anyway. |
| 9 | `SES-03` "Multiple rows" gives no column count | `grid = true` uses `grid_columns`, default **3** (1 to 5); one row otherwise, wrapping only past five | Single row: all shown actions in one row (at most five). Multiple rows: **3 columns** (the reference default): with five actions, 3 + 2. A constant, cheap to change. |
| 10 | `SES-05` List; `SES-07` | No list layout. Its arrow logic with one column (`grid_columns = 1`): Left and Up go to the previous button, Right and Down to the next, no wrap. | Use that: in List all four arrows move, no wrap; nothing selected on open (point 7). |
| 11 | `DS-20` Button has a destructive variant; `DS-02` accent marks state, not decoration; `DESIGN.md` sketch shows five equal tiles | The default Shut down row is `destructive`: error-coloured fill | Copy the reference: Shut down uses the destructive style, the other four the default style. It marks the one action that ends everything. Needs a line in `DESIGN.md`; if the owner prefers equal tiles, nothing else depends on it. |
| 12 | `NFR-04`, `NFR-07` | Failures are logged; only a failed lock raises a notification | Log each failure once in the `session` domain, with the logind error or the command. No UI: the panel has already closed, and a failed lock cannot occur because Lock is disabled when unavailable (point 5). |
| 13 | `SES-04`, §11 row 15: off = centred on the output | Attached to the bar, centred along it | As required. "Open near widget" maps to `open_near_click_session`. A panel opened through IPC is always centred (`IPC-02`). |
| 14 | `LOCK-02`: "the session action buttons the reference shows on its lock screen" | The lock screen shows the session rows except `lock` (and `lock_and_suspend` when a plain `suspend` row exists) (`shell.mdx:751`) | For the lock-screen parity file (M7): take the buttons from `widget.session.actions` minus `hidden_actions`, minus Lock. Settled now only because the keys are shared. |

## Dropped, and why

| Reference feature | Why |
|---|---|
| Per-row `command`, `label`, `glyph`, `variant`, `countdown_seconds`; custom `command` rows | `[NEW]` feature; settings fixed by `SES-01`–`04` and Appendix A (`SCOPE-01`) |
| `[shell.session.power]` command overrides | Same; logind and the reference's fallback list cover the actions (point 2) |
| `grid_columns`, `show_shortcuts` | Same; `grid_rows` replaces `grid` (point 9) |
| Row shortcuts `1` to `5` and their badges | Not in `SES-07` (point 6) |
| `lockscreen_shortcut` | `LOCK-08` drops lock-screen shortcuts for session actions |
| Countdown and its ring | `SES-06`: actions run immediately; §11 row 16 |
| Reboot to UEFI | Not in `SES-01` |
| Hooks `logging_out`, `rebooting`, `shutting_down` | Hooks are a non-goal (§1.3) |
| `noctalia msg session <action>` | Not in `IPC-01` |
| Launcher session provider, launcher and control-center session buttons | `LCH-08`; the control center is a non-goal |
| `session_placement`, `session_position`, `floating_layer` | `SES-04` and `DS-42` define placement |
| Widget `glyph`, `custom_image`, `custom_image_colorize`, middle click | Fixed glyph (§6.3); `DS-44` |
| logind `idle` inhibitor ("Caffeine") | Caffeine is a non-goal |
| The notification "Lock unavailable" | Lock is disabled where it cannot work (point 5) |
| The "Noctalia" notification title and the inhibitor's `who = "noctalia"` | `REF-22` |
| Sway's `swaymsg exit`, labwc's and Umbriel's exits | No such backends in Shelly (`ARCH-12`); they get the generic path |

## Edge cases to test

Panel and widget:

- Each action by click and by keyboard. Enter twice in quick succession runs the action once.
- Open: nothing selected; Enter does nothing; Right selects the first, Left the last. Arrows at either end do not wrap. In the grid with Multiple rows, Up and Down move between the rows of 3 and 2; Down from the 3rd button of the first row stays.
- List display: all four arrows move.
- M4: Lock is insensitive, skipped by the arrows, and has its tooltip.
- Escape closes. A second click on the widget closes. A click outside closes (`DS-42`).
- `shelly msg session toggle`: opens centred on the focused output; again closes. From a bar widget on a second monitor it opens on that monitor (`MON-03`).
- Open near widget on: next to the widget, clamped at the screen edge; IPC still centred.
- Changing `actions`, `hidden_actions`, `display` or `grid_rows` while the panel is open: applies live (`CFG-06`); the reference only rebuilds on the next open.
- All five actions hidden: the reference opens an empty one-cell panel. Proposal: the Empty state component ("No session actions") with a button to the sub-page.
- A config with an unknown id, a duplicate id, or an id in `hidden_actions` that is not in `actions`: reported by `--check-config` and repaired (`CFG-07`, D22).

Actions:

- Suspend, Reboot, Shut down with logind running: one D-Bus call each; nothing spawned.
- logind refuses (a `block` inhibitor held by another program, or polkit denies, for example a reboot while another user is logged in): the error is logged once; the shell stays usable.
- `CanSuspend` = `"na"` (for example a VM without sleep states): Suspend insensitive.
- No logind on the system bus: the fallback command runs; with none on `PATH` the button is insensitive.
- Log out on Hyprland (plain and Lua config), niri (no reply to `Quit`), Mango (with and without `mmsg`), and the generic backend under sway.
- Log out under uwsm: `uwsm stop`, not the compositor's exit. A `uwsm` that hangs: the 2 s limit, then the normal path.
- `XDG_SESSION_ID` unset on the generic backend: `systemctl --user stop graphical-session.target`.
- The compositor's socket down at log out: falls through to the login-session chain (point 4).
- From M7: Suspend with `lock_before_suspend` on shows the lock before the machine sleeps, and the lock is there after resume. With it off: no lock. Lid close: locked by the `PrepareForSleep` path. Lock fails: no suspend, one log line. No outputs connected: suspend at once.

## Notes for the port

- **The reference runs every action on a detached `std::thread`** because hooks and the uwsm probe block. Shelly has no hooks; everything runs on the main loop without blocking (`NFR-01`): D-Bus calls are asynchronous, the uwsm probe and any command go through `Gio::Subprocess`. No thread, no mutex, no cached variant index.
- **Detached launch is not success.** The reference counts an exec as success and never learns that `systemctl suspend` failed. With logind over D-Bus Shelly gets the reply; keep the fallback's "first executable on `PATH`" rule only for the no-logind case.
- **Close the panel first, then act**, on the next main-loop iteration, as the reference does. For Lock (M7) the panel must be gone before the lock surface appears and before any desktop capture (`[lockscreen] blurred_desktop`, kept by `LOCK-07`); the reference clears the panel's frame for that reason.
- **Guard against double activation** until the panel closes.
- **A session service owns the actions** (`docs/ARCHITECTURE.md` §6: "Session | logind, compositor backend | Session panel, lock screen, idle"). Widgets and the panel call it, never logind or the backend (`ARCH-10`). The same entry points serve the panel now, the lock screen's buttons in M7 and idle suspend in M8 (`PWR-12`).
- **Backend:** add a log-out request to `compositor::Backend` and set `Capabilities::log_out` for Hyprland, niri and Mango. The generic backend has no native exit; the session service owns the uwsm branch and the login-session chain, since both are compositor-independent. niri: treat end-of-file without a reply as success for `Quit` only (`compositor-niri.md` point 11).
- **One logind `Manager` proxy** can serve the actions, `Can*`, `PrepareForSleep` and, in M7, `Inhibit`. Weather keeps its own today (D137); sharing is optional.
- **M7, session object:** the reference resolves the session through `GetSession($XDG_SESSION_ID)`, else `GetSessionByPID`. Brightness uses `/org/freedesktop/login1/session/auto`, which is fine for method calls. [UPSTREAM] logind emits `Lock` and `Unlock` on the session's real object path, so the M7 signal subscription should use the resolved path, not `auto`.
- **M7, `Unlock` sender:** the reference accepts `Unlock` only from logind's unique name. [UPSTREAM] A `GDBusProxy` for a well-known name delivers only signals from that name's owner, which gives the same guarantee; check it when building M7.
- **M7, inhibitor descriptor:** it must be close-on-exec. [UPSTREAM] GLib's spawn functions close inherited descriptors by default, so `Gio::Subprocess` children do not inherit it; set `FD_CLOEXEC` anyway, as the reference does. `dbus::Proxy` needs a call variant that returns a Unix fd list.
- **Lock & Suspend timing (M7):** suspend after the lock is shown and acknowledged on every output, or after the lock transition's duration plus 3 s if rendering stalls; with no outputs, at once. Unlocking cancels it. Relying on `PrepareForSleep` with the delay inhibitor alone is bounded by `InhibitDelayMaxSec` (5 s by default), which a long transition can exceed (`shell.mdx:570-574`).
- **Glyphs:** `lock`, `logout`, `player-pause`, `refresh`, `power`, all outline names that exist in `assets/tabler.ttf` (`DS-31`, `DS-32`). `refresh` is also Shelly's rescan glyph in the Wi-Fi and Bluetooth panels (`src/ui/widgets/network/wifi_panel.cpp:67`, `src/ui/widgets/bluetooth/bluetooth_panel.cpp:35`); the reference has the same double use (`src/shell/control_center/tabs/bluetooth_tab.cpp:922`), so it is kept.
- **Sizes come from `DESIGN.md`, not the reference:** tiles 96 px square with a 24 px glyph (`DESIGN.md:199-208`; requirements §4.2 "24 on large buttons"), not 152 × 112 with 28 px. The reference's 5-column cap needs no code: Shelly has at most five actions.
- **Logging:** one info line per action with the backend, `XDG_SESSION_ID` and `USER`, as the reference does; failures logged once (`NFR-07`).

## What to port, by milestone

| Milestone | Work |
|---|---|
| M4 (`4.6`, `4.9`) | Session service: Suspend, Reboot, Shut down through logind (points 2, 3); Log out through uwsm, the backend and the login-session chain (point 4). Backend log-out request for Hyprland, niri, Mango. Panel in Grid and List with the keyboard of points 6 to 10; placement per `SES-04`; Lock insensitive (point 5). Widget with glyph, tooltip and left click. `shelly msg session toggle`. |
| M7 | Lock action and `shelly msg lock`; Suspend through Lock & Suspend (point 1); logind session lookup, `Lock`/`Unlock`, `SetLockedHint`, the sleep `delay` inhibitor and the `PrepareForSleep` handler; Lock hidden or insensitive (point 5); lock-screen session buttons (point 14). |
| M8 | Idle suspend calls the same Suspend entry point (`PWR-12`); built (D223). |

## Resolved in M4

| Point | Decision |
|---|---|
| 1 | D152: plain Suspend until the lock screen (M7) |
| 2, 3 | D152: logind over D-Bus, `Can*` checks; asked as Q35 |
| 4 | D152: uwsm probe asynchronous; the compositor's exit; fall-through to the login-session commands (Q35); Mango through its socket's `dispatch quit` |
| 5 | D152: Lock disabled, "Arrives with the lock screen" |
| 6 to 11, 13 | D153; Shut down's style asked as Q34 |
| 12 | D152: logged once |
| 14 | Left to the lock-screen parity file (M7) |
