# Open questions

Points that need the owner's answer (`SCOPE-03`). Each says what Shelly does until then. Answered questions move to `docs/DECISIONS.md`.

The seven ★ questions of §11 in the requirements (system font scope, network panel, battery widget on desktops, calendar scope, history encryption, power timeouts and lock timer, tray and media exclusion) are still unanswered too. Everything is being built as §11 assumes.

## Found during M0

### Q1 — Which commit of Noctalia is the reference?

`../noctalia-main` is a source archive without `.git`. Its `VERSION` file says 5.5.0, which is all `docs/parity/REFERENCE.md` can record. `REF-01` asks for an exact tag or commit.

**Until answered:** treated as the v5.5.0 release.
**To resolve:** tell me the tag or commit the archive was downloaded from, or replace the folder with a git clone.

### Q2 — The icon font calls itself "noctalia-tabler-icons"

`assets/tabler.ttf` is byte-identical to the font inside the Noctalia checkout, and the family name stored in the file is `noctalia-tabler-icons`. `REF-22` says no Noctalia names in Shelly's UI or assets. The name is never shown to a user, but it is in a shipped asset and in the generated glyph table.

**Until answered:** the file is used as supplied. Nothing in the code depends on the name: the build reads it from the font.
**Options:** keep it (MIT allows it); or replace the file with an upstream Tabler Icons webfont build, which also records a Tabler version for `THIRD_PARTY_NOTICES.md`. Replacing it is a drop-in change. I will not rename or replace the file without your say.

### Q3 — Where does `assets/settings.svg` come from, and under what licence?

It looks like the GNOME Settings application icon. If it is, it carries a GNOME licence with attribution terms, and using another project's recognisable application icon for Shelly Settings may not be what you want.

**Until answered:** used as the application icon, as you asked; marked "not yet confirmed" in `THIRD_PARTY_NOTICES.md`.
**To resolve:** the source and licence of the file, or a different icon.

### Q4 — `WS-16`: the reference has no urgent flash

`WS-16` says a workspace with an urgent window "flashes exactly as in the reference (timing, easing, what stops it). Copy the behaviour; do not approximate it." The survey of the v5.5.0 workspaces widget found no flash, blink or pulse: an urgent workspace is drawn in `urgent_color` and that is all.

**Until answered:** nothing is built for it; to be re-checked when `docs/parity/workspaces.md` is written (M1).
**Options:** drop the flash (urgent colour only, as the reference really does); or specify one (period, easing, and what stops it), which would make it `[NEW]`.

### Q5 — `LOCK-06`: PAM on a worker thread, or in a helper process as the reference does?

The requirements put PAM on a worker thread inside the shell. The reference forks a separate helper executable for it. A helper keeps PAM modules, which are third-party code loaded into the process, out of the shell, and can be killed if a module hangs. It also means a third executable to build and install, which §3.2 and `BLD-04` do not list.

**Until answered:** nothing built; M7. The requirements' wording (worker thread) stands.
**To resolve:** which of the two. Worth deciding before M7 starts, since it is security-critical.

### Q6 — `WS-15` names a dropdown group "Noctalia"

`WS-15` lists the colour dropdown's two groups as "Noctalia" and "GNOME". `REF-22` forbids Noctalia names in the UI.

**Until answered:** the first group is headed "Palette" (D30).

### Q7 — Row descriptions are one line

`SET-04` gives a row "an optional one-line description". Some settings need a sentence to be understood (the Height row: "Thickness of the bar: its height at the top or bottom, its width at the left or right."), which is cut off with an ellipsis in a narrow window. The full text is then shown as a tooltip.

**Until answered:** one line with an ellipsis, as specified.
**Option:** allow descriptions to wrap to two lines.

### Q8 — The design document needs your agreement

The exit criteria of M0 include "the design document is agreed by the owner" (`DS-51`). `docs/design/DESIGN.md` is written and the gallery shows the components it describes. M1's UI work should not start before you have looked at both.

One part of `DS-50` is not done: the study of other well-regarded shells and setups (Caelestia, DankMaterialShell, end-4's dotfiles, r/unixporn). The document says what was studied and what was not.

## Carried over from the plan

| # | Topic | State |
|---|---|---|
| P1 | Linux environment | The build and tests run in WSL (Ubuntu 26.04) under a headless sway session. Hyprland, niri and MangoWM are not installed there; they are needed from M1. |
| P5 | Domain for the application IDs | Still the placeholders `io.shelly.Shell` and `io.shelly.Settings` (D28). |
