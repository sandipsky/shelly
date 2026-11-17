# Open questions

Points that need the owner's answer (`SCOPE-03`). Each says what Shelly does until then. Answered questions move to `docs/DECISIONS.md`.

Everything raised during M0 was answered on 2026-11-16 (D31 to D58).

## M1: decisions to confirm

M1 is built as decided in D59 to D85. These are the ones that go against the reference or read a requirement one way where another reading is possible. Each is built and cheap to change.

| # | Decision | The other way |
|---|---|---|
| Q9 | **D73: scrolling over the workspaces moves one workspace per wheel notch** (`DS-43`). | The reference moves once per scroll *gesture*, so a quickly spun wheel moves one workspace, not six. §4.5 says both "one wheel notch is one step" and "step sizes follow the reference". |
| Q10 | **D82: the clock's tooltip shows the full date by default** (`{:%A, %B %d, %Y}`). | The reference has no clock tooltip unless one is configured; `CLK-01` says its defaults are the reference's. |
| Q11 | **D76: Pills without labels are small dots**; with labels they are one-glyph circles. | Always one-glyph circles, as the reference's `regular` style. |
| Q12 | **D80: the active-window title is cut at 34 characters, with no minimum width.** | The reference keeps the widget at least 80 px wide, so neighbours do not jump when a short title appears. |
| Q13 | **D63: maximize is a column on niri** (`MaximizeColumn`). | niri also has "maximize to the screen edges" on recent releases. |

## Not yet verified

| # | Topic | State |
|---|---|---|
| V1 | **M1's exit criterion: "a usable bar on Hyprland, niri and Mango".** | Not met on real compositors: none of the three can run on this machine. What was verified, and how, is in `docs/TESTING.md`. The backends were built from the parity files and tested against fake compositors; the first run on each real compositor is the remaining check. |
| V2 | **`AW-06` commands** | Hyprland's response to the foreign-toplevel `set_maximized`, niri's `MaximizeColumn` and `CloseWindow`, and Mango's `togglemaximizescreen` and `killclient` are taken from the protocols and upstream documentation, not from the reference, and are untried (D63). |
| V3 | **`DS-04` for the clock** | Tabular figures only. A format with day or month names still changes width (D84). |

## Work left over (not questions)

| # | Topic | State |
|---|---|---|
| T1 | Row descriptions on two lines (D37) | Compiles, and the suite passes. In the gallery every row's description fits on one line at its width, so the two-line case has not been seen yet; it will be on the Settings pages (M2). |
| T2 | Check `docs/parity/network.md` against the local checkout | Still to do, with the network service (M3, task 3.4). |
| P1 | Linux environment | WSL (Ubuntu 26.04), headless sway. Hyprland, niri and MangoWM are not installed; see V1. |
