# Shelly

A lean desktop shell for Wayland compositors (Hyprland, niri, MangoWM), inspired by Noctalia v5. C++20, GTK4 through gtkmm-4.0 (no libadwaita), gtk4-layer-shell, Meson, TOML config. Two executables: `shelly` (shell and CLI) and `shelly-settings`, both linking a static `libshelly-core`.

**`docs/requirements.md` is the specification and defines scope.** Read the relevant section before working on anything. If something is not written there, it is not part of Shelly.

Two companion documents sit beside it; the requirements win where they disagree:

- `docs/ARCHITECTURE.md` — processes, layers, config flow, services, surfaces, threading.
- `docs/IMPLEMENTATION_PLAN.md` — prerequisites and the ordered task list for milestones M0 to M9.

## Status

Pre-M0: the repo holds only `docs/requirements.md`. There is no `meson.build` yet, so the commands below are the planned workflow (`BLD-01`), not something that runs today. Update this file as soon as they do.

## Assets supplied by the owner

- `assets/tabler.ttf` — the Tabler Icons font for all UI glyphs (`DS-30`). It carries glyph names, so the build-time name table (`DS-31`) can be generated from the font itself. It contains both outline and `-filled` glyphs; use outline only (`DS-32`).
- `assets/settings.svg` — the application icon for `shelly-settings` (desktop entry and window icon). It is a full-colour app icon, not a UI glyph.

The requirements name `data/fonts/tabler-icons.ttf` (`DS-30`, §3.4). The files stay where the owner put them; the build reads them from `assets/`. Do not rename, move or replace them without asking.

## Commands

```sh
meson setup build                 # configure (once)
meson compile -C build            # build
meson test -C build               # unit tests
meson install -C build            # install

shelly --check-config             # validate config.toml, with line numbers
shelly --verbose                  # debug logging, one log domain per service
shelly msg <launcher|clipboard|session|wallpaper> toggle
shelly msg lock
shelly msg settings
```

Not decided yet; fill in when M0 lands:

- Paths of the built executables and of the dev-only `shelly-gallery` inside `build/`.
- Name of the environment variable that overrides the data directory so both executables run uninstalled (`BLD-02`).
- Name of the Meson option that enables sanitizers (`BLD-03`).
- Test framework: Catch2, doctest or GoogleTest (pick one, record it in `docs/DECISIONS.md`).

Shelly is Linux and Wayland only. It cannot be built or run on Windows natively; use a Linux machine, VM or WSL with a nested compositor (`TEST-03`).

## Rules that apply to every change

- **Scope guard (`SCOPE-01`).** Do not add settings, widgets, sidebar entries, panels, IPC commands or dependencies that the requirements do not list, even when Noctalia has them. §1.3 lists the explicit non-goals.
- **Reference first (`SCOPE-02`).** Noctalia v5 lives in a sibling folder (for example `../noctalia`; identify it by `ARCHITECTURE.md`, `example.toml`, `meson.build`). It is read-only: never modify it, depend on it at build time, or vendor it wholesale. The local checkout beats the online docs and this spec for `[REF]` details.
- **Parity before code (`REF-10`).** For each `[REF]` feature, write `docs/parity/<feature>.md` (files read, every setting with key, type, default and range, edge cases, what was dropped and why) and implement against it.
- **Ask instead of guessing (`SCOPE-03`).** Unresolved points go in `docs/OPEN_QUESTIONS.md`; decisions taken go in `docs/DECISIONS.md` with a one-line rationale.
- **Milestone order (`SCOPE-04`).** Work through §10 in order (M0 to M9) and meet each exit criterion before starting the next.
- **Cite requirement IDs** (`BAR-03`, `LOCK-20`, …) in commits, TODOs, tests and questions.
- **Tags.** `[REF]` = copy Noctalia's behaviour, keys and defaults. `[NEW]` = specified in full in the requirements. `[ASSUMED]` = build as written but keep it cheap to change (§11).
- **No calls to `noctalia.dev` or `api.noctalia.dev` (`REF-20`).** The only network traffic is Open-Meteo, and only once a location is set. No Noctalia names, logos or wallpapers in the UI or assets (`REF-22`). Keep MIT notices on ported code and maintain `THIRD_PARTY_NOTICES.md` (`REF-21`).

## Architecture

Dependencies point downwards only (§3.3):

```
ui/          bar, widgets, panels, toasts, OSD, launcher, lock screen, wallpaper
services/    state + signals, no widgets
compositor/  CompositorBackend + hyprland / niri / mango / generic
core/        config, tokens, glyphs, utilities (no GTK widgets, unit-testable)
```

- Widgets never touch D-Bus, sockets or Wayland protocols; they go through a service (`ARCH-10`).
- Every setting is declared once in the schema table in `core/`. Validation, Settings search, reset-to-default and `docs/CONFIG.md` are generated from it (`CFG-02`). Every setting applies live (`CFG-06`).
- All colours, sizes, radii and durations come from the tokens in `data/css/tokens.css`, mirrored in `core/`. No hard-coded values (`DS-10`). Shared components are built once in `ui/components/` and reused, including in Settings (`DS-20`).
- The main loop never blocks on I/O (`NFR-01`). A missing or crashing peer never crashes the shell (`NFR-04`).
- Warnings are errors; tests run clean under ASan and UBSan (`NFR-08`).

GTK4 and Wayland traps are listed in §3.5 (`ARCH-20` to `ARCH-27`). Read them before touching layer-shell linking, extra Wayland protocols, rotated text, shaders, lock surfaces or clipboard history.

## Definition of done

§9 has the full list. In short: works on Hyprland, niri and Mango or degrades cleanly; settings are in the schema, editable live and searchable; only shared tokens and components are used and the `DS-53` checklist passes; `[REF]` parity file is complete; tests exist where §9 asks; nothing outside the requirements was added.
