# Open questions

Points that need the owner's answer (`SCOPE-03`). Each says what Shelly does until then. Answered questions move to `docs/DECISIONS.md`.

Everything raised during M0 was answered on 2026-11-16 (D31 to D58).
Everything raised during M1 and M2 (Q9 to Q17) was answered on 2026-11-17 (D113 to D121).

## Not yet verified

| # | Topic | State |
|---|---|---|
| V1 | **M1's exit criterion: "a usable bar on Hyprland, niri and Mango".** | Not met on real compositors: none of the three can run on this machine. What was verified, and how, is in `docs/TESTING.md`. The backends were built from the parity files and tested against fake compositors; the first run on each real compositor is the remaining check. |
| V2 | **`AW-06` commands** | Hyprland's response to the foreign-toplevel `set_maximized`, niri's `MaximizeColumn` and `CloseWindow`, and Mango's `togglemaximizescreen` and `killclient` are taken from the protocols and upstream documentation, not from the reference, and are untried (D63). |
| V3 | **`DS-04` for the clock** | Tabular figures only. A format with day or month names still changes width (D84). |
| V4 | **M2's exit criterion: "every setting that exists so far is editable live and searchable".** | Met in a headless sway session with the shell running on the generic backend (`docs/TESTING.md`, M2): every control type was used from Settings and the bar followed within a second (height, colour, lanes by drag and by keyboard, font family and size through to GSettings). Not every key was changed from Settings one by one; the bar's response to each key was checked in M1 by editing the file, and Settings writes the same file. A unit test checks that every built setting is searchable. Not tried on Hyprland, niri or Mango; Settings itself does not depend on the compositor, but the bar's live response does (V1). |
| V5 | **The remembered window size when tiled or maximized** (D105) | Checked with a floating window in sway only. |

## Work left over (not questions)

| # | Topic | State |
|---|---|---|
| T1 | Row descriptions on two lines (D37) | Two-line wrapping is seen on the Settings pages (Bar › Colour; most rows at the 720 px minimum width). No description has been long enough to reach the ellipsis and its tooltip at any width tried. |
| T2 | Check `docs/parity/network.md` against the local checkout | Still to do, with the network service (M3, task 3.4). |
| P1 | Linux environment | WSL (Ubuntu 26.04), headless sway. Hyprland, niri and MangoWM are not installed; see V1. |
