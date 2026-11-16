# Open questions

Points that need the owner's answer (`SCOPE-03`). Each says what Shelly does until then. Answered questions move to `docs/DECISIONS.md`.

**No question is open.** Everything raised so far was answered on 2026-11-16; see D31 to D58 in `docs/DECISIONS.md`. `docs/requirements.md` was edited to match.

## Work left over (not questions)

| # | Topic | State |
|---|---|---|
| T1 | Build the Row change (D37) | `src/ui/components/row.cpp` now wraps a description to two lines. It was edited on a machine without the Linux build environment and has not been compiled, tested or seen in the gallery. Run `meson compile -C build && meson test -C build`, then check the rows in `shelly-gallery`. |
| T2 | Check `docs/parity/network.md` against the local checkout | It was written from the upstream v5.5.0 tag, because `../noctalia-main` was not on the machine used. Compare once, and read the rest of `network_manager_service.cpp` when the service is ported (task 3.4). |
| P1 | Linux environment | The build and tests run in WSL (Ubuntu 26.04) under a headless sway session. Hyprland, niri and MangoWM are not installed there; they are needed from M1. |
