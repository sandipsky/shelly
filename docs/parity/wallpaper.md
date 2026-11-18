# Parity: wallpaper

Parity record for the wallpaper (`REF-10`): the `[wallpaper]`, `[wallpaper.automation]` and `[backdrop]` keys, the renderer and its transition shaders, the slideshow, the picker popup and the backdrop (`WALL-01` to `WALL-08`, `WPW-01` to `WPW-04`, `MON-04`). Reference version: Noctalia **5.5.0** (D31).

## Source

Read from the local checkout `../noctalia-main` on 2026-11-18. Short names:

| Short name | File |
|---|---|
| `wp.cpp`, `wp.h` | `src/shell/wallpaper/wallpaper.cpp`, `.h` (instances, loading, transitions, automation) |
| `geo.cpp` | `src/shell/wallpaper/wallpaper_geometry.cpp` (span, texture coverage) |
| `paths.cpp` | `src/shell/wallpaper/wallpaper_paths.cpp` (folder resolution, monitor overrides) |
| `shuffle.cpp` | `src/shell/wallpaper/wallpaper_shuffle_state.cpp` |
| `prog.cpp` | `src/shell/render/programs/wallpaper_program.cpp` (the twelve transition shaders) |
| `sampling.h` | `src/shell/render/programs/wallpaper_sampling_glsl.h` (fill modes in GLSL) |
| `node.cpp` | `src/shell/render/wallpaper_node.cpp` |
| `cache.cpp` | `lib/render/core/shared_texture_cache.cpp` (decode, halving) |
| `thumbs.cpp` | `lib/render/codecs/thumbnail_service.cpp` |
| `scanner.cpp` | `src/shell/wallpaper/panel/wallpaper_scanner.cpp`; `src/system/directory_scanner.cpp` (image extensions) |
| `panel.cpp` | `src/shell/wallpaper/panel/wallpaper_panel.cpp`, `wallpaper_tile.cpp` |
| `widget.cpp` | `src/shell/bar/widgets/wallpaper_widget.cpp` |
| `backdrop.cpp` | `src/shell/backdrop/backdrop.cpp`, `backdrop_surface.cpp`, `wallpaper_renderer.cpp` |
| `blur.cpp` | `lib/render/programs/blur_program.cpp` |
| `schema.cpp` | `src/config/schema/config_schema_desktop.cpp`; `config_types.h:516-611`; `ranges.h` |
| `overrides.cpp` | `src/config/config_overrides.cpp:2215-2330` (where the chosen wallpaper is stored) |
| `reg.cpp` | `src/shell/settings/settings_registry_appearance.cpp:270-475`; `settings_registry_compositor.cpp` (backdrop); `settings_window_scene.cpp:1957-1977` (picker button) |
| `app.cpp` | `src/app/application_ui.cpp:303-309, 1136-1147` (automation gate and tick) |
| `docs` | `docs/user/desktop/wallpaper.mdx`, `docs/user/bar/widgets/wallpaper.mdx` |
| `en.json` | `assets/translations/en.json` (labels) |

## Settings

### `[wallpaper]`

| Key | Type | Default | Range | Effect | Shelly |
|---|---|---|---|---|---|
| `enabled` | bool | `true` | | Off tears every surface down | Kept |
| `fill_mode` | string | `crop` | `center`, `crop`, `fit`, `stretch`, `repeat`, `span` | How the image is framed (below) | Kept |
| `fill_color` | colour spec | none (transparent) | role or `#RGB[A]`/`#RRGGBB[AA]` | Shown around `center` and `fit`, and while nothing is loaded | Kept; default `surface` (point 2) |
| `transition` | list of effects | all twelve | `fade`, `wipe`, `disc`, `stripes`, `zoom`, `honeycomb`, `vortex`, `pixel`, `diamond`, `golden`, `melt`, `crt` | One is picked at random per change; an empty list changes without a transition | Kept |
| `transition_duration` | float, ms | `1500` | 100 to 30000, step 100 | | Kept, as an integer |
| `edge_smoothness` | float | `0.3` | 0 to 1, step 0.01 | Feathering of the moving edge | Kept |
| `transition_on_startup` | bool | `false` | | The first wallpaper fades in from nothing | Kept |
| `sync_transitions` | bool | `true` | | All outputs share one effect and its random parameters per change | Kept ("same effect on all monitors") |
| `directory` | path | `""` | | Empty: `$XDG_PICTURES_DIR`, then `user-dirs.dirs`, then `~/Pictures` | Kept |
| `directory_light`, `directory_dark` | path | `""` | | Theme-mode folders | **Dropped** (`WALL-03`) |
| `per_monitor_directories` | bool | `false` | | Use `[wallpaper.monitor.<name>] directory` per output | Kept |

### `[wallpaper.monitor.<name>]`

`<name>` is a selector: a connector name, or a whole word of the output's description (the same rule as `[notification] monitors`).

| Key | Type | Effect | Shelly |
|---|---|---|---|
| `directory` | path | This output's folder, while `per_monitor_directories` is on | Kept |
| `directory_light`, `directory_dark` | path | | **Dropped** (`WALL-03`) |
| `enabled` | bool | `false` leaves the output without a Shelly wallpaper | Dropped for now (point 4) |
| `fill_color` | colour spec | This output's fill, whether or not per-monitor folders are on | Dropped for now (point 4) |

### `[wallpaper.automation]`

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `enabled` | bool | `false` | | Kept ("Auto slideshow") |
| `interval_seconds` | int | `1800` | 1 to 86400 | Kept |
| `order` | string | `random` | `random`, `alphabetical` (case-insensitive) | Kept |
| `recursive` | bool | `false` | | Kept ("Include sub-folders") |
| `pause_on_fullscreen` | bool | `false` | | Kept |

### `[backdrop]`

| Key | Type | Default | Range | Shelly |
|---|---|---|---|---|
| `enabled` | bool | `false` | | Kept |
| `blur_intensity` | float | `0.5` | 0 to 1 | Kept |
| `tint_intensity` | float | `0.3` | 0 to 1 | Kept |

### Settings page (`REF-12`, `reg.cpp`)

The reference groups the Wallpaper section as **General** (Enabled, Fill Mode, Fill Color, and the "Wallpaper Panel / Open Panel" button inserted before Fill Mode), **Directories** (Wallpaper Directory with a folder browser, Per-Monitor Directories), **Monitors** (per connected output: Fill Color, Wallpaper Directory while per-monitor folders are on), **Transition** (Transition Effects as a multi-select, Transition Duration slider, Edge Smoothness slider, Animate on Startup, Sync Transitions Across Monitors) and **Automation** (Automatic Rotation, Rotation Interval as a stepper in seconds, Order, Include Subfolders, Pause in Fullscreen). The backdrop's three rows are on its niri page, shown only on niri. Labels and descriptions come from `en.json` (`settings.schema.wallpaper.*`, `settings.schema.backdrop.*`).

## Where the chosen wallpaper lives (`overrides.cpp`)

The picker, IPC and automation never write `config.toml` in the reference: they write its state file (`$XDG_STATE_HOME/noctalia/settings.toml`), `[wallpaper.default] path` for all outputs, `[wallpaper.monitors.<connector>] path` per output, and `[wallpaper.last] path` for the palette. An output uses its own path if it has one, else the default. "All outputs" writes every connected output's path and the default together. A `[wallpaper.default] path` declared in the user's config is read too, but the state file loads last and wins. With nothing chosen the reference shows its bundled image (`REF-22` rules that out: `WALL-07`).

## Rendering (`wp.cpp`, `prog.cpp`, `sampling.h`, `node.cpp`)

- One layer surface per output with usable geometry: namespace `noctalia-wallpaper` (Shelly `shelly-wallpaper`, `ARCH-25`), layer `background`, anchored to all four edges, exclusive zone −1, click-through. Its first frame is held back until the first image has loaded, so the fill colour never flashes before the wallpaper (`holdFirstFrameUntil`).
- A fill (the fill colour) under one shader quad. The quad samples two sources (current and next) with the fill mode, and mixes them by the transition's shader with `progress`.
- **Fill modes** (`sampling.h`), in output pixels: `center` the image 1:1, centred, fill colour outside; `crop` scaled to cover, centred; `fit` scaled to fit, centred, fill colour outside; `stretch` the output's UV; `repeat` 1:1 tiles from the top-left, `GL_REPEAT` wrap set for the draw only; `span` one image covering the bounding box of all outputs' logical rectangles, each output showing its slice (crop on a single output, or without geometry). Outside `[0,1]` UV the fill colour shows.
- **Transitions**: twelve fragment shaders sharing a prologue (sampling) and `sampleSource()`. `progress` is the transition time (linear over `transition_duration`) through ease-in-out cubic. Random parameters per change (`randomizeParams`): wipe `direction` ∈ {0,1,2,3}; disc centre in [0.2, 0.8]²; stripes `stripeCount` round(4..24) and `angle` 0..360; honeycomb `cellSize` 0.02..0.06 and centre; vortex centre; pixel `cellSize` 0.02..0.05 and centre; diamond `cellSize` 0.0345..0.069 and centre; golden centre and angle; melt angle; fade, zoom and crt none. `smoothness` is `edge_smoothness`; `aspectRatio` the output's width / height (1.777 before the first configure). The shader sources are ported verbatim.
- With `sync_transitions` the first output to start a transition after a change picks the effect and parameters; the others reuse them (each with its own aspect ratio). The pick is forgotten at the next change.
- **Switching** (`loadWallpaper`, `beginWallpaperChange`, `redirectActiveTransition`, `finishTransition`):
  - Asked for the path already shown and not transitioning: nothing (a load in progress is cancelled).
  - During a transition: asked for the current path, the transition runs back from where it is (reverse, over the remaining fraction of the duration); for the incoming path, forward again; for any other path, it is queued and loaded when the transition ends (only the last queued path counts).
  - Otherwise the image decodes off the main thread; the current wallpaper stays until it is ready (`WALL-05`). A path already loading is not loaded twice. A failed decode is logged and the current wallpaper stays.
  - Ready with nothing shown yet: shown at once, unless `transition_on_startup` (and the effect list is not empty): then a transition from a transparent colour (`WALL-08`).
  - Ready otherwise: a transition from current to next; at its end next becomes current. With an empty effect list the change is instant.
  - An output whose path becomes empty drops its images and shows the fill.
- **Decoding and downscaling** (`cache.cpp`, `geo.cpp`): decoded once per path and coverage, shared by outputs. For `crop`, `fit`, `stretch` and `span` the coverage is the output's size in physical pixels (`span`: the whole desktop's bounding box × the output's scale); the image is halved, averaging 2 × 2 blocks (an odd last row or column dropped), while both halves still cover it. `center` and `repeat` keep full resolution. Textures are mipmapped.
- **Formats** (`scanner.cpp`): `.jpg .jpeg .png .webp .jxl .bmp .gif .heic .heif .avif`, case-insensitive. The picker and the slideshow list only these.
- Output added: an instance is created with its own path; removed: dropped with its textures. A geometry change refreshes the coverage; with `span` every output's slice is refreshed.
- `fill_mode`, `fill_color` and `edge_smoothness` apply to the shown wallpaper at once; `enabled` off tears everything down, on builds it again.

## Slideshow (`wp.cpp:920-1135`, `shuffle.cpp`, `app.cpp`)

- Candidates: the image files of the resolved folder (`recursive`: every sub-folder too, symlinked folders followed, each real folder once).
- At start-up, with automation on, one new wallpaper is picked at once (for every output, or per output with per-monitor folders), and the interval starts then.
- Then every `interval_seconds` after the last change. **Any** change (picker, IPC, automation) restarts the interval.
- `alphabetical`: candidates sorted by natural, case-insensitive order of the full path ("image(2)" before "image(10)"), the one after the current path, wrapping; the first when the current path is not among them.
- `random`: a shuffle without repeats per scope (`global`, or `output:<connector>` with per-monitor folders) and folder: a path picked is remembered as seen; the current path counts as seen; when everything was seen the memory restarts (keeping the current one). The memory is kept in `$XDG_STATE_HOME/noctalia/wallpaper_shuffle.json` (version 2: `{"scopes": {scope: {folder: [paths]}}}`).
- Without per-monitor folders one path is picked and applied to every output and the default; with them each output picks from its own folder.
- A gate holds rotation while the lock screen is up, and with `pause_on_fullscreen` while any window is fullscreen (through wlr-foreign-toplevel-management; no effect without it). A switch that came due meanwhile happens when the gate opens. The reference ticks every second and also reports its next deadline to its time source.

## Picker panel (`panel.cpp`)

The reference's panel is a 980 × 700 browser: toolbar (monitor selector ALL/each output, folder navigation, filter, Flatten, sort by name/date/random, refresh, a colour wallpaper, favourites, theme controls), then a grid of tiles at least 180 px wide, thumbnails at 0.78 height/width with the file name below (`wallpaperShowNames`, default on). The tile of the wallpaper shown on the selected output (or the default for ALL) is highlighted. A click or Enter applies the tile and the panel stays open. Arrows move the selection. Thumbnails decode on 2 to 4 workers and are cached as WebP in `$XDG_CACHE_HOME/noctalia/thumbnails/`, named by a hash of path, file size, modification time, size and a cache version; a cached file that fails to decode is deleted and made again.

## Widget (`widget.cpp`, `docs`)

A glyph, `wallpaper-selector` by default (settings `glyph`, `custom_image`, `custom_image_colorize`), that toggles the picker panel.

## Backdrop (`backdrop.cpp`, `blur.cpp`)

- Only on niri (`isSupportedForCurrentCompositor`), only while `[backdrop] enabled`. One surface per output: namespace `noctalia-backdrop` (Shelly `shelly-backdrop`), layer `background`, all edges, exclusive zone −1, click-through. It shows in niri's overview only with the user's layer rule `place-within-backdrop true` on that namespace.
- Content: the output's current wallpaper drawn with the fill mode and no transition, then a separable Gaussian blur (81-tap loop, σ = radius / 2), three rounds of horizontal then vertical, radius `blur_intensity` × 40 texels (skipped below 0.5), then the `surface` colour blended over at `tint_intensity` (premultiplied, skipped at 0.001 or less). Rendered once into an offscreen buffer and reused until the wallpaper, size, scale or the three values change. It follows the wallpaper when a new one has loaded (no transition).

## Points to decide

| # | Point | Reference | Proposal |
|---|---|---|---|
| 1 | Where the chosen wallpaper is kept | Its state file; also reads a declarative `[wallpaper.default] path` | `$XDG_STATE_HOME/shelly/wallpaper.json` (`{"default": path, "outputs": {connector: path}}`, mode 0600, written on a worker), not `config.toml`: the slideshow would otherwise rewrite the user's config every half hour and strip its comments (`CFG-05`). The declarative key is not read; asked as a question |
| 2 | Fill colour default | Unset, so transparent | `WALL-07` makes the fill colour what shows without a wallpaper, so it needs a colour: the `surface` role (`#0B0B0E`), the colour of the bar |
| 3 | Settings groups | General, Directories, Monitors, Transition, Automation; Backdrop on the niri page | `WALL-02`'s four: **General** (picker button, enabled, folder, fill mode, fill colour, per-monitor folders and the per-output folders), **Transitions**, **Slideshow**, **Backdrop**. The requirement is the more specific source |
| 4 | Per-monitor `enabled` and `fill_color` | Kept in the override table | `WALL-02` lists only "per-monitor folders"; the two others are left out (`SCOPE-01`) and asked as a question |
| 5 | Picker content | The browser above | `WPW-02` exactly: the grid, then Transition, Auto slideshow and Slideshow interval. No folder navigation, filter, sort, refresh, colours, favourites or theme controls (`WALL-03`, `SCOPE-01`). The grid lists the folder's images in natural name order with the file name under each; with "Include sub-folders" on it also lists their images, as the reference's Flatten, so the picker offers what the slideshow can pick. The folder is the global one, or with per-monitor folders the one of the output the popup is on (`WPW-04`). The panel stays open after a pick. Arrows move, Enter and click apply, Escape closes |
| 6 | Effect selector | A multi-select list | A set of toggle chips, one per effect, the same component on the page and in the popup (`DS-20`). None selected changes without a transition, as an empty list does in the reference |
| 7 | Interval control | A stepper in seconds, step 1 | A stepper stepping a minute at a time and reading as a duration ("30 min", "1 h 30 min", "45 s"). The range stays 1 to 86400 seconds |
| 8 | Transitions with GTK's animations off | Still played | Instant (§4.2, reduced motion) |
| 9 | Decoding | Its own codecs (libwebp, libjxl, libheif) | gdk-pixbuf on a worker, which already decodes PNG and JPEG and takes WebP, AVIF, HEIF and JPEG XL from installed loaders (or glycin): `WALL-06`'s WebP needs `webp-pixbuf-loader`, or a gdk-pixbuf built with glycin, at run time. The embedded orientation of photos is applied. The halving reaches the reference's sizes, decoded straight at that size where the loader can (JPEG decodes scaled far faster); an image still larger than the GL's maximum texture size is halved further (the reference would fail to upload it) |
| 10 | Thumbnails | WebP in its cache | JPEG (opaque, quality 90) in `$XDG_CACHE_HOME/shelly/thumbnails/`, same key; decoded at the needed size (`gdk_pixbuf_new_from_file_at_scale`) on two workers, only for tiles that are on screen |
| 11 | GL | Its own GLES renderer | A `GtkGLArea` per output (`ARCH-23`). The shaders stay GLSL ES 1.00 verbatim; a short prologue lets them compile on a desktop GL core context too. If GL cannot be had at all, a GTK-drawn fallback keeps the fill modes and cross-fades instead of the effect (`NFR-04`) |
| 12 | Texture sharing | One GPU texture shared by all outputs | One decode shared by outputs with the same coverage; each output uploads its own texture (each `GtkGLArea` has its own context) |
| 13 | Slideshow timing | A once-a-second tick | One timer set to the next deadline (`NFR-02`). The fullscreen check binds wlr-foreign-toplevel-management only while pause-on-fullscreen and the slideshow are both on. The lock-screen hold arrives with M7 (`LOCK-24`) |
| 14 | First frame | Held until the first image is in | The window is presented once the first image is decoded, or failed, or there is none; at most 2 s after start-up, so a slow decode still shows the fill |
| 15 | Backdrop outside niri | Settings rows hidden | Shown disabled with "Only niri shows a backdrop in its overview" (`SET-15`); no surfaces |
| 16 | Backdrop tint | `palette.surface` | Shelly's `surface` token |
| 17 | Shuffle memory | `wallpaper_shuffle.json` in its state directory | The same layout in `$XDG_STATE_HOME/shelly/wallpaper-shuffle.json`, mode 0600, on a worker |
| 18 | Picker button in Settings | Calls the panel in-process | Settings runs `shelly msg wallpaper toggle` (the IPC of `IPC-01`); disabled with a reason while the shell is not running (`SET-14`) |
| 19 | Folder field | Text field with a folder browser | A text field with a folder button that opens GTK's file dialog in folder mode, as the launcher's SVG choice does (D151); the placeholder names the resolved Pictures folder |
| 20 | Widget | `glyph`, `custom_image`, `custom_image_colorize` | `WPW-01` lists only "Open near widget": the glyph is fixed to the reference default `wallpaper-selector`, which its glyph aliases resolve to Tabler `library-photo` (the widget editor already uses it, D90); the three keys are not kept |

## Dropped, and why

| What | Why |
|---|---|
| `directory_light`, `directory_dark` (global and per monitor), wallpaper-derived colours, `[[wallpaper.favorite]]` and the panel's theme controls, `color:#hex` wallpapers, the panel's monitor selector | `WALL-03` |
| KDE Plasma wallpaper sync (`dbus-send` to `plasmashell`) | Not a target compositor; nothing in the requirements asks for it |
| IPC `wallpaper-set`, `-get`, `-random`, `-next`, `-previous` | `IPC-01` is the complete set |
| Externally managed outputs (mpvpaper plugin) | Plugins are a non-goal (§1.3) |
| The bundled default image | `REF-22`, `WALL-07` |
| `[wallpaper.last]` | Feeds the theme engine's palette (§1.3) |
| Panel folder navigation, filter, sort, refresh, Flatten switch | Not in `WPW-02` (`SCOPE-01`); sub-folders follow `automation.recursive` (point 5) |
| Widget `glyph`, `custom_image`, `custom_image_colorize` | Not in `WPW-01` (point 20) |
| GPU reset recovery | GTK owns the GL context and recreates it; the area re-uploads on realize |

## Edge cases to test

- First start, no wallpaper chosen: the fill colour; choosing one in the picker shows it with a transition; restart: it shows at once without one (`WALL-08`); with `transition_on_startup` it fades in.
- Each effect, at durations 500 and 3000 ms and smoothness 0 and 1; picking a new wallpaper mid-transition (queued), picking the previous one mid-transition (reverses).
- Each fill mode on an image smaller and larger than the output, portrait and landscape; `span` across two outputs side by side, and after one is moved or removed.
- A 16000 × 9000 image (halved, no stall of the bar); a corrupt file (logged, current stays); a WebP, a PNG with alpha (fill shows through), a JPEG photo with EXIF rotation.
- Hot-plug: add an output (it gets the wallpaper at once), remove one mid-transition, remove all and add one back.
- Slideshow: 10 s interval, random and alphabetical, sub-folders, an empty folder (nothing happens), a fullscreen window with pause on (held, switches after leaving fullscreen); a pick from the picker restarts the interval; per-monitor folders.
- Picker: hundreds of images (scroll stays smooth, only visible thumbnails decode, second open from cache), current highlighted, keyboard, an empty or missing folder (empty state), Settings and popup editing the same three keys live (`WPW-03`).
- `enabled = false` and back; fill colour and fill mode changed while shown.
- Backdrop on niri with the layer rule; elsewhere disabled in Settings.

## Resolved in M6

| Point | Decision |
|---|---|
| 1 | D182; asked as Q43 |
| 2 | D183; asked as Q45 |
| 3, 4 | D184; point 4 asked as Q44 |
| 5, 10 | D195; sub-folders asked as Q47 |
| 6, 7, 19 | D185 |
| 8 | D189; asked as Q46 |
| 9 | D190 |
| 11, 12 | D188 |
| 13, 17 | D194; the start-up pick asked as Q48 |
| 14 | D191 |
| 15, 16 | D193 |
| 18 | D186 |
| 20 | D196 |

## Notes for the port

- Keep the pure parts in `core/` and test them: fill-mode geometry, span and coverage, halving, transition parameters, the per-output switching state machine, alphabetical and shuffle picks, natural order, the state file.
- Keep the MIT notice on the ported shaders and logic (`REF-21`).
- Decoding, folder scans, thumbnail work and the state files run on workers (`NFR-01`).
