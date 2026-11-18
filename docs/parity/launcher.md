# Parity: Launcher and Launcher widget

Parity record for the launcher (`LCH-01` to `LCH-08`) and the bar's Launcher widget (`LW-01` to `LW-04`), written before any code (`REF-10`). It covers the application provider (collection, matching, ranking, usage boost), launching, the panel in the Simple layout with the reference's `app_grid`, the calculator provider, the `[shell.launcher]` keys, the widget, and how the reference opens the launcher over IPC. Reference version: Noctalia **5.5.0**. Everything `LCH-08` excludes is listed under "Dropped" and was read only far enough to know what it is.

## Source

Read from the local checkout `../noctalia-main` (`VERSION` = 5.5.0, D31) on 2026-11-17. Paths are relative to that checkout. Short names used in the citations:

| Short name | File |
|---|---|
| `app.cpp`, `app.h` | `src/launcher/app_provider.cpp`, `.h` |
| `provider.h` | `src/launcher/launcher_provider.h` |
| `fuzzy.cpp`, `fuzzy.h` | `src/launcher/fuzzy_match.cpp`, `.h` |
| `match.c`, `match.h`, `bonus.h`, `fzy/config.h` | `third_party/fzy/src/match.c`, `third_party/fzy/include/fzy/match.h`, `third_party/fzy/src/bonus.h`, `third_party/fzy/config.h` |
| `usage.cpp`, `usage.h` | `src/launcher/usage_tracker.cpp`, `.h` |
| `math.cpp`, `math.h`, `math_test` | `src/launcher/math_provider.cpp`, `.h`; `tests/math_provider_test.cpp` |
| `entry.cpp`, `entry.h` | `src/system/desktop_entry.cpp`, `.h` |
| `launch.cpp`, `launch.h`, `launch_test` | `src/system/desktop_entry_launch.cpp`, `.h`; `tests/desktop_entry_launch_test.cpp` |
| `terminal.cpp` | `src/system/terminal_launch.cpp` |
| `process.cpp`, `process.h` | `src/system/process.cpp`, `.h` |
| `panel.cpp`, `panel.h` | `src/shell/launcher/launcher_panel.cpp`, `.h` |
| `types.h`, `types.cpp` | `src/config/config_types.h`, `.cpp` |
| `schema.cpp` | `src/config/schema/config_schema_shell.cpp` |
| `pm.cpp` | `src/shell/panel/panel_manager.cpp` |
| `ui.cpp` | `src/app/application_ui.cpp` |
| `lw.cpp`, `lw.h`, `lw_def.cpp` | `src/shell/bar/widgets/launcher_widget.cpp`, `.h`, `launcher_widget_definition.cpp` |
| `bar_widget.cpp` | `src/shell/bar/widget.cpp` (common widget behaviour) |
| `launcher.mdx`, `lw.mdx` | `docs/user/launcher/index.mdx`, `docs/user/bar/widgets/launcher.mdx` |

| File | Read | What it holds |
|---|---|---|
| `app.cpp`, `app.h`, `provider.h` | in full | Scoring, result building, activation |
| `fuzzy.cpp`, `fuzzy.h`; `third_party/fzy/` (all five files) | in full | The fuzzy scorer |
| `usage.cpp`, `usage.h` | in full | Usage counts and recent list |
| `math.cpp`, `math.h`, `math_test` | in full | Calculator |
| `entry.cpp`, `entry.h` | in full | Desktop-entry scan, filters, cache |
| `launch.cpp`, `launch.h`, `launch_test`, `terminal.cpp`, `terminal_launch.h` | in full | Exec handling, terminal wrapping, D-Bus activation |
| `process.h`; `process.cpp` | in full; lines 56-66, 552-689, 834-840, 877-888, 1044-1057 | Detached start |
| `lib/wayland/wayland_connection.cpp` | 815-858 | Activation token |
| `src/compositors/compositor_platform.cpp` | 729-733, 1667-1676 | Token wrapper; Hyprland output focus before a launch |
| `panel.h` | in full | |
| `panel.cpp` | 1-664, 1468-2270, 2311-2890, 3258-3468, 3640-3867 | Constants, list row, grid tile, sizes, `create()`, grid/list switch, open/close, key routing, query merging, empty states, activation, keyboard |
| `types.h` | 940-955, 1125-1255, 1350, 1376-1377, 1634-1651 | Defaults |
| `types.cpp` | 161-197 | Default key chords |
| `schema.cpp`; `src/config/schema/ranges.h` | 100-191, 440-482; line 24 | Keys and ranges |
| `example.toml` | 66-125, 395-406 | `[shell.panel]`, `[shell.launcher]`, `[keybinds]` |
| `launcher.mdx`, `lw.mdx`; `docs/user/ipc/surfaces.mdx` | in full; 26-38 | User documentation |
| `lw.cpp`, `lw.h`, `lw_def.cpp`, `src/shell/bar/glyph_button_definition.h`, `src/shell/bar/widget_custom_image.h`, `.cpp` | in full | The widget |
| `src/shell/bar/widget_gesture_defaults.cpp` | 1-45, 100-110 | Default gestures |
| `src/shell/settings/widget_settings_registry.cpp`; `src/shell/controls/glyph_picker.cpp`; `lib/render/text/glyph_registry.cpp` | 60-90, 241; 15-120; 1-60 and 225-271, the rest searched | How a glyph is chosen in the reference's GUI |
| `bar_widget.cpp` | 130-160, 215-231 | `custom_label`, `show_glyph` |
| `pm.cpp` | 566-602, 2126-2155, 2170-2230, 3089-3160 | IPC, output choice, the launch surface, Escape |
| `ui.cpp`; `src/app/application_services.cpp` | 636-690; 639-642, 1930-1933 | Provider registration; desktop-entry language |
| `lib/ui/controls/input.cpp`, `lib/core/input/keybind_matcher.cpp`, `lib/render/scene/input_dispatcher.cpp`, `lib/ui/controls/virtual_grid_view.cpp` | 1172-1200, 1485-1530; in full; 414-456; 70-87, 299-310, 735-760 | Key and pointer routing |
| `lib/ui/style.h`, `lib/util/file_utils.h`, `lib/util/string_utils.h` | constants; 385-407; 99-103 | Sizes, state directory, lower-casing |
| `meson.build`, `CREDITS.md`, `assets/translations/en.json` | 80-92, 118-152; line 50; 861-862, 908 | Dependencies, fzy credit, strings |

**Checked by running** (scratch programs, nothing in either repository): the reference's vendored `match.c` with `scoreEntry()` re-typed from `app.cpp:28-75`, for the scores in "Ranking examples"; libqalculate **5.9.0** (Ubuntu, WSL) set up exactly as `math.cpp:94-110`, `169-213`, for the calculator examples; GLib **2.88** `g_app_info_get_all()` on fixture desktop files, for the GIO comparison.

**Not read:** the dmenu, emoji, panels, session, wallpaper, windows and plugin providers; the Full layout's navigation, category and section code (`panel.cpp:665-1467`, `2891-3257`); the application actions menu (`panel.cpp:3465-3640`); `IconResolver`; the overview type-to-launch capture.

## Settings

### `[shell.launcher]`

Defaults are the member initialisers of `ShellConfig::LauncherConfig` (`types.h:1208-1255`); keys and ranges from `schema.cpp:158-191`. `LCH-01` makes Display the **only** launcher setting, so every other key is either fixed behaviour or dropped (`REF-11`: "when this document says so").

| Key | Type | Default | Range / values | Shelly |
|---|---|---|---|---|
| `layout` | enum | `full` (`types.h:1211`) | `full`, `simple` (`types.h:1184-1192`) | **Fixed `simple`**: §2.5 names the Simple layout; see point 1 |
| `app_grid` | bool | `false` (`types.h:1225`) | | **Kept** as `[launcher] display = "list" \| "grid"`, default `list` (`LCH-01`, Appendix A) |
| `width` | int | `760` (`types.h:1209`) | 560 to 1100, step 10 (`ranges.h:24`); `example.toml:88` says 1200, the source wins (`REF-03`) | Dropped: Full layout only |
| `search_position` | enum | `bottom` (`types.h:1213`); `example.toml:89` shows `top` | `top`, `bottom` | Dropped: Full only |
| `default_view` | enum | `recent` (`types.h:1214`) | `recent`, `pinned`, `all`, `categories` | Dropped: Full only, tabs (`LCH-08`) |
| `categories` | bool | `true` (`types.h:1216`) | | **Fixed off**: the Simple chip row is categories (`LCH-08`) |
| `category_icons_only` | bool | `false` | | Dropped (`LCH-08`) |
| `show_navigation_labels`, `show_settings_button`, `show_session_button` | bool | `true` each (`types.h:1218-1220`) | | Dropped: Full only |
| `show_icons` | bool | `true` (`types.h:1221`) | | Fixed `true` (`LCH-03` shows icons) |
| `colorize_icons` | bool | `false` (`types.h:1222`) | tint from `[shell] app_icon_color` | Fixed `false`: no tint |
| `show_app_origin_indicator` | bool | `true` (`types.h:1223`) | | Point 3 |
| `compact` | bool | `false` (`types.h:1224`) | | Fixed `false` |
| `show_app_actions` | bool | `false` (`types.h:1226`) | | Dropped: application actions (`LCH-08`); the default already hides them |
| `track_usage`, `sort_by_usage` | bool | `true`, `true` (`types.h:1227-1228`) | | Fixed `true`: `LCH-04` keeps the usage boost |
| `ignore_mouse` | bool | `false` (`types.h:1229`) | | Fixed `false` (`LCH-06`: clicking launches) |
| `pinned` | string list | `[]` (`types.h:1231`) | | Dropped (`LCH-08`) |
| `fetch_exchange_rates` | bool | `true` (`types.h:1233`) | | **Fixed `false`** (`LCH-05`, `NFR-05`); point 4 |
| `provider_prefix` | string | `/` (`types.h:1234`) | | Dropped: command prefixes (`LCH-08`) |
| `auto_paste` | enum | `auto` (`types.h:1236`) | `off`, `auto`, `ctrl_v`, `ctrl_shift_v`, `shift_insert` (`types.h:948-954`) | Dropped (`LCH-08`): behaves as `off` |
| `[shell.launcher.dmenu.entry.<id>]` | tables | none (`types.h:1238-1242`) | | Dropped: dmenu providers are prefixed providers, and `noctalia dmenu` is not an `IPC-01` command |
| `[shell.launcher.panels] ignored` | string list | `polkit`, `setup-wizard`, `test`, `launcher` (`types.h:1247`) | | Dropped with the Panels provider |
| `[shell.launcher.providers.<name>]` `prefix`, `global` | string, optional bool (`schema.cpp:143-149`) | calculator `calc`/global, emoji `emo`, session `session`, wallpaper `wall`, windows `win` (`example.toml:110-125`; `math.h:20-21`) | | Dropped (`LCH-08`). The calculator's `global = true` becomes fixed behaviour |

### Other reference keys the launcher reads

| Key | Default | Effect on the launcher | Shelly |
|---|---|---|---|
| `[shell.panel] launcher_placement` | `floating` (`types.h:1144`) | Floating, not attached to the bar | Fixed: centred floating panel (`LCH-02`) |
| `[shell.panel] launcher_position` | `center` (`types.h:1155`) | Centred on the output | Fixed (§11 row 15) |
| `[shell.panel] open_near_click_launcher` | `false` (`types.h:1163`) | Opens centred even from the widget | Fixed `false` |
| `[shell.panel] list_item_background` | `false` (`types.h:1141`) | Filled background behind every row | Fixed `false` |
| `[shell] launch_apps_as_systemd_services` | `false` (`types.h:1376`) | Start apps through `systemd-run --user` (`process.cpp:715`, `1044-1057`) | Fixed `false`: not a Shelly setting (`LCH-01`) |
| `[shell] launch_apps_custom_command` | `""` (`types.h:1377`) | Wrap every Exec in a `$CMD` template (`launch.cpp:168-181`) | Fixed `""` |
| `[shell] offline_mode` | `false` (`types.h:1350`) | Also stops the exchange-rate refresh (`math.cpp:125-129`) | Shelly is always offline for rates |
| `[shell] lang` | unset | Language of desktop-entry names; unset means the system language (`application_services.cpp:639-642`; `lib/i18n/i18n_service.cpp:42-44`) | No key; names follow the system locale |
| `[keybinds]` | Return, KP_Enter and **Space** validate; Escape cancels; arrows; Tab and Shift+Tab; Ctrl+Tab and Ctrl+Shift+Tab cycle categories (`types.cpp:162-187`) | Launcher keys | Fixed at these defaults, minus category cycling. Space in the search field types a space (below) |

Shelly's schema already declares `launcher.display` (`LCH-01`) and the four `widget.launcher.*` keys (`src/core/config/schema.cpp:305-329`, `544-551`).

## Application entries

### Collection (`entry.cpp`)

| Step | Behaviour | Source |
|---|---|---|
| Directories | `$XDG_DATA_HOME` (else `~/.local/share`), then each `$XDG_DATA_DIRS` entry in order, then `/usr/local/share` and `/usr/share` as a safety net; duplicates skipped; each with `/applications` appended | `entry.cpp:499-542`, `554-559` |
| Walk | Recursive; regular files ending in `.desktop` | `entry.cpp:565-583` |
| Identity | The file's **stem** (`firefox.desktop` gives `firefox`; `kde/foo.desktop` gives `foo`, not the XDG id `kde-foo`) | `entry.cpp:277` |
| Duplicates | First file with a given stem wins, in directory order. A `Hidden` or `NoDisplay` file still claims its stem, so a user override hides a system entry. | `entry.cpp:549-552`, `578-580` |
| Parsing | Line by line, no key-file library. Trailing spaces, tabs and `\r` stripped; `#` lines skipped; only `[Desktop Entry]` and `[Desktop Action <id>]` groups read; key and value split at the first `=` with no trimming. Values are kept **raw** (escapes are decoded only at launch). | `entry.cpp:316-432` |
| Kept keys | `Type`, `Name`, `GenericName`, `Comment`, `Exec`, `TryExec`, `Icon`, `Categories`, `Keywords`, `StartupWMClass`, `NoDisplay`, `Hidden`, `Path`, `Terminal`, `DBusActivatable`, `OnlyShowIn`, `NotShowIn`, `Actions`, `X-AppImage-*`, plus `Name[xx]`, `GenericName[xx]`, `Comment[xx]`, `Keywords[xx]` | `entry.cpp:366-431` |
| Booleans | `true`, `1` or `yes`, any case | `entry.cpp:156-159` |
| Rejected | `Type` not `Application`; `NoDisplay`; `Hidden`; empty `Name`; not shown on the current desktop | `entry.cpp:437-443` |
| `TryExec` | **Not** used to hide anything. Read only to recognise AppImages. A missing `Exec` program does not hide an entry either. | `entry.cpp:288`, `401-402`, `474-477` |
| `OnlyShowIn` / `NotShowIn` | `$XDG_CURRENT_DESKTOP` is split at `:`; for each name in order, a hit in `OnlyShowIn` shows the entry and a hit in `NotShowIn` hides it, first hit wins; with no hit the entry is shown only when `OnlyShowIn` is empty. Unset `$XDG_CURRENT_DESKTOP`: shown only when `OnlyShowIn` is empty. | `entry.cpp:177-205` |
| Localisation | `Name`, `GenericName`, `Comment`, `Keywords` take the best `[xx]` variant for the requested language (`[shell] lang`, else the system language), else the plain value | `entry.cpp:259-266`, `445-449` |
| Other-language names | Every `Name[xx]` and the plain `Name` that differ (ASCII case-insensitively) from the chosen name are kept, lower-cased, as aliases for matching | `entry.cpp:451-463` |
| Lower-casing | Name, generic name, keywords, categories, `StartupWMClass`, id and the **whole Exec line** are lower-cased for matching, **ASCII only** (`std::tolower` per byte) | `entry.cpp:466-472`; `lib/util/string_utils.h:99-103` |
| Origin | Flatpak, Snap, Nix, AppImage, User or System, from the path and the executable | `entry.cpp:107-154`, `473-478` |
| Order | `strcoll` on the lower-cased names, so `LC_COLLATE` decides | `entry.cpp:586-589` |
| Refresh | inotify on every scanned directory, plus a stat signature of the source directories checked on every launcher open (catches Nix profile switches) | `entry.cpp:620-645`, `682-758`; `panel.cpp:2375` |

### What Shelly's `AppIndex` already covers (D81)

`services::AppIndex` lists applications through GIO's `g_app_info_get_all()` on a worker thread, re-scans on `GAppInfoMonitor` "changed", and keeps id, name, icon, `StartupWMClass` and Exec (`src/services/app_index.cpp:21-55`, `59-91`; `src/services/app_identity.hpp:16-24`). Checked against GLib 2.88:

| Rule | Reference | GIO / `AppIndex` | For the launcher |
|---|---|---|---|
| `Hidden` | Rejected | Not loaded | Covered |
| `NoDisplay` | Rejected | Loaded; `g_app_info_should_show()` is false (`AppIndex` keeps these on purpose for window icons, `app_index.cpp:23-24`) | Filter with `g_app_info_should_show()` |
| `OnlyShowIn` / `NotShowIn` | Algorithm above | Loaded; `g_desktop_app_info_get_show_in(info, nullptr)` follows the same first-hit rule | Covered by the same filter |
| `Type` not `Application` | Rejected | Not loaded | Covered |
| `TryExec` program missing | **Kept** | **Not loaded** | Differs (point 5) |
| `Exec` program not on `PATH` | **Kept** | **Not loaded** | Differs (point 5) |
| Invalid key-file escape in a value (`Exec=sh -c "echo \$HOME"`) | Kept; decoded leniently at launch | **Entry not loaded** | Differs (point 5) |
| Id of `sub/foo.desktop` | `foo` | `sub-foo.desktop` | Differs; only matching on the id is affected |
| Exec text | Raw | Key-file escapes already decoded (`\\$` comes back as `\$`) | Read the raw value (notes) |
| Localisation | `[shell] lang` or system language | Process locale | Same outcome without `lang` |
| Other-language names | Kept as aliases | No API | Read `Name[xx]` keys with `GKeyFile` |
| Order | `strcoll` on lower-cased name | Byte order of `Name` (`app_index.cpp:53`) | Re-sort for the launcher |
| Missing for the launcher | | | GenericName (`g_desktop_app_info_get_generic_name`), Comment (`g_app_info_get_description`), Keywords (`g_desktop_app_info_get_keywords`), Categories (`g_desktop_app_info_get_categories`), `Terminal`, `Path`, `DBusActivatable` (`g_desktop_app_info_get_boolean` / `get_string`), the file path (`g_desktop_app_info_get_filename`) |

## Matching and ranking

### The fuzzy scorer

`FuzzyMatch::score(pattern, text)` wraps fzy (`fuzzy.cpp:11-36`):

1. Empty pattern: `0`. Empty text: no match (`−∞`) (`fuzzy.cpp:12-17`; `fuzzy.h:8-10`).
2. The pattern is ASCII-lower-cased (`fuzzy.cpp:19-22`). `has_match` must find the pattern's characters in order, ASCII case-insensitively; otherwise no match (`fuzzy.cpp:24-26`; `match.c:14-29`).
3. `match()` (`fuzzy.cpp:28`; `match.c:110-146`):
   - text longer than 1024 bytes, or pattern longer than text: `SCORE_MIN`, which the wrapper turns into **no match** (`match.c:120-126`; `match.h:15`; `fuzzy.cpp:32-34`);
   - same length (so equal, ignoring case): `SCORE_MAX`, which the wrapper turns into **1024** (`match.c:127-133`; `fuzzy.cpp:29-31`);
   - otherwise the dynamic programme below.

Constants (`fzy/config.h:7-14`): gap leading −0.005, gap inner −0.01, gap trailing −0.005, consecutive +1.0, bonus after `/` 0.9, after `-` `_` or space 0.8, after `.` 0.6, capital after lower-case 0.7.

Let `n`, `m` be the lengths, `p` the lower-cased pattern, `h` the lower-cased text, `h[−1] = '/'` (`match.c:45`):

```
bonus(j)  = 0.9 if h[j-1]=='/', 0.8 if h[j-1] in "-_ ", 0.6 if h[j-1]=='.', else 0
            -- only when h[j] is a letter or digit; 0 otherwise (bonus.h:77-109)
D[i][j]   = −∞                                    if p[i] != h[j]
          = j·(−0.005) + bonus(j)                 if i == 0
          = max(M[i−1][j−1] + bonus(j),
                D[i−1][j−1] + 1.0)                if i > 0, j > 0      (match.c:86-100)
M[i][j]   = max(D[i][j], M[i][j−1] + gap_i)       M[i][−1] = −∞
gap_i     = −0.005 when i == n−1, else −0.01      (match.c:80)
score     = M[n−1][m−1]                            (match.c:145)
```

The bonus is computed on the text as passed (`match.c:67`); the launcher always passes lower-cased text, so the capital bonus never applies. The vendored `match()` keeps one row and updates it in place (`match.c:139-143`); it reads each old cell before overwriting it (`match.c:97-100`), so it equals the two-row textbook form.

Worked example, `fi` in `files`: `D[0][0] = 0.9`; `D[1][1] = max(0.9 + 0, 0.9 + 1.0) = 1.9`; three trailing gaps: `1.9 − 0.015 = 1.885`.

### Scoring one application (`app.cpp:28-75`)

`P` is the query ASCII-lower-cased, **not trimmed** (`app.cpp:248-249`). `F(t)` is `FuzzyMatch::score(P, t)`.

```
if P is empty:                                   score = 0                      (app.cpp:29-31)
name   = 5·F(nameLower);  if it matches and nameLower starts with P: name += 500   (:33-36)
if name matches:                                 return name + 3000             (:40-42)
alias  = max over other-language names of 5·F(alias)                            (:44-47)
if alias matches:                                return alias + 1500            (:48-50)
return max( 2.0·F(genericNameLower),                                            (:37)
            0.8·max over ';'-separated keywords   F(k),                         (:52-69)
            0.3·max over ';'-separated categories F(c),                         (:70)
            1.5·F(idLower),                                                     (:71)
            1.0·F(execLower) )                                                  (:72-74)
```

Empty `;` items are skipped (`app.cpp:58`). An exact name match scores `5·1024 + 500 + 3000 = 8620`. Since `F ≤ 1024`, the last tier is capped at 2048 (generic), 1536 (id), 1024 (Exec), 819.2 (keyword), 307.2 (category), while a name match always scores above 2900 (texts over 1024 bytes never match, which bounds the gap penalties). So a name match always outranks a generic, keyword, category, id or Exec match. An other-language name can outrank a name match: an exact alias scores 6620.

### Query results (`app.cpp:246-319`)

- **Empty query:** every entry, in the stored `strcoll` order, score 0 (`app.cpp:279-287`). No limit.
- **Typed query:** every entry whose score is a match (`app.cpp:289-293`); the best **50** are kept with `std::partial_sort` on the score, descending (`app.cpp:23`, `306-317`). `partial_sort` is not stable: the order of equal scores is unspecified (point 6).
- Application actions would be scored too, but only with `show_app_actions`, default off (`app.cpp:295-303`).

### Usage boost (`panel.cpp`)

Applied by the panel to providers that opt in; Applications does (`app.h:23`), the calculator does not (`provider.h:71`).

```
count  = activations recorded for (provider "Applications", result id = desktop file path)
boost  = 0                          if count == 0
       = 0.1·count                  if the query is empty
       = min(0.1·count, 0.5)        if the query is typed (and the score is a match)
score += boost                                                       (panel.cpp:59-60, 69-85, 2660-2668)
```

Then all results of all providers are merged and **stable**-sorted by score, descending (`panel.cpp:126-128`, `2689-2724`). The 50-result cut happens **before** the boost, inside the provider, so usage cannot lift the 51st raw match.

Consequences: with an empty query the list is ordered by launch count, ties in alphabetical order; with a typed query usage can reorder matches that are less than 0.5 apart (entries of the same tier and similar fit) and nothing else.

### Ranking examples

Fixture (language English, no usage unless stated). Scores were computed with the reference's vendored `match.c` and the formula above.

| | Name | GenericName | Keywords | Categories | Stem | Exec | Other names |
|---|---|---|---|---|---|---|---|
| A | Firefox | Web Browser | `Internet;WWW;Browser;Web;Explorer;` | `Network;WebBrowser;` | `firefox` | `firefox %u` | |
| B | Files | | `folder;manager;explore;disk;filesystem;nautilus;` | `GNOME;GTK;Utility;Core;FileManager;` | `org.gnome.Nautilus` | `nautilus --new-window %U` | |
| C | Foot | Terminal | `shell;prompt;command;commandline;` | `System;TerminalEmulator;` | `foot` | `foot` | |
| D | Visual Studio Code | Text Editor | `vscode;` | `TextEditor;Development;IDE;` | `code` | `/usr/share/code/code %F` | |
| E | Text Editor | | `text;editor;` | `GNOME;GTK;Utility;TextEditor;` | `org.gnome.TextEditor` | `gnome-text-editor %U` | |
| F | Firewall | | | `GTK;System;Settings;Network;` | `firewall-config` | `firewall-config` | |
| G | Calculator | | `calculation;arithmetic;scientific;financial;` | `GNOME;GTK;Utility;Calculator;` | `org.gnome.Calculator` | `gnome-calculator` | `Rechner` (`Name[de]`) |

| Query | Order and score | What decides |
|---|---|---|
| `f` | Foot 3504.425, Files 3504.4, Firefox 3504.35, Firewall 3504.325, Calculator 0.688, Visual Studio Code −0.11 | Same prefix: shorter name wins (trailing gaps). Calculator by keyword `financial`; VS Code only through the `f` of `%f` in its Exec |
| `fi` | Files 3509.425, Firefox 3509.375, Firewall 3509.35, Calculator 1.492 | |
| `fir` | Firefox 3514.4, Firewall 3514.375, Files 0.546 | Files by category `filemanager` |
| `fire` | Firefox 3519.425, Firewall 3519.4 | |
| `firefox`, `FIREFOX` | Firefox 8620 | Exact name |
| `fire ` (trailing space) | Firefox 3.86 | Not trimmed: only Exec `firefox %u` has a space |
| ` fire` (leading space) | nothing | |
| `fx` | Firefox 3004.25 | Name match, not a prefix |
| `ff` | Firefox 3004.3, Firewall 1.17 | Firewall by id `firewall-config` |
| `term` | Foot 7.76 | GenericName, 2 × 3.88 |
| `code` | Visual Studio Code 3018.65, Foot 1.464 | Foot by keyword `commandline` |
| `vsc` | Visual Studio Code 3011.825 | |
| `visual code` | Visual Studio Code 3053.15 | The space is matched like any character |
| `editor` | Text Editor 3028.875, Visual Studio Code 11.55 | VS Code by GenericName |
| `text` | Text Editor 3519.325, Visual Studio Code 7.73 | |
| `web`, `browser` | Firefox 819.2 | Exact keyword, 0.8 × 1024 |
| `nautilus` | Files 819.2 | Keyword |
| `rech` | Calculator 1519.425 | Other-language name, 5 × 3.885 + 1500 |
| `e` | Text Editor 3003.75, Files 2999.9, Firefox 2999.85, Firewall 2999.825, Visual Studio Code 2999.575, Calculator 1499.85, Foot −0.0075 | A name match can fall below 3000; Calculator by alias `rechner`; Foot by category |
| `zzz` | nothing | |

With usage:

| Query | Launch counts | Order |
|---|---|---|
| `fi` | Firewall 4 | Firewall 3509.75, Files 3509.425, Firefox 3509.375, Calculator 1.492 |
| `fi` | Firewall 9 | Firewall 3509.85 (capped at +0.5), then as above |
| `f` | Calculator 100 | Calculator 1.188: still fifth; the cap keeps a keyword hit below name hits |
| empty | Firefox 5, Files 2, Text Editor 2 | Firefox, Files, Text Editor, Calculator, Firewall, Foot, Visual Studio Code |
| `2+2` | any | Calculator row `= 4` first (score 10000), then any application matches |

### Usage file (`usage.cpp`)

| | Behaviour | Source |
|---|---|---|
| Files | `$XDG_STATE_HOME/noctalia/usage_counts.json` and `recently_used.json` (fallback `~/.local/state/noctalia/`) | `usage.cpp:13-17`; `lib/util/file_utils.h:385-405` |
| `usage_counts.json` | `{ "<provider id>": { "<result id>": count } }`; for applications the result id is the **desktop file's path** | `usage.cpp:19-21`, `117-123`; `app.cpp:253` |
| `recently_used.json` | `{ "<provider id>": [ids, newest first] }`, at most 20 per provider; used only by the Recent views and chips | `usage.cpp:10`, `23-34`, `124-128`; `panel.cpp:3347-3356` |
| Loaded | Lazily, on the first lookup; a malformed file is ignored and later overwritten | `usage.cpp:73-111` |
| Written | Synchronously, both files in full (pretty JSON, indent 2), after **every** activation, on the main thread; no atomic rename | `usage.cpp:36`, `113-129` |
| Recorded | After a successful activation of a usage-tracking provider; a failed launch records nothing | `panel.cpp:1515-1521`, `3679-3683` |
| Decay | None. Counts grow without limit; a moved or renamed desktop file starts from zero | |
| Reset | A button in the reference's Settings (`ui.cpp:680-688`) | Dropped |

## Launching (`launch.cpp`, `terminal.cpp`, `process.cpp`)

### Order of operations (`app.cpp:321-387`)

1. Find the entry by desktop-file path (`app.cpp:324-327`).
2. Choose an output: the launcher's own, else the one under the pointer, else the preferred one (`app.cpp:346-362`).
3. Ask for an **xdg-activation token** with the last input serial and the launcher's surface, waiting with a display round-trip (`app.cpp:364-367`; `lib/wayland/wayland_connection.cpp:820-848`).
4. On **Hyprland only**, focus that output through Hyprland IPC so the window opens there (`app.cpp:376-378`; `compositor_platform.cpp:1667-1676`).
5. Launch (below). On success the panel records usage and closes (`panel.cpp:3679-3683`, `1515-1522`); on failure it **stays open** and only a log warning is written (`app.cpp:383-386`; `panel.cpp:3679-3681`).

### D-Bus activation first (`launch.cpp:203-272`, `347-358`)

When the entry has `DBusActivatable=true`, the D-Bus name equal to the desktop-file stem is asked `NameHasOwner` (200 ms timeout). Only if it **is already running** does the launcher call `org.freedesktop.Application.Activate` on `/<stem with . replaced by />` (500 ms), with platform data `desktop-startup-id` and `activation-token` set to the token. Not running, or any error: fall through to Exec. Both calls are synchronous.

### Exec handling (`launch.cpp:24-155`, `290-321`)

1. **Decode** the raw value: `\s` space, `\n`, `\t`, `\r`, `\\` backslash; any other `\X` becomes `X` (`launch.cpp:24-45`).
2. **Strip field codes** `%f %F %u %U %d %D %n %N %i %c %k` together with one following space; `%%` becomes `%`; trailing spaces removed; Flatpak's empty `@@u … @@` markers removed (`launch.cpp:47-108`). Nothing is expanded: no files, no `--icon`, no name.
3. **Not a terminal app:** split into arguments at spaces outside quotes; single and double quotes group and are removed; inside double quotes `\"`, `` \` ``, `\$`, `\\` lose the backslash (`launch.cpp:110-147`). No shell is involved.
4. **Terminal app:** the decoded, stripped Exec is **not** split; it becomes one `sh -lc` argument (next section).
5. Leading `NAME=value` arguments (name of letters, digits and `_`, not starting with a digit) are environment assignments: when any precede the program, `env` is inserted first. No program left: failure (`launch.cpp:149-155`, `310-319`).
6. A program path containing `/` and starting with `~` is expanded to the home directory (`launch.cpp:157-162`, `314-316`).

The reference's own tests (`launch_test:56-115`):

| Exec | Arguments |
|---|---|
| `Telegram -- %U` | `Telegram`, `--` |
| `sample --name %% --file %f --url %U --keep` | `sample`, `--name`, `%`, `--file`, `--url`, `--keep` |
| `sample --title "Hello World" --single 'Two Words'` | `sample`, `--title`, `Hello World`, `--single`, `Two Words` |
| `/bin/sh -c "\\$SHELL -i -c scrcpy"` (as written in the file) | `/bin/sh`, `-c`, `$SHELL -i -c scrcpy` |
| `SAL_USE_VCLPLUGIN=gtk3 libreoffice --writer %U` | `env`, `SAL_USE_VCLPLUGIN=gtk3`, `libreoffice`, `--writer` |
| `FOO="a b" _BAR1=2 sample --opt=value` | `env`, `FOO=a b`, `_BAR1=2`, `sample`, `--opt=value` |
| `FOO=bar` | failure |
| ` %f %U ` | failure |
| `sample --flag`, Terminal, candidate `/tmp/x` | `/tmp/x`, `-e`, `sh`, `-lc`, `sample --flag` |
| `sample --flag`, Terminal, `gnome-terminal` | `gnome-terminal`, `--`, `sh`, `-lc`, `sample --flag` |
| Terminal, no terminal found | failure |

### Terminal wrapping (`terminal.cpp:86-151`)

1. `$TERMINAL`, if set and its first word is an executable (on `PATH`, or a path when it contains `/`). It is split at spaces with quotes honoured, so extra arguments are allowed; the documentation says not to put `-e` in it (`terminal.cpp:100-105`; `launcher.mdx:80`).
2. Else the first of `x-terminal-emulator`, `ghostty`, `kitty`, `alacritty`, `wezterm`, `foot`, `konsole`, `gnome-terminal`, `kgx`, `ptyxis`, `xterm` found on `PATH` (`terminal.cpp:107-115`).
3. None: the launch fails (`terminal.cpp:132-135`).
4. Command line: `<terminal words> -e sh -lc "<Exec>"`; for `gnome-terminal`, `kgx` and `ptyxis` the separator is `--` instead of `-e` (`terminal.cpp:119-121`, `141-150`).

### Detached start (`process.cpp:552-689`, `834-840`)

- **Double fork with `setsid()`** in the intermediate child; the intermediate exits at once and is reaped, so the program is re-parented away from the shell and in its own session (`process.cpp:626-659`).
- In the program: `chdir` to `Path=` if set, unexpanded (failure is a launch failure) (`process.cpp:668-673`); `XDG_ACTIVATION_TOKEN` and `DESKTOP_STARTUP_ID` set to the token when there is one (`process.cpp:675-678`); stdin, stdout and stderr on `/dev/null` (`process.cpp:56-66`, `680`); `execvp`, so the program is looked up on `PATH` (`process.cpp:684`). The rest of the environment is the shell's, unchanged.
- **Error reporting:** a close-on-exec pipe tells the parent whether `exec` succeeded; the parent waits for it, so a missing program makes the launch fail synchronously with `failed to execute '<prog>': <errno text>` in the log (`process.cpp:560-623`).

## The panel (Simple layout)

### Layout and size

| | Behaviour | Source |
|---|---|---|
| Surface | Floating panel centred on the output; keyboard **exclusive** | `panel.h:67`; `types.h:1144`, `1155` |
| Size | 560 × 500 logical px × the UI scale, fixed whatever the result count | `panel.cpp:1478-1484`; `launcher.mdx:17` |
| Content | Search field, (category chips, dropped), results. Column, gap 8 px | `panel.cpp:1958-1967` |
| Search field | Body text 14 px, height 38 px, 12 px side padding, a clear button, placeholder "Search applications…" | `panel.cpp:1568-1593`; `en.json:908`; `lib/ui/style.h:25-43` |
| Focus | The field has keyboard focus on open | `panel.cpp:2546` |
| Empty states | No results and empty query: "Type to search…"; no results for a typed query: "No results found". Caption size, `on_surface_variant` | `panel.cpp:3414-3441`, `1839-1847`; `en.json:861-862` |

### List rows (`LCH-03` List)

`panel.cpp:216-497`, metrics `139-173`:

- Row: icon 40 px, gap 12 px, text column, then optional origin and pin glyphs. Padding 4 px vertical, 8 px horizontal, radius 6 px. Row gap 4 px. Row height `ceil(max(40, title height + subtitle height) + 8)`.
- Title: the application's **Name**, body size, semibold, one line (`app.cpp:256`; `panel.cpp:289-296`).
- Subtitle ("description"): **GenericName, or Comment when GenericName is empty**, caption size, one line (`app.cpp:257`; `panel.cpp:297-303`, `404-412`).
- Icon: the entry's `Icon` (theme name or path), else `application-x-executable`; resolved at 40 px; if nothing resolves, the glyph `app-window` (`app.cpp:24`, `260-261`; `panel.cpp:337`, `2757-2773`). Icons load asynchronously; the glyph shows until the image is ready (`panel.cpp:268-279`, `417-438`).
- Origin glyph (Flatpak or Snap `package`, AppImage `settings-automation`) on the right, with `show_app_origin_indicator` (`app.cpp:164-178`; `panel.cpp:307-315`, `392-399`). Point 3.
- Selected row: `primary` fill, text and glyph `on_primary`, subtitle at 70 %; hovered row: `hover` fill (`panel.cpp:449-474`). Shelly takes its own selection colours from `DS-11`.
- Text longer than the row is cut to one line (`maxLines = 1`).

### Grid tiles (`LCH-03` Grid, the reference's `app_grid`)

`panel.cpp:499-664`, `185-199`, `2089-2146`, `2178-2209`:

- **5 columns** (`panel.cpp:52`, `2122`), column and row gap 8 px.
- Tile: icon 40 px centred, gap 4 px, name below in caption size (13 px), centred, **up to two lines**; padding 8 px; radius 6 px. Tile height `ceil(16 + 40 + 4 + two caption lines)`. No subtitle.
- Pin and origin glyphs in the tile's top and bottom right corners (`panel.cpp:615-628`).
- **The grid is used only when every visible result supports it.** The calculator does not (`math.h:25`), so while a calculation row is shown the view falls back to rows; with no results the grid is off too (`panel.cpp:1995-2016`; `launcher.mdx:37`). Point 2.

### Results while typing

- Every change of the field re-runs the query **synchronously**; there is no debounce (`panel.cpp:1576-1590`, `2584`).
- Pasted line breaks, tabs and other control whitespace become single spaces in the field (`panel.cpp:99-116`, `1586-1589`).
- Only the Applications provider has no prefix; the calculator is a prefixed provider with `global = true`, and joins an unprefixed search only when the **trimmed query has at least 2 characters** (`panel.cpp:48-49`, `2689-2702`; `math.h:20-21`).
- Without prefixes (`LCH-08`), a query starting with `/` would show the reference's provider overview (`panel.cpp:2685-2687`, `3279-3321`); in Shelly it is an ordinary query.
- After each query the **first row is selected** and the list scrolls to the top (`panel.cpp:3365`, `3370-3391`). Re-running the same query because of a config or icon-theme change keeps the selected item by identity (`panel.cpp:2498-2517`).
- On open: the providers are told (the calculator reloads changed user definitions), the desktop-entry sources are re-checked, the field is empty, the empty query runs (`panel.cpp:2367-2407`). On close everything is cleared; the next open starts empty (`panel.cpp:2409-2481`).
- Applications installed while the launcher is open appear at the next keystroke (the provider refreshes on query, `app.cpp:236-247`).

### Keyboard (`LCH-06`)

Keys reach the panel through the field's key callback before the field handles them (`lib/ui/controls/input.cpp:1186-1191`), so they work while typing.

| Key | List | Grid | Source |
|---|---|---|---|
| Up / Down | Previous / next row | Up / down **one row (±5)** | `panel.cpp:3806-3822`, `3753-3754` |
| Left / Right | Move the caret in the field | Previous / next tile, crossing row ends | `panel.cpp:3824-3840`; `input.cpp` |
| Page Up / Page Down | By one page: visible rows × columns | Same | `panel.cpp:3780-3804`; `lib/ui/controls/virtual_grid_view.cpp:299-310` |
| All moves | **Clamped**, no wrap-around; the selection is scrolled into view | | `panel.cpp:3756-3766` |
| Home / End | Caret to start / end of the field | Same | `input.cpp:1511-1522` |
| Enter, keypad Enter | Activate the selected result; nothing when there are no results | Same | `panel.cpp:3861-3864`, `3651-3654`; `types.cpp:164-169` |
| Space | Types a space: Space is also a Validate chord, but a printable key in a focused field is text | Same | `input.cpp:1184-1186`; `pm.cpp:2208-2213` |
| Escape | **Closes the launcher, even with text in the field** | Same | `pm.cpp:2182-2206` |
| Tab / Shift+Tab | Move keyboard focus through the panel's focusable areas, wrapping | Same | `lib/render/scene/input_dispatcher.cpp:414-456`; `types.cpp:180-183` |
| Ctrl+Tab / Ctrl+Shift+Tab | Cycle category chips | Same | `panel.cpp:2557-2564`; dropped |
| Shift+Enter | Application actions menu | Same | `panel.cpp:3842-3859`; dropped |
| Ctrl+U, Ctrl+A | Clear the field; select all (without `readline_shortcuts`) | Same | `launcher.mdx:214` |

### Pointer

- Hover only tints the row or tile (`hover` fill); it does not move the selection (`panel.cpp:452-456`).
- Left button: press selects, release on the same result activates it (`virtual_grid_view.cpp:76-86`, `735-744`; `panel.cpp:1735`, `3643-3649`).
- Right button: application actions menu (dropped). The wheel scrolls the list.

## Calculator (`math.cpp`)

| | Behaviour | Source |
|---|---|---|
| Engine | **libqalculate**, a required dependency of the reference (`dependency('libqalculate')`, not optional) | `meson.build:86`; `math.cpp:12-15` |
| Set-up | A fresh `Calculator`; `loadExchangeRates()` (rates already on disk) **before** `loadGlobalDefinitions()` and `loadLocalDefinitions()` (user files in `$XDG_DATA_HOME/qalculate/definitions/`) | `math.cpp:94-102`, `57-62` |
| Safety | Functions `command`, `plot`, `load`, `export` are deactivated after the user definitions load | `math.cpp:103-109`; `math_test:30-34` |
| User definitions | The definitions directory is watched with inotify; on the next launcher open a change rebuilds the calculator; a directory created later is picked up | `math.cpp:64-92`, `112-119`; `math_test:55-71` |
| Exchange rates | `refreshExchangeRates()` downloads libqalculate's rate URLs through the shell's HTTP client unless `offline_mode` or `fetch_exchange_rates = false` or `!canFetch()`; then reloads. libqalculate's own `fetchExchangeRates()` is never called. | `math.cpp:121-158` |
| When it runs | Unprefixed search: only when the text contains an ASCII digit (and the 2-character minimum above) | `math.cpp:26-32`, `160-165`; `math_test:50-52` |
| Evaluation | Trim spaces; `default_user_evaluation_options` with `dot_as_separator` from the calculator; `default_print_options` with `use_unicode_signs = false` and `interval_display = significant digits`; `unlocalizeExpression()` so the locale's decimal and thousands signs work; `calculateAndPrint(input, 200 ms, …)` | `math.cpp:169-191` |
| Options left at libqalculate's defaults | Angle unit `ANGLE_UNIT_NONE`, which evaluates trigonometry in **radians** (`sin(90)` = 0.894); approximation `APPROXIMATION_TRY_EXACT`; precision as printed by default (8 significant digits observed) | libqalculate 5.9.0 headers (`includes.h:609-613`, `660-724`); observed |
| Rejected | Any `MESSAGE_ERROR`; empty output; output equal to the input or to the trimmed text (a bare number). **Warnings are ignored.** | `math.cpp:193-203` |
| Row | Title `"= " + output`; subtitle the query as typed; glyph `calculator`; score **10000**, above any application (max 8620.5) | `math.cpp:205-212` |
| Enter or click | Copies the output (the title without `"= "`) to the clipboard, then closes the launcher; a failed copy keeps it open. Not recorded in the usage file. | `math.cpp:215-222`; `panel.cpp:3679-3683` |
| Thread | The main thread: definitions load at start-up when the provider is registered, and each keystroke evaluates synchronously, bounded by the 200 ms limit | `ui.cpp:648`; `panel.cpp:1531-1533` |

Observed with libqalculate 5.9.0 set up as above (rows shown as `title`):

| Query | Row | Note |
|---|---|---|
| `2+2`, `2 + 2` | `= 4` | |
| `5`, `2048` | none | A bare number repeats the input |
| `1/3` | `= 0.33333333` | |
| `sqrt(2)` | `= 1.4142136` | |
| `sin(90)` / `sin(pi/2)` | `= 0.89399666` / `= 1` | Radians |
| `0xff` | `= 255` | |
| `10 cm to in` | `= 3.9370079 in` | |
| `100 km/h to mph` | `= 62.137119 mph` | |
| `5 kg to lb` | `= 11 lb + 0.36980975 oz` | |
| `2^64` | `= 1.8446744E19` | |
| `50%`, `12:30` | `= 0.5`, `= 12.5` | |
| `10 USD to EUR` | `= EUR 8.5528567` | Works offline from the rates shipped by `libqalculate-data` (`/usr/share/qalculate/eurofxref-daily.xml`, `rates.json`); the "309 days since the exchange rates were updated" warning is ignored |
| `100 F to C` | `= 100 C/V` | F is farad |
| `2+` | `= 2` | Warning "misplaced operator" ignored |
| `1/0` | `= 1 / 0` | Differs from the input by spacing, so shown |
| `1000000!` | `= factorial(1000000)` | Given up and printed unevaluated; still shown |
| `python3`, `gimp 2`, `7zip`, `k3b`, `x2go`, `steam 2`, `obs 30` | `= 3E-24n'p' B*th`, `= 236588237'p' mm^4`, … | **Application names with a digit produce a nonsense row at the top.** Point 4 |
| `1,5+1` | `= [1  6]` | In a `.` locale the comma separates vector elements |

## Launcher widget

### Reference keys (`[widget.launcher]`)

Defaults are the member initialisers of `LauncherWidget::Options` (`lw.h:15-19`); fields from `src/shell/bar/glyph_button_definition.h:14-36` and `lw_def.cpp:5-13`.

| Key | Type | Default | Meaning | Shelly |
|---|---|---|---|---|
| `glyph` | string | **`search`** | Tabler name, reference alias, or `U+`/`0x` code point (`lw.mdx:12`) | `LW-02` `icon = ""` means `search` |
| `custom_image` | string | `""` | Image path (leading `~` expanded) shown instead of the glyph; any format the reference's image loader reads, SVG through librsvg (`src/shell/bar/widget_custom_image.cpp:7-12`; `lib/render/codecs/image_file_loader.cpp:15`) | `LW-02` `file:/path.svg`, SVG only |
| `custom_image_colorize` | bool | `false` | Tint the image with the widget's icon colour | Replaced by the symbolic rule of `LW-02`; point 9 |
| Common keys | | | `custom_label` (text placed **before** the widget, `bar_widget.cpp:135-153`), `show_glyph` (`bar_widget.cpp:226-231`), `icon_color`, `font_weight`, … (see `clock.md`) | `LW-01` Display and `LW-03` Text are `[NEW]`; the nearest reference equivalents are `show_glyph = false` and `custom_label`. Point 10 |

### Rendering and gestures

- One input area holding either the glyph or the image (`lw.cpp:16-33`). Glyph size `Style::baseGlyphSize` (16 px) × the bar's content scale; a custom image is drawn at the same square size (`lw.cpp:26`, `35-52`; `src/shell/bar/widget_custom_image.h:27-43`). Colour: the widget's icon colour, by default `on_surface` (`lw.cpp:27`).
- Left click: `panel-toggle launcher` (`src/shell/bar/widget_gesture_defaults.cpp:43`, `108`), anchored to the clicked bar, so the launcher opens on that bar's output (`src/shell/bar/widget_action_dispatcher.cpp:17`), centred because `open_near_click_launcher` is off. Middle click: the widget's settings, the default of every widget (`widget_gesture_defaults.cpp:14-18`); dropped by `DS-44`. No right click or scroll.

### Glyph choice in the reference's GUI

- The widget picker shows the launcher with the glyph `search` (`src/shell/settings/widget_settings_registry.cpp:241`).
- The `glyph` field is a `Glyph` control (`glyph_button_definition.h:18-23`) that opens the generic **glyph picker**: **every** Tabler glyph plus the reference's aliases, sorted by name, with a name filter and a Tabler-category filter (`src/shell/controls/glyph_picker.cpp:24-52`, `108-120`). There is **no curated launcher list**; the aliases (`lib/render/text/glyph_registry.cpp:25-134`) are generic UI names and contain nothing launcher-specific. Point 8.
- Glyphs the reference itself uses for the launcher elsewhere: `search` (widget), `rocket` (Settings ▸ Launcher page, D90), `app-window` (Applications provider, `app.h:21`), `layout-grid` (grid toggle, `panel.cpp:1670`), `menu-2` (the documented example, `lw.mdx:18`).

## IPC

- `noctalia msg panel-toggle launcher [query]` opens or closes the launcher; an optional query pre-fills the field (`docs/user/ipc/surfaces.mdx:31`; `pm.cpp:3123-3142`). `panel-open` and `panel-close` exist too.
- Output: none is given, so the panel manager asks the compositor's focus tracking for the focused output; if that fails it maps a probe surface and uses the output it lands on (250 ms), else the preferred output (`pm.cpp:566-601`).
- Shelly: `shelly msg launcher toggle`, no query argument (`IPC-01`), focused output, centred (`IPC-02`). Shelly's panel manager already has a focused-monitor resolver (`src/ui/panels/panel_manager.hpp:72-73`).

## Points to decide

Where the reference and the requirements pull apart, or the reference leaves something open. None is decided; each has a proposal (`SCOPE-03`).

| # | Requirement | Reference | Proposal |
|---|---|---|---|
| 1 | §2.5: the launcher is the reference's "Simple layout, `app_grid`, calculator provider". `LCH-01`: Display is the only setting. | Default `layout = "full"`; Simple is an option | Build Simple only. Drop Full and every key that applies only to it. |
| 2 | `LCH-01` Grid; `LCH-05` the calculation is "the first row" | The grid falls back to rows whenever a list-only result, such as the calculation, is visible | Copy: Grid shows rows while a calculation row is present. |
| 3 | `LCH-03`: a List row shows "icon, name and description" | `show_app_origin_indicator = true` adds a Flatpak/Snap/AppImage glyph to rows and tiles | Leave it out: `LCH-03` lists the row's content and `LCH-01` leaves no switch. Alternative: show it always, as the reference default. |
| 4 | `LCH-05`: a row appears "when the query is a mathematical expression"; same engine; no network | Any text with a digit that libqalculate evaluates without error and that does not echo the input becomes the top row, so `python3`, `gimp 2`, `7zip`, `steam 2` put a nonsense calculation above the application. Rates are downloaded by default. | Copy the reference's test unchanged (`LCH-04`, `LCH-05`: behave the same) and raise the false positives with the owner. A cheap alternative to offer: no calculation row when the query also matches an application **by name** (score ≥ 3000 before boost). Rates: never download; load what is on disk (distribution and user cache), so currency conversion keeps working with stale rates, without a hint, as the reference does with `fetch_exchange_rates = false`. |
| 5 | `LCH-03`: entries "honouring `NoDisplay`, `Hidden`, `OnlyShowIn`"; D81 reads applications through GIO | Own parser: keeps entries whose `TryExec` or `Exec` program is missing and entries with invalid escapes; dedups by file stem | Build on `AppIndex` (GIO), filtered with `g_app_info_should_show()`, plus the fields GIO lacks (table above). Accept the three differences: GIO hides entries whose `TryExec` or `Exec` program is missing (what the desktop-entry spec intends for `TryExec`) and entries with invalid escapes. Sort the launcher's list with the reference's rule, `strcoll` on the ASCII-lower-cased name. |
| 6 | `LCH-04` ranking; `TEST-01` "launcher ranking" tests | Equal scores of a typed query come out in an unspecified order (`std::partial_sort`) | Stable: ties keep the alphabetical order. This agrees with the reference wherever the reference's order is defined, and makes the tests deterministic. |
| 7 | Usage counts live in `$XDG_STATE_HOME/shelly/` (`ARCHITECTURE.md` §4.2, Paths); `NFR-01` | Two files keyed by provider, rewritten in full on the main thread after every launch; no atomic write | One file, `$XDG_STATE_HOME/shelly/launcher-usage.json`: `{ "<desktop file path>": count }`, mode 0600, written atomically on a worker after each launch. No recent list (only the dropped Recent views use it). The reference's file is not imported (`REF-22`). |
| 8 | `LW-02`: "a curated set of Tabler glyphs (as the reference offers)" | No curated set: the full glyph picker | A short list in the widget editor, default first: `search`, `rocket`, `app-window`, `apps`, `layout-grid`, `grid-dots`, `category`, `layout-dashboard`, `menu-2`, `command`, `list-search`, `sparkles`. All exist in `assets/tabler.ttf` as outline glyphs (`DS-32`). Alternative: the whole set with a search field, as the reference. |
| 9 | `LW-02`: "Symbolic SVGs take the bar's foreground colour; others keep their own colours" | An explicit switch, `custom_image_colorize`, default off | No switch. An SVG counts as symbolic when its file name ends in `-symbolic.svg` (the freedesktop and GTK convention) and is then recoloured with the bar's foreground; any other SVG keeps its colours. Bundled SVGs in `data/icons/launcher/` follow the same rule. |
| 10 | `LW-01` Both, `LW-03` Text (`[NEW]`) | Text on a widget is the common `custom_label`, drawn before the glyph | Icon first, then text, as Shelly's Active window shows icon and title. Alternative: text first, as `custom_label`. |
| 11 | `NFR-01`: the main loop never blocks; `ARCHITECTURE.md` §8 lists libqalculate evaluation among the worker jobs | Definitions load and every evaluation (up to 200 ms) run on the main thread | One worker thread owns the libqalculate calculator (it is a process-wide singleton), loads the definitions at start-up, and evaluates only the newest query. Application results show at once; the calculation row joins when it arrives. Enter pressed while an evaluation of the current text is pending waits for it (at most 200 ms), so `2+2` Enter copies `4` instead of launching an application. |
| 12 | `LCH-07`: apps "receive focus" | On Hyprland, focuses the launcher's output before the launch; elsewhere relies on the activation token | Port the Hyprland step through `compositor::Backend` (a `focusmonitor` request); nothing on niri and Mango. It matters only when the launcher was opened from a bar on an unfocused output. |

## Dropped, and why

| Reference feature | Why |
|---|---|
| Full layout: toolbar, avatar and name tooltip, Settings and session buttons, view tabs (Recent, Pinned, All, Categories, Providers), usage-order and grid toggle buttons, slide transitions between tabs; `width`, `search_position`, `default_view`, `show_navigation_labels`, `show_settings_button`, `show_session_button` | Point 1; tabs are excluded by `LCH-08` |
| Category chips, `categories`, `category_icons_only`, Ctrl+Tab cycling, application category labels | `LCH-08` |
| Pinned applications, pin markers, drag-to-reorder, `pinned` | `LCH-08` |
| Recently Used chip and `recently_used.json` | A category chip (`LCH-08`); the file serves only it |
| Emoji, Wallpaper, Windows, Panels, Session, dmenu and plugin providers; `noctalia dmenu`; `[shell.launcher.dmenu]`, `[shell.launcher.panels]` | `LCH-08`; plugins are a non-goal; the Panels provider is reached only by prefix and opens the control center (non-goal) |
| Provider prefixes, the `/` provider overview, `provider_prefix`, `[shell.launcher.providers.*]` | `LCH-08` (command prefixes) |
| Application actions: `show_app_actions`, right-click and Shift+Enter menu, `ActivateAction` over D-Bus | `LCH-08` |
| Auto-paste after a copy, `auto_paste` | `LCH-08` |
| Exchange-rate downloads, `fetch_exchange_rates` | `LCH-05`, `NFR-05` |
| Origin indicator, `show_app_origin_indicator` | Point 3 |
| `show_icons`, `colorize_icons`, `compact`, `ignore_mouse`, `list_item_background`, placement keys | `LCH-01`: no other setting; fixed at the reference defaults (centred, icons on, no tint, normal rows, mouse on) |
| `launch_apps_as_systemd_services`, `launch_apps_custom_command` | `LCH-01`; fixed at their defaults: no `systemd-run`, no wrapper |
| `[keybinds]` customisation, `readline_shortcuts` | Not in the requirements; the reference defaults are fixed, GTK's entry shortcuts apply in the field |
| "Reset launcher usage" in the reference's Settings | Not in the requirements (`SCOPE-01`) |
| Query pre-fill over IPC (`panel-toggle launcher <query>`), `panel-open`, `panel-close` | `IPC-01` is complete |
| Overview type-to-launch, closing niri's overview after a launch | Not in the requirements |
| Detail presentation of a single result | Used only by plugin providers |
| Several launcher widgets, middle click to its settings, `custom_image_colorize`, common keys other than those mapped above | `WGT-01`, `DS-44`, point 9, §6.3 |

## Edge cases to test

Ranking (unit tests, no display):

- Every row of "Ranking examples", including the usage table.
- Upper-case query: same result as lower-case. Non-ASCII: `écran` does **not** match `Écran` (ASCII-only lower-casing); the reverse case pair neither.
- Trailing space changes the result (`fire ` above); leading space usually removes all matches.
- A Name longer than 1024 bytes never matches by name; an Exec line longer than 1024 bytes never matches by Exec.
- Two entries with the same Name: equal scores, alphabetical-list order (point 6).
- More than 50 matches: only 50 application rows (plus the calculation row); a heavily used 51st raw match is not shown.
- Empty query: all applications, by launch count, then alphabetically; no limit.
- A usage file that is missing, empty, malformed, or names desktop files that no longer exist: no crash; unknown paths are ignored.

Entries:

- `NoDisplay=true`, `Hidden=true`, `OnlyShowIn=KDE;` under `XDG_CURRENT_DESKTOP=Hyprland`, `NotShowIn=Hyprland;`, and `XDG_CURRENT_DESKTOP=niri:GNOME` with `OnlyShowIn=GNOME;`: hidden, hidden, hidden, hidden, shown.
- A user override in `~/.local/share/applications` with `Hidden=true` hides the system entry of the same id.
- An application installed or removed while the shell runs appears or disappears without a restart; while the launcher is open, by the next keystroke at the latest.
- `Name[de]` set and the locale German: the German name is shown, the English one still matches as an alias.

Launching (unit tests for the Exec preparation, manual for the rest):

- The table of `launch_test` cases, unchanged.
- `Terminal=true` with `$TERMINAL=foot`, with `$TERMINAL` unset (first of the list), with `$TERMINAL=gnome-terminal` (`--` separator), with no terminal installed (launch fails, launcher stays open, log line).
- A missing program: launcher stays open, nothing recorded, a warning logged; the shell does not block or crash (`NFR-04`).
- `Path=/does/not/exist`: launch fails the same way.
- The launched window gets focus on Hyprland, niri and Mango (token in `XDG_ACTIVATION_TOKEN`); a GTK and a Qt application. (Not verifiable here: V1.)
- The launched process is not a child of `shelly` (check `ps -o ppid,sid`) and survives a restart of the shell.
- A `DBusActivatable` application that is already running is activated over D-Bus; one that is not running is started through Exec.

Panel:

- Escape with text in the field closes the launcher; reopening shows an empty field and the first row selected.
- Space types a space; Enter and keypad Enter launch; Enter with no results does nothing.
- Grid: Down from the last full row moves to the last tile; Left from the first tile and Right from the last do nothing; Up/Down move by 5.
- Grid with a calculation row: rows are shown; deleting the digit returns to the grid.
- Page Up/Down move by the visible page and clamp.
- Pasting a two-line text gives one line with a space.
- Opened from a bar on a second output: appears centred on that output. Opened by `shelly msg launcher toggle`: on the focused output. Toggle while open: closes.

Calculator (unit tests against libqalculate):

- The observed table above, on the libqalculate version Shelly builds with; record the version, as rows may differ between versions.
- `command("touch", "/tmp/x")`, `load(...)`, `export(...)`, `plot(...)`: no effect, also after user definitions are loaded (`math_test:30-34`, `53`, `61`, `72`).
- A user definition added in `$XDG_DATA_HOME/qalculate/definitions/variables.xml` is picked up on the next open; removed again, it is gone (`math_test:55-71`).
- No network traffic at start-up or during any query, including `10 USD to EUR` (`NFR-05`).
- Single-character queries (`5`, `e`) never evaluate (2-character minimum, digit filter).
- A slow expression does not freeze the bar or the field.

Widget:

- Default: the `search` glyph. Each curated glyph. A bundled SVG. `file:/…/logo-symbolic.svg` recoloured; `file:/…/logo.svg` in its own colours; a missing or broken file falls back to the default glyph (to decide in code; the reference shows an empty image).
- Display Text and Both with Bold on and off; vertical bar.

## Notes for the port

- **Ranking belongs in `core/`** as a pure function over a plain entry struct (name, generic name, keywords, categories, id, Exec, aliases) plus a usage map, so the tests above need no display (`TEST-01`). Keep the constants exactly: weights 5, 2, 0.8, 0.3, 1.5, 1.0; bonuses 500, 3000, 1500; boost 0.1 per launch, cap 0.5 typed; limit 50; calculator 10000.
- **Use fzy's own algorithm, not a look-alike.** The vendored files are MIT, "Copyright (c) 2014 John Hawthorn" (`third_party/fzy/LICENSE`; `CREDITS.md:50`); the reference builds `match.c` as a static library (`meson.build:139-151`). Shelly can carry the same four files under `third_party/fzy/` with the licence, or port `match.c` into `core/` with the notice; either way add fzy to `THIRD_PARTY_NOTICES.md` (`REF-21`). Keep the reference wrapper's three mappings: `SCORE_MAX` → 1024, `SCORE_MIN` and non-finite → no match, empty pattern → 0.
- **Lower-casing is ASCII-only** in both the entry fields and the query. Using `g_utf8_strdown` or ICU would change scores and orders; do not "improve" it silently.
- **Do not trim the query** for applications; trim it for the calculator.
- **Exec from GIO is already unescaped.** `g_app_info_get_commandline()` returns the value after `GKeyFile` decoding, so the reference's first decoding step would run twice. Read the raw value with `g_key_file_get_value()` on `g_desktop_app_info_get_filename()` (or drop the first step) so `launch_test`'s cases carry over unchanged.
- **Launch with the reference's Exec handling, not `g_app_info_launch()`.** GIO expands `%i`, `%c`, `%k`, chooses its own terminal and always D-Bus-activates `DBusActivatable` applications; `LCH-07` asks for the reference's way. `g_spawn_async()` without `G_SPAWN_DO_NOT_REAP_CHILD` already double-forks and reports a failed `exec` synchronously; add `setsid()` in the child set-up function, the working directory, stdio to `/dev/null`, `G_SPAWN_SEARCH_PATH`, and the environment with `XDG_ACTIVATION_TOKEN` and `DESKTOP_STARTUP_ID`.
- **The token:** `Gdk::Display::get_app_launch_context()` and `get_startup_notify_id()` should give an xdg-activation token tied to the focused surface and the last serial on Wayland; check this on GTK 4.16. Request it **before** the launcher closes, while its surface still has keyboard focus, as the reference does.
- **The D-Bus probe** is synchronous in the reference (200 ms plus 500 ms). Make it asynchronous with GDBus; keep the launcher open until the launch has either succeeded (record, close) or failed (stay open).
- **Usage key is the desktop file's path**, as in the reference; `g_desktop_app_info_get_filename()` gives it.
- **Nix profile switches** are invisible to directory monitors; the reference re-stats its source directories on every open. If `GAppInfoMonitor` misses them too, re-scan on open when the directories' inode or mtime changed.
- **libqalculate is already a Shelly dependency** (`meson.build:67-68`; the dependency table of requirements §8); no new system dependency is needed. The reference's test writes `QALCULATE version="5.13.1"` (`math_test:23`); Ubuntu here has 5.9.0. Pin rows in tests only where versions agree, and set `QALCULATE_USER_DIR` to a temporary directory in tests, as `math_test:39-44` does.
- **`calculateAndPrint` with a time limit** runs the calculation on libqalculate's own thread and waits; on the worker that is fine. Destroy the old `Calculator` before creating a new one: its destructor clears the global `CALCULATOR` pointer the new one sets (`math.cpp:95-98`).
- **The clipboard copy** for Enter on a calculation goes through Shelly's clipboard service once `CLW` is built; until then `Gdk::Clipboard::set_text` on the launcher's display. The launcher closes right after, but the shell process keeps owning the selection.
- **List and grid need virtualised views** (`Gtk::ListView` / `Gtk::GridView`): the empty query lists every installed application. Grid: 5 columns, names on up to two lines.
- **Selection colours** come from `DS-11` (`surface_container_high` for selected rows, `surface_container` for hover), not the reference's `primary` fill.
- **Layer namespace** `shelly-launcher` (`ARCH-25`); keyboard exclusive while open; one panel at a time (`DS-42`).
- **Strings** to reuse: "Search applications…", "Type to search…", "No results found" (`en.json:908`, `862`, `861`). None names the reference (`REF-22`).

## Resolved in M4

| Point | Decision |
|---|---|
| 1, 2, 3 | D146: Simple layout only; rows while a calculation shows; no origin badge |
| 4 | D150: the reference's rule kept; asked as Q31 |
| 5 | D147: GIO, with the three differences accepted |
| 6, 7 | D148: ties alphabetical; `launcher-usage.json` |
| 8, 9, 10 | D151: twelve curated glyphs; `-symbolic.svg`; icon first; bundled SVGs asked as Q32 |
| 11 | D150: a worker; Enter waits for the pending calculation |
| 12 | D149: Hyprland's `focusmonitor` through `Backend::focus_output()` |
