# Parity: lock screen

`LOCK-01` to `LOCK-09` and `LOCK-20` to `LOCK-25`; §6.6 of the requirements. The two steps (Cover, Sign-in) are `[NEW]` and specified there in full; everything else is `[REF]` and comes from the reference (`LOCK-07`). Reference: Noctalia v5.5.0 at `../noctalia-main` (`docs/parity/REFERENCE.md`). Read on 2026-11-18.

The parts of the lock that the session actions touch (Lock, Suspend with lock first, logind) were recorded in `docs/parity/session.md` during M4; this file refers to them and does not repeat them.

## Files read

| Short name | Path | Read |
|---|---|---|
| `lock.cpp`, `lock.h` | `src/shell/lockscreen/lock_screen.cpp`, `.h` | in full |
| `surface.cpp`, `surface.h` | `src/shell/lockscreen/lock_surface.cpp`, `.h` | header in full; `.cpp` 740 to 1310 (state, transitions, input, configure), 1309 to 1500 (layout of the background and login panel), `rebuildSessionButtons`, `resolveStatusText`, `resolveSessionActions`, `applyWallpaperTexture` |
| `actions.cpp` | `src/shell/lockscreen/lockscreen_session_actions.cpp` | in full |
| `cover.cpp` | `src/shell/lockscreen/lockscreen_transition_cover.cpp`, `.h` | in full |
| `program.cpp` | `src/shell/render/programs/lockscreen_transition_program.cpp` | in full |
| `types.h` (render) | `src/shell/render/lockscreen_transition_types.h` | in full |
| `pam.cpp` | `src/auth/pam_authenticator.cpp`, `.h` | in full |
| `helper.cpp` | `src/auth/pam_helper_main.cpp` | in full |
| `protocol.h` | `src/auth/pam_helper_protocol.h` | in full |
| `fp.cpp` | `src/auth/fingerprint_authenticator.cpp`, `.h` | in full |
| `copy.cpp` | `src/capture/screencopy_capture.cpp`, `.h` | in full |
| `copyutil.cpp` | `src/capture/screencopy_util.cpp` | orientation helpers |
| `cfg.h` | `src/config/config_types.h` | `LockscreenConfig`, `kLockscreenTransitions` |
| `schema.cpp` | `src/config/schema/config_schema_desktop.cpp`; `ranges.h` | `lockscreenSchema`; ranges |
| `registry.cpp` | `src/shell/settings/settings_registry_security.cpp` | `addLockScreenSettings` |
| `services.cpp` | `src/app/application_services.cpp` | 140 to 165 (DND), 1185 to 1295 (`PrepareForSleep`) |
| `ui.cpp` | `src/app/application_ui.cpp` | 298 to 380 (`initLockScreenAndSession`) |
| `example.toml` | `[lockscreen]` | 259 to 273 |
| `en.json` | `assets/translations/en.json` | `lockscreen.*`, `auth.*`, `settings.schema.lockscreen.*` |
| `meson.build` | root | `pam_service` option and the helper target |

**Not read:** `lockscreen_login_box.cpp` beyond what `surface.cpp` calls (styles of the reference's login-box widget, which belongs to the dropped lock-screen widgets), `lockscreen_widgets_*` (dropped), the media and weather blocks of `surface.cpp` (dropped), the reference's `BlurCache` (Shelly reuses its own blur from M6).

## Settings: `[lockscreen]`

All fifteen keys of `LOCK-07`, with the reference's names, types, defaults and ranges (`cfg.h:613-643`; `schema.cpp:22-41`; `ranges.h`; `example.toml:261-272`).

| Key | Type | Default | Range | What it does | Kept |
|---|---|---|---|---|---|
| `enabled` | bool | `true` | | Locking at all; off makes every lock request do nothing (`lock.cpp:173-178`) and ends a running lock (`lock.cpp:443-447`) | Yes |
| `lock_before_suspend` | bool | `true` | | Lock on `PrepareForSleep` through a logind delay inhibitor (`services.cpp:1196-1253`) | Yes |
| `dnd` | bool | `false` | | Do Not Disturb while locked; the previous state comes back on unlock (`services.cpp:148-161`) | Yes |
| `grace_period_seconds` | int | `0` | 0 to 60 | Passwordless unlock by any key or a pointer move beyond 5 px, for this long after locking (`lock.cpp:611-631`) | Yes |
| `fingerprint` | bool | `true` | | Unlock through fprintd alongside the password (`fp.cpp`) | Yes |
| `allow_empty_password` | bool | `false` | | Enter submits an empty field (`lock.cpp:1464-1470`) | Yes |
| `blurred_desktop` | bool | `false` | | A capture of the desktop, blurred and tinted, as the background (needs wlr-screencopy) | Yes |
| `transition` | list of effects | all twelve | `fade` `wipe` `disc` `stripes` `zoom` `honeycomb` `vortex` `pixel` `diamond` `golden` `melt` `crt` | Pool the lock and unlock animation picks from; empty: none | Yes |
| `transition_duration` | float, ms | `1500` | 100 to 30000, step 100 | Length of the lock and unlock animation | Yes |
| `edge_smoothness` | float | `0.3` | 0 to 1 | Feathering of the transition's edge | Yes |
| `blur_intensity` | float | `0.5` | 0 to 1 | Blur of the background: radius `× 40` texels, three rounds (`surface.cpp:2163-2171`) | Yes |
| `tint_intensity` | float | `0.3` | 0 to 1 | Tint over the background | Yes |
| `tint_color` | colour spec | `"surface"` | palette role or hex | Colour of the tint | Yes |
| `wallpaper` | path | `""` | | An image for the lock screen; empty uses the desktop wallpaper of each output | Yes |
| `monitors` | list of selectors | `[]` | | Outputs that show the lock screen; empty: all. Others show black (`lock.cpp:1220-1265`) | Yes |

Settings page groups, from `registry.cpp:73-260`: **General** (`enabled`, `lock_before_suspend`, `dnd`, `grace_period_seconds`, `monitors`), **Authentication** (`fingerprint`, `allow_empty_password`), **Background** (`blurred_desktop`, `wallpaper` shown only while `blurred_desktop` is off, `blur_intensity`, `tint_intensity`, `tint_color`), **Transition** (`transition`, `transition_duration`, `edge_smoothness`). Every row except `enabled` is shown only while `enabled` is on (`visibleWhen = lockscreenOn`). Labels and descriptions from `en.json` `settings.schema.lockscreen.*`, rewritten in Shelly's voice.

Dropped with their features: `[lockscreen_widgets]` (desktop widgets, §1.3), the "greeter" group (greeter sync, `LOCK-08`), the reference's `pam_service` build option (`LOCK-06` fixes the service name `shelly`).

## Behaviour

### Locking (`lock.cpp:167-263`, `876-904`)

1. With `enabled` off, or without `ext_session_lock_manager_v1`, nothing happens (`lock.cpp:173-193`); the session action raised a notification ("Lock unavailable"), which Shelly replaces by disabling the action (`docs/parity/session.md`, point 5).
2. The grace window starts now, on `CLOCK_BOOTTIME` (`lock.cpp:40-46`, `185-186`).
3. Without a usable output the lock is **deferred** until one appears; a pending "after locked" action (suspend) runs at once (`lock.cpp:194-202`).
4. The desktop is captured on every output that will show the lock screen, through wlr-screencopy on a second Wayland connection, blocking, with a 500 ms deadline for the whole batch (`lock.cpp:1036-1138`; `copyutil.h:15`). Only when `blurred_desktop` is on, or a transition will run.
5. A transition is chosen: none when screens are off, when screencopy is missing or when the pool is empty; otherwise one effect at random with random parameters (`lock.cpp:1140-1210`):

| Effect | Parameters (uniform random) |
|---|---|
| wipe | direction ⌊[0, 4)⌋ |
| disc | centre x, y in [0.2, 0.8) |
| stripes | count round([4, 24)), angle [0, 360) |
| honeycomb | cell [0.02, 0.06), centre |
| vortex | centre |
| pixel | cell [0.02, 0.05), centre |
| diamond | cell [0.0345, 0.069), centre |
| golden | centre, angle |
| melt | angle |
| fade, zoom, crt | none |

   Smoothness is `edge_smoothness`; the aspect ratio is each surface's own. Defaults of the unused parameters: direction 0, centre 0.5, stripes 12, angle 30, cell 0.04 (`types.h`).
6. `ext_session_lock_manager_v1.lock`; a lock surface per output, each starting in the "cover" phase showing the capture unchanged (`surface.cpp:880-901`).
7. On `locked`: hooks run (DND, logind `LockedHint`, idle), every surface starts its enter transition, the fingerprint reader is armed (`lock.cpp:876-904`).
8. The enter transition draws the capture **over** the lock scene with a coverage mask, progress 0 → 1 over `transition_duration` with ease-in-out cubic (`surface.cpp:1239-1265`; `program.cpp`). Input is ignored until it ends (`transitionInputReady`, `surface.cpp:987-989`).

### Unlocking (`lock.cpp:265-348`, `1460-1523`)

- Enter submits; an empty field only with `allow_empty_password`. The password is copied, the field cleared at once, and PAM runs on a thread in the helper (`lock.cpp:1460-1502`). Status "Authenticating…".
- Success: status "Unlocked", every surface runs its exit transition (progress back to 0, so the desktop capture covers the screen again, for `transition_duration × progress`), then `unlock_and_destroy` (`lock.cpp:283-305`). A timer of the duration plus 1 s finishes the unlock if a surface stalls.
- Failure: the PAM message (`pam_strerror`, "Authentication failure") in the error style; the fingerprint reader is armed again (`lock.cpp:1504-1523`).
- A late result after the lock ended or another attempt began is dropped (a generation counter, `lock.cpp:1440-1443`).
- `finished` from the compositor ends everything without a password: the compositor has unlocked (`lock.cpp:906-943`).
- logind's `Unlock` signal unlocks; it is ignored unless sent by logind's own name (`docs/parity/session.md`, "logind").
- Config: turning `enabled` off while locked unlocks (`lock.cpp:443-447`).

### The PAM helper (`pam.cpp`, `helper.cpp`, `protocol.h`)

- A separate executable, started per attempt by fork and exec, no arguments; the password goes over its standard input, the reply comes back on standard output. The helper authenticates **the invoking user only** (`getuid`).
- Wire format (`protocol.h`): shell → helper `u8 version, u32 length, bytes`; helper → shell `u8 version, u8 status, i32 PAM code`. Version 1. Status: Success, Failed, UserUnavailable, StartFailed. At most 64 KiB of password. A version mismatch gets the helper's own version back and exit 2.
- The helper: `pam_start(service, user)`, `pam_authenticate`, then `pam_acct_mgmt` with `PAM_AUTHINFO_UNAVAIL` and `PAM_CRED_INSUFFICIENT` forgiven (an unprivileged locker cannot read the shadow database), then `pam_setcred(PAM_REFRESH_CRED)` whose failure is ignored. The conversation answers the first `PROMPT_ECHO_OFF` with the password and refuses a second one (a module that re-prompts would loop), answers `PROMPT_ECHO_ON` with "", ignores info and error messages.
- The shell: the helper next to its own binary wins over the installed one; `NOCTALIA_PAM_HELPER_PATH` overrides both. A helper that is missing, crashes, answers with the wrong version, or exits with a code that disagrees with its status counts as "PAM start failed". **No timeout**: the reading thread waits for ever.
- Secrets are wiped with a volatile loop after use (`lock.cpp:1555-1561`; `helper.cpp`).

### Fingerprint (`fp.cpp`)

fprintd over the system bus: `Manager.GetDefaultDevice`, `Device.Claim("")`, `VerifyStart("any")`; `VerifyStatus(result, done)` signals, accepted only from fprintd's owner; `finger-present` → "Reading fingerprint…". Match → unlock. `verify-no-match` and `verify-unknown-error` re-arm after 250 ms, at most 3 times, then "Fingerprint disabled (too many attempts)". Retry, swipe-too-short, not-centered, remove-and-retry show their message and keep verifying. `verify-disconnected` stops for this lock. A `ClaimDevice` error from `VerifyStart` (claim lost over suspend) recreates the device and claims once more. On `PrepareForSleep(true)` nothing is sent to fprintd; on resume verification restarts. Stopped while a password is checked; `Release` when the lock ends. Messages (`en.json` `auth.fingerprint.*`): "Place your finger on the reader", "Reading fingerprint…", "Fingerprint did not match", "Please scan your fingerprint again", "Swipe was too short, try again", "Center your finger and try again", "Remove your finger and try again", "Fingerprint reader disconnected", "Fingerprint authentication error", "Fingerprint disabled (too many attempts)". A fingerprint status never replaces a password the user is typing.

### Status line (`surface.cpp:2072-2091`)

In order: an error (wrong password, fingerprint error) → "Caps Lock is on" → the current status (authenticating, fingerprint prompts) → the hint "Type your password and press Enter.". Escape on a non-empty field clears it and says "Password cleared" (`lock.cpp:572-578`).

### Background (`surface.cpp:1309-1441`, `2120-2200`)

- Blackout outputs (not in `monitors`): opaque black, nothing else, no transition (`surface.cpp:1318-1356`).
- Otherwise: the image (`lockscreen.wallpaper`, else the output's desktop wallpaper while `[wallpaper] enabled`, else none) with the wallpaper's fill mode, coverage and fill colour; the fill colour, when the wallpaper has none, is opaque black so the lock surface is never transparent (`lock.cpp:52-61`). Blur: the image texture blurred at the surface's buffer size, radius `blur_intensity × 40`, three rounds. Tint: `tint_color` at `tint_intensity` over everything.
- With `blurred_desktop` and a capture: the capture, blurred and tinted the same way, in place of the wallpaper.
- The background follows wallpaper changes while locked unless `lockscreen.wallpaper` is set (`lock.cpp:463-472`).

### Session buttons (`actions.cpp`; `surface.cpp:1759-1868`)

The session panel's rows minus `lock` (and `lock_and_suspend` when a plain `suspend` row is shown); when nothing remains, the default rows. Each a small button with glyph (16) and label (caption size) in a row under the field. Clicking runs the action as the panel would.

### Sleep (`services.cpp:1196-1294`)

`lock_before_suspend` holds a logind `delay` inhibitor for `sleep`. `PrepareForSleep(true)`: grace revoked; lock (or keep the lock), and release the inhibitor once every surface has acknowledged its revealed frame, or after the transition plus 3 s (`lock.cpp:761-794`). `PrepareForSleep(false)`: take the inhibitor again; force a repaint; revoke grace again (`lock.cpp:638-646`). Shelly's own Suspend with lock first: lock, wait until shown, then suspend (`docs/parity/session.md`, point 1).

### Other hooks

- While the lock is active the wallpaper slideshow holds (`ui.cpp:303-309`).
- logind `SetLockedHint` on lock and unlock; the ScreenSaver `ActiveChanged` signal (built in M8 with the ScreenSaver service of `PWR-10`, D224).
- Panels: closed before the capture so they are not in it (`docs/parity/session.md`, "Running an action", 3).

## Points to decide

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | `LOCK-20`, `ARCH-24`; gtk4-layer-shell | Own `ext-session-lock-v1` client | **gtk4-layer-shell's session-lock API** (`GtkSessionLockInstance`), one GTK window per monitor, assigned in the `monitor` signal (fired inside `lock()` for every monitor and later for each new one). A **new instance for every lock**: v1.3.0 never clears its `failed` flag, so an instance that failed once cannot lock again. Ubuntu's `libgtk4-layer-shell-dev` 1.3.0 ships the library's session-lock symbols but not `gtk4-session-lock.h`; Shelly declares the API itself when the header is missing (the declarations of upstream's header, checked against the library's symbols and its GIR). |
| 2 | `LOCK-07` transitions and `blurred_desktop`; `ARCH-21`; `NFR-01` | Blocking capture on a second Wayland connection | **wlr-screencopy on GDK's connection, asynchronous**, one frame per output, the whole batch bounded by the reference's 500 ms; the lock request waits for it. Pixels are converted and oriented on a worker. Without the protocol: no transitions and no desktop background, exactly as the reference. The output's transform comes from wlr-output-management (D129); without it the capture is taken as unrotated. ext-image-copy-capture is not used (the reference does not). |
| 3 | `LOCK-24` | Panels closed "for capture"; toasts and OSD stay in the capture | **Before the capture, panels close and toasts and the OSD hide**, then two frames (50 ms) pass, so no notification content is in the image that covers the screen during the transition. They stay hidden until the session is unlocked. Notifications still arrive and go to history. IPC toggles while locked answer "The session is locked". |
| 4 | `LOCK-01`–`LOCK-04` (`[NEW]`) | One login panel, always visible | Two steps per lock window. **Cover**: the clock at display size as `%H:%M` in the bar clock's time zone (its own format, not `widget.clock.format`: D267), the date (`%A, %B %-d`) at heading size. **Sign-in**: photo, name, field, feedback line, session buttons. Any key except Escape, a click, a scroll or a touch moves to Sign-in: the cover slides up 32 px and fades while Sign-in fades in (180 ms, `--shelly-motion-popup`); instant with GTK's animations off. A printable key that caused the move goes into the field. Escape clears a non-empty field ("Password cleared"), else returns to Cover. 30 s without input returns to Cover (paused while a password is checked; a fresh result restarts it). |
| 5 | `LOCK-06`, `ARCH-04`, `NFR-01` | Helper per attempt, a blocking thread, no timeout | Helper per attempt, **no thread**: the shell spawns it with GLib, passes one end of a socket pair as its standard input and output, sends the password with `MSG_NOSIGNAL` (no `SIGPIPE`), and reads the reply from the main loop. **A helper that has not answered after 15 s is killed** and the attempt fails ("Authentication timed out"). The helper's own logic is the reference's, with the service fixed to `shelly`. **The reply carries the message text** (`pam_strerror` in the helper), so the shell never links libpam: version 1 of Shelly's own protocol adds `u16 length, bytes` after the PAM code. The helper next to the binary wins over the installed one; no environment override (one fewer way to swap the helper). |
| 6 | `LOCK-23` | `std::string` copies wiped with a volatile loop | The field is a `GtkText` on a `GtkPasswordEntryBuffer` (memory locked against swapping, wiped when freed). The text is read straight from the buffer, written to the helper's socket in the same call, the one copy wiped at once, and the field cleared. Nothing logs it; no copy outlives the attempt. |
| 7 | `LOCK-25`, `ARCH-24` | No popups (own toolkit) | `GtkText` would open a context menu (right click, long press, Menu key) and an emoji chooser (Ctrl+.): both are popovers. Right and long presses are claimed before the field sees them, and its `menu.popup` and `misc.insert-emoji` actions are disabled. No widget on a lock window has a tooltip. The session buttons carry glyph **and** label (an icon-only button would need a tooltip, `DS-41`), as the reference's do; `DESIGN.md`'s icon buttons are amended. |
| 8 | `LOCK-02` "session action buttons the reference shows" | Panel rows minus `lock`; defaults when none remain | From `widget.session.actions` minus `hidden_actions` minus Lock (session.md point 14). **No fallback to the defaults**: in Shelly every action always has a row (D22), so an empty list means the user hid them. An action logind refuses is insensitive (no tooltip, `LOCK-25`). Suspend from the lock screen is a plain suspend: the session is already locked. |
| 9 | `LOCK-05` | No photo or name (the reference shows the login name in its box) | AccountsService `FindUserById(uid)` → `IconFile` (when the file exists) and `RealName`, followed live; else `~/.face`; else the `user` glyph. Name: `RealName`, else GECOS up to its first comma, else the login name. The proxy never starts AccountsService (`NFR-04`). The photo is decoded on a worker at 96 px × scale. |
| 10 | `LOCK-21` vs `LOCK-07` "fingerprint", "logind lock and unlock signals" | fprintd's verification and logind's `Unlock` both unlock without PAM | **Kept, as `LOCK-07` names both**, and recorded as a question: they are unlock paths outside PAM. fprintd's own PAM module verifies the same way; logind sends `Unlock` only on behalf of a caller polkit allowed (`loginctl unlock-session`). Signals are accepted only from the name's current owner. |
| 11 | `LOCK-22` | No marker; a crashed lock is left to the compositor | **`$XDG_RUNTIME_DIR/shelly-locked`**, made when a lock is requested and removed when the session unlocks through Shelly or the compositor. A failed lock removes it, unless it was there before (a relock after a crash). At start-up, when it exists, the shell locks **before it builds any other surface**: bars, wallpaper, toasts and OSD are made only once the compositor answers `locked` or `failed`. Without `XDG_RUNTIME_DIR` there is no marker (logged once). The file is created and removed synchronously: it is on tmpfs and takes microseconds, and it must exist before the shell can die. |
| 12 | `LOCK-07` "per-output surfaces", `MON-01` | Surfaces follow output hot-plug; a deferred lock waits for an output | gtk4-session-lock fires `monitor` for a monitor plugged in while locked (a window is made for it) and destroys the window of one unplugged. A lock with no monitor at all still locks (the protocol allows it) and waits for one; no deferral needed. Keyboard focus: the compositor picks the lock surface. Every lock window forwards keys typed into it to the **one window that holds the password**: the last non-blackout window that had focus. Other windows mirror the step, the status and the number of characters (placeholder characters, never the password). When focus moves to another lock window the text moves with it, buffer to buffer. |
| 13 | `LOCK-07` "skips transitions when screens are off" | The compositor platform reports output power | The rule is built (`lock(Instant)`), but nothing in M7 knows screen power: it arrives with the idle service (M8, `PWR-11`, `PWR-17`), which calls it. **M8:** the idle service tells the lock service while it holds the screens off, and every lock then is instant (D222). |
| 14 | `LOCK-03`, §4.2 reduced motion | Animates regardless | With GTK's animations off (`gtk-enable-animations`) the lock and unlock transitions are skipped and the step change is instant (as D189 for the wallpaper). The desktop is then not captured unless `blurred_desktop` needs it. |
| 15 | `LOCK-07` background | Blurs the image texture, then samples it with the fill mode | Reuse M6's backdrop pass (D193): the frame (image with fill mode and fill colour) is drawn, blurred (`blur_intensity × 40` texels, three rounds) and tinted (`tint_color`, `tint_intensity`) offscreen once, and copied each frame. For `crop` and `stretch` the result is the same; for `fit` and `center` the fill's edge is blurred too. `span` is drawn as `crop` (each lock window covers one output). Without GL: GTK draws the image with its own blur and the tint, and there is no transition. |
| 16 | `LOCK-07`: background fill | Opaque black when the wallpaper has no fill colour | Shelly's `wallpaper.fill_color` always has a value (D183, default `surface`); it is drawn opaque. |
| 17 | `LOCK-09` triggers | IPC, panel, idle, logind `Lock`, sleep | `shelly msg lock` (`IPC-01`; answers "Locking is not available: …" with status 1 when it cannot), the session panel's Lock, logind's `Lock` signal, `PrepareForSleep` with `lock_before_suspend`, and Suspend with lock first. The idle path is M8 (`PWR-17`). |
| 18 | Ready for sleep | All surfaces acknowledged their revealed frame | A lock window is **shown** once its enter transition has ended (or at once without one) and a frame was painted after that (`GdkFrameClock::after-paint`). The suspend that waits for the lock, and the release of the sleep inhibitor, wait for every window, at most the transition's length plus 3 s. |
| 19 | Grace period | Any key, or a pointer move beyond 5 px from where it entered | Same, on `CLOCK_BOOTTIME`, evaluated afresh on every event. Revoked by `PrepareForSleep(true)`, by the resume, and by Suspend with lock first. A click also counts as input (it is input, as a key is). |
| 20 | Keyboard layout chip, password reveal button, login button, media and weather blocks, lock-screen shortcuts, wake-key guard | Present | **Dropped.** The layout indicator is a non-goal (§1.3, D46); `LOCK-02` lists the sign-in contents and they are not among them; MPRIS is a non-goal; shortcuts are dropped by `LOCK-08`, and the wake-key guard exists only for them. Enter submits. |
| 21 | Caps Lock (`TEST-04`) | Seat's lock-key state | GDK's keyboard device (`caps-lock-state`), followed live; no polling. |
| 22 | `LOCK-20`: "lock actions are disabled" | Notification "Lock unavailable" | Lock in the session panel is hidden while `enabled` is off and insensitive without the protocol (session.md point 5); `shelly msg lock` answers with the reason; the Lock Screen page shows its rows disabled with "This compositor cannot lock the screen (ext-session-lock-v1 is missing)" (`SET-15`). The transition and Desktop capture rows are disabled without wlr-screencopy. |

### How the points were settled

Built in M7 as proposed, with the decisions in `docs/DECISIONS.md`: points 1 (D199), 2 (D201), 3 (D202), 4 (D209), 5 (D205), 6 and 7 (D206, D211), 8 (D211), 9 (D212), 10 (D207), 11 (D204), 12 (D210), 13 and 14 (D203), 15 and 16 (D213), 17 and 18 (D214), 19 (D208), 20 (dropped as proposed), 21 (D209), 22 (D216). Questions for the owner: Q49 to Q54.

Found while testing, not foreseen here (D200): gtk4-layer-shell turns any surface its process creates while it holds a lock into a stub that never shows, also after the unlock, and it emits `unlocked` before it lets go of the lock. So no surface but a lock surface is made while locked: the end of a lock is reported from the main loop afterwards, bars and wallpapers hold back new surfaces (an output plugged in while locked gets its bar after the unlock), and the relock of point 11 makes the shell's surfaces once it is over rather than once it is locked.

Also decided while building: turning `enabled` off while locked does not unlock, unlike the reference (D207, Q50); returning to the Cover after 30 s clears what was typed (D209, Q54).

## Dropped, and why

| Reference feature | Why |
|---|---|
| `[lockscreen_widgets]`, the widget editor and its IPC | Desktop widgets are a non-goal (§1.3) |
| Media block (MPRIS) and its keys | MPRIS is a non-goal (§1.3) |
| Weather block | Not in `LOCK-01` or `LOCK-02` |
| Keyboard layout chip and cycling | Keyboard-layout indicator is a non-goal (§1.3) |
| Lock-screen shortcuts for session actions, wake-key guard | `LOCK-08` |
| Greeter sync | `LOCK-08` |
| Password reveal and login buttons | Not in `LOCK-02`; icon-only buttons would need tooltips (`LOCK-25`) |
| `pam_service` build option, `NOCTALIA_PAM_HELPER_PATH` | `LOCK-06` fixes the service name `shelly`; point 5 |
| The "Lock unavailable" notification | Lock is disabled where it cannot work (point 22) |
| ScreenSaver `ActiveChanged` | Built in M8 with the ScreenSaver service (`PWR-10`, D224) |

## Edge cases to test (`TEST-04` and more)

- Wrong password: the field shakes and empties, the PAM message shows; the next attempt works. Empty password: Enter does nothing, unless `allow_empty_password`.
- Caps Lock: "Caps Lock is on" while it is on, on both steps of the next attempt.
- Monitor plugged in while locked: a lock window appears on it. Unplugged: its window goes, the others stay; with the password window unplugged, the text moves to another window.
- Suspend and resume while locked: still locked; grace revoked; the field works after resume.
- Kill the shell while locked: the session stays locked (the compositor's doing); restarting the shell locks again before any bar appears, and the password unlocks.
- Lock with no screencopy, with an empty pool, with GTK's animations off: no transition.
- Helper missing, crashing, hanging (killed after 15 s), answering garbage: the attempt fails, the session stays locked.
- `enabled` off while locked: unlocks. `monitors` naming a missing output: every output shows the lock screen.
- Toasts and OSD do not appear while locked; a notification that arrives is in history afterwards. Panels cannot open; IPC toggles answer "The session is locked".
- Right click and long press on the field, Menu key, Ctrl+.: no popover.
- `dnd`: Do Not Disturb on while locked, back to what it was after.
