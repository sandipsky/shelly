# Shelly configuration reference

<!-- Generated from the config schema (src/core/config/schema.cpp) by `meson compile -C build config-doc`.
     Do not edit by hand: `meson test` fails when this file and the schema disagree. -->

Shelly reads one file, `$XDG_CONFIG_HOME/shelly/config.toml` (usually `~/.config/shelly/config.toml`).

- A missing file, or a missing key, means the default.
- A value out of range is clamped. A value of the wrong type, or one that is not in the list of allowed
  values, is replaced by the default. Either way Shelly logs it and keeps running.
- A file with a syntax error is ignored as a whole and the last good configuration stays in effect.
- Changes are picked up while Shelly runs; nothing needs a restart.
- The Settings app writes this file too. It keeps keys it does not know, but not comments or formatting.
- `shelly --check-config` validates the file and prints every problem with its line number.

This reference lists the settings that exist so far. Settings of features that follow the reference
implementation are added as those features land.

Keys holding `<name>` belong to tables you name yourself, any number of them: `<name>` stands for
the table's name, made of letters, digits, `-` and `_` (for example `[notification.filter.mail]`).

## Appearance

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `appearance.font_family` | Fonts › Font family | string | `""` | Any text | Font for every Shelly surface and for the system UI font. Until one is chosen, the system font stays as it is. | `APP-01` |
| `appearance.system_font_size` | Fonts › Font size | integer | `0` | 8 to 20, or 0 | Size of the system UI font; text inside Shelly is not affected. Until one is chosen, the system size stays as it is. | `APP-02` |

## Bar

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `bar.position` | Layout › Position | choice | `"top"` | `"top"`, `"bottom"`, `"left"`, `"right"` | Screen edge the bar sits on. | `BAR-02` |
| `bar.thickness` | Layout › Height | integer | `34` | 24 to 64 | Thickness of the bar: its height at the top or bottom, its width at the left or right. | `BAR-01` |
| `bar.autohide` | Layout › Auto-hide | choice | `"off"` | `"off"`, `"on"`, `"smart"` | On hides the bar until the pointer reaches its screen edge. Smart shows it only while the workspace is empty. | `BAR-07` |
| `bar.color` | Style › Colour | colour | `"#0B0B0E"` | `"#RRGGBB"` or `"#RGB"` | Background colour of the bar. Text and icons switch between light and dark to stay readable. | `BAR-04` |
| `bar.background_opacity` | Style › Opacity | number | `1.0` | 0.0 to 1.0 | Opacity of the bar background. Widgets stay fully opaque. | `BAR-03` |
| `bar.font_size` | Style › Font size | integer | `13` | 9 to 20 | Size of widget text. Glyphs scale with it. | `BAR-05` |
| `bar.font_weight` | Style › Font boldness | integer | `500` | `400` (Regular), `500` (Medium), `600` (Semibold), `700` (Bold) | Weight of widget text. Some widgets can override it. | `BAR-06` |
| `bar.start` | Widgets › Start widgets | list | `["launcher", "workspaces", "active_window"]` | A list of: `"launcher"`, `"workspaces"`, `"active_window"`, `"clock"`, `"weather"`, `"cpu"`, `"ram"`, `"gpu"`, `"disk"`, `"wallpaper"`, `"clipboard"`, `"network"`, `"bluetooth"`, `"audio"`, `"battery"`, `"notifications"`, `"session"` | Widgets in this lane, in order. Each of the seventeen widgets sits in exactly one lane. | `BAR-08` |
| `bar.center` | Widgets › Center widgets | list | `["clock"]` | A list of: `"launcher"`, `"workspaces"`, `"active_window"`, `"clock"`, `"weather"`, `"cpu"`, `"ram"`, `"gpu"`, `"disk"`, `"wallpaper"`, `"clipboard"`, `"network"`, `"bluetooth"`, `"audio"`, `"battery"`, `"notifications"`, `"session"` | Widgets in this lane, in order. Each of the seventeen widgets sits in exactly one lane. | `BAR-08` |
| `bar.end` | Widgets › End widgets | list | `["weather", "cpu", "ram", "gpu", "disk", "wallpaper", "clipboard", "network", "bluetooth", "audio", "battery", "notifications", "session"]` | A list of: `"launcher"`, `"workspaces"`, `"active_window"`, `"clock"`, `"weather"`, `"cpu"`, `"ram"`, `"gpu"`, `"disk"`, `"wallpaper"`, `"clipboard"`, `"network"`, `"bluetooth"`, `"audio"`, `"battery"`, `"notifications"`, `"session"` | Widgets in this lane, in order. Each of the seventeen widgets sits in exactly one lane. | `BAR-08` |

### Bar › Widgets › Launcher

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.launcher.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Launcher widget is shown on the bar. | `WGT-01` |
| `widget.launcher.display` | Display › Display | choice | `"icon"` | `"icon"`, `"text"`, `"both"` | What the launcher button shows. | `LW-01` |
| `widget.launcher.icon` | Display › Icon | string | `""` | Any text | A Tabler glyph name, "bundled:<name>" or "file:/path/to/icon.svg". Empty uses the default glyph. Shown only when `widget.launcher.display` is `icon` or `both`. | `LW-02` |
| `widget.launcher.text` | Display › Text | string | `"Apps"` | Any text | Label shown on the launcher button. Shown only when `widget.launcher.display` is `text` or `both`. | `LW-03` |
| `widget.launcher.bold` | Display › Bold text | boolean | `false` | `true`, `false` | Use weight 700 instead of the bar's font boldness. Shown only when `widget.launcher.display` is `text` or `both`. | `LW-04` |

### Bar › Widgets › Workspaces

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.workspaces.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Workspaces widget is shown on the bar. | `WGT-01` |
| `widget.workspaces.type` | General › Type | choice | `"fixed"` | `"fixed"`, `"dynamic"` | Fixed always shows a set number of workspaces. Dynamic shows the ones the compositor reports. | `WS-01` |
| `widget.workspaces.count` | General › Number of workspaces | integer | `6` | 1 to 20 | How many workspaces the widget shows. Shown only when `widget.workspaces.type` is `fixed`. | `WS-02` |
| `widget.workspaces.scroll_wrap` | General › Scroll wraparound | boolean | `false` | `true`, `false` | Scrolling past the last workspace continues at the first, and the other way round. | `WS-04` |
| `widget.workspaces.style` | Appearance › Style | choice | `"minimal"` | `"pills"`, `"minimal"`, `"circle"`, `"rectangular"` | Shape of the workspace indicators. | `WS-05` |
| `widget.workspaces.show_labels` | Appearance › Show labels | boolean | `true` | `true`, `false` | Show the workspace number on each indicator. Editable only when `widget.workspaces.style` is `pills` or `circle` or `rectangular`. | `WS-03` |
| `widget.workspaces.focused_color` | Colours › Focused colour | choice | `"primary"` | `"primary"`, `"secondary"`, `"tertiary"`, `"error"`, `"on_surface"`, `"on_surface_variant"`, `"surface_container"`, `"outline_variant"`, `"gnome:blue"`, `"gnome:teal"`, `"gnome:green"`, `"gnome:yellow"`, `"gnome:orange"`, `"gnome:red"`, `"gnome:pink"`, `"gnome:purple"`, `"gnome:slate"` | Colour of the focused workspace. | `WS-06` |
| `widget.workspaces.occupied_color` | Colours › Occupied colour | choice | `"secondary"` | `"primary"`, `"secondary"`, `"tertiary"`, `"error"`, `"on_surface"`, `"on_surface_variant"`, `"surface_container"`, `"outline_variant"`, `"gnome:blue"`, `"gnome:teal"`, `"gnome:green"`, `"gnome:yellow"`, `"gnome:orange"`, `"gnome:red"`, `"gnome:pink"`, `"gnome:purple"`, `"gnome:slate"` | Colour of workspaces that have windows. | `WS-07` |
| `widget.workspaces.empty_color` | Colours › Empty colour | choice | `"secondary"` | `"primary"`, `"secondary"`, `"tertiary"`, `"error"`, `"on_surface"`, `"on_surface_variant"`, `"surface_container"`, `"outline_variant"`, `"gnome:blue"`, `"gnome:teal"`, `"gnome:green"`, `"gnome:yellow"`, `"gnome:orange"`, `"gnome:red"`, `"gnome:pink"`, `"gnome:purple"`, `"gnome:slate"` | Colour of workspaces without windows. | `WS-08` |
| `widget.workspaces.urgent_color` | Colours › Urgent colour | choice | `"error"` | `"primary"`, `"secondary"`, `"tertiary"`, `"error"`, `"on_surface"`, `"on_surface_variant"`, `"surface_container"`, `"outline_variant"`, `"gnome:blue"`, `"gnome:teal"`, `"gnome:green"`, `"gnome:yellow"`, `"gnome:orange"`, `"gnome:red"`, `"gnome:pink"`, `"gnome:purple"`, `"gnome:slate"` | Colour of a workspace with a window that wants attention. | `WS-09` |

### Bar › Widgets › Active window

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.active_window.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Active window widget is shown on the bar. | `WGT-01` |
| `widget.active_window.display` | Display › Display | choice | `"both"` | `"icon"`, `"text"`, `"both"` | Show the application icon, the text, or both. | `AW-01` |
| `widget.active_window.text` | Display › Text | choice | `"title"` | `"title"`, `"app_name"` | Show the window's title, or the application's name from its desktop entry. Shown only when `widget.active_window.display` is `text` or `both`. | `AW-08` |
| `widget.active_window.empty_text` | Display › Text when no window is active | string | `""` | Any text | Shown when no window has focus. Empty shows nothing. | `AW-02` |
| `widget.active_window.bold` | Display › Bold text | boolean | `false` | `true`, `false` | Use weight 700 instead of the bar's font boldness. | `AW-03` |

### Bar › Widgets › Clock

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.clock.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Clock widget is shown on the bar. | `WGT-01` |
| `widget.clock.format` | Format › Format | string | `"{:%H:%M}"` | Any text | What the clock shows, in strftime tokens such as %H:%M. A line break (\n) gives two lines. | `CLK-01` |
| `widget.clock.vertical_format` | Format › Format on a vertical bar | string | `""` | Any text | Used when the bar is at the left or right. Empty splits the format above at its colons and spaces. | `CLK-01` |
| `widget.clock.tooltip_format` | Format › Tooltip format | string | `"{:%A, %B %d, %Y}"` | Any text | What the tooltip shows. Empty means no tooltip. | `CLK-01` |
| `widget.clock.timezone` | Format › Time zone | time zone | `""` | A time zone name, or empty | A zone name such as Europe/Berlin, for a clock in another zone. Empty uses the system's zone. | `CLK-01` |
| `widget.clock.font_weight` | Display › Font boldness | integer | `0` | `0` (Inherit from bar), `400` (Regular), `500` (Medium), `600` (Semibold), `700` (Bold) | Weight of the clock text. Overrides the bar's font boldness for this widget only. | `CLK-02` |
| `widget.clock.show_week_numbers` | Popup › Week numbers | boolean | `false` | `true`, `false` | Show ISO 8601 week numbers beside the calendar's month grid. | `CLK-04` |
| `widget.clock.calendar` | Popup › Calendar | choice | `"ad"` | `"ad"`, `"bs"` | Which calendar the popup opens in: AD (Gregorian) or BS (Bikram Sambat). | `CLK-05` |

### Bar › Widgets › Weather

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.weather.visible` | Widget › Show on bar | boolean | `false` | `true`, `false` | Whether the Weather widget is shown on the bar. | `WGT-01` |
| `widget.weather.unit` | Weather › Temperature unit | choice | `"celsius"` | `"celsius"`, `"fahrenheit"` | Unit for the temperature on the bar and in the tooltip. | `WX-02` |
| `location.name` | Location › Location | string | `""` | Any text | Place used for weather and for sunrise and sunset. Chosen with the location search. | `WX-01` |
| `location.latitude` | Location › Latitude | number | Not set | -90.0 to 90.0 | Latitude of the chosen place in degrees. Written by the location search. | `WX-04` |
| `location.longitude` | Location › Longitude | number | Not set | -180.0 to 180.0 | Longitude of the chosen place in degrees. Written by the location search. | `WX-04` |

### Bar › Widgets › CPU

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.cpu.visible` | Widget › Show on bar | boolean | `false` | `true`, `false` | Whether the CPU widget is shown on the bar. | `WGT-01` |
| `widget.cpu.show_percentage` | Display › Show value | boolean | `true` | `true`, `false` | Show the CPU's usage or temperature next to the glyph. | `CPU-01` |
| `widget.cpu.value` | Display › Value | choice | `"usage"` | `"usage"`, `"temperature"` | What the value shows: usage in percent, or the temperature in °C. Clicking the widget switches it. Shown only when `widget.cpu.show_percentage` is `true`. | `CPU-02` |

### Bar › Widgets › RAM

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.ram.visible` | Widget › Show on bar | boolean | `false` | `true`, `false` | Whether the RAM widget is shown on the bar. | `WGT-01` |
| `widget.ram.show_percentage` | Display › Show value | boolean | `true` | `true`, `false` | Show the memory in use next to the glyph. | `RAM-01` |
| `widget.ram.value` | Display › Value | choice | `"percentage"` | `"percentage"`, `"used"` | What the value shows: the share of memory in use, or the amount in GiB. Clicking the widget switches it. Shown only when `widget.ram.show_percentage` is `true`. | `RAM-02` |

### Bar › Widgets › GPU

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.gpu.visible` | Widget › Show on bar | boolean | `false` | `true`, `false` | Whether the GPU widget is shown on the bar. | `WGT-01` |
| `widget.gpu.show_percentage` | Display › Show value | boolean | `true` | `true`, `false` | Show the graphics card's usage or temperature next to the glyph. | `GPU-01` |
| `widget.gpu.value` | Display › Value | choice | `"usage"` | `"usage"`, `"temperature"` | What the value shows: usage in percent, or the temperature in °C. Clicking the widget switches it. Shown only when `widget.gpu.show_percentage` is `true`. | `GPU-02` |
| `widget.gpu.device` | Display › Graphics card | choice | `"discrete"` | `"discrete"`, `"integrated"` | Which card the widget reports, on a machine with both. A machine with one kind shows that one. | `GPU-03` |

### Bar › Widgets › Disk

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.disk.visible` | Widget › Show on bar | boolean | `false` | `true`, `false` | Whether the Disk widget is shown on the bar. | `WGT-01` |
| `widget.disk.show_percentage` | Display › Show value | boolean | `true` | `true`, `false` | Show how full the root partition is next to the glyph. | `DISK-01` |
| `widget.disk.value` | Display › Value | choice | `"percentage"` | `"percentage"`, `"used"` | What the value shows: the share of the root partition in use, or the amount in GiB. Clicking the widget switches it. Shown only when `widget.disk.show_percentage` is `true`. | `DISK-02` |

### Bar › Widgets › Wallpaper

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.wallpaper.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Wallpaper widget is shown on the bar. | `WGT-01` |
| `widget.wallpaper.open_near_widget` | Popup › Open near widget | boolean | `false` | `true`, `false` | Open the wallpaper popup next to the widget instead of centred. | `WPW-01` |

### Bar › Widgets › Clipboard

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.clipboard.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Clipboard widget is shown on the bar. | `WGT-01` |
| `widget.clipboard.enabled` | General › Record clipboard history | boolean | `true` | `true`, `false` | Record copied text and images, and offer them in the clipboard panel. Off records and stores nothing. | `CLW-03` |
| `widget.clipboard.keep_from_closed_apps` | General › Keep clipboard from closed apps | boolean | `true` | `true`, `false` | Keep the last copied item available to paste after the application you copied it from closes. | `CLW-03` |
| `widget.clipboard.history_max_entries` | General › History size | integer | `100` | 10 to 10000 | Most unpinned entries kept in clipboard history. Pinned entries do not count. Editable only when `widget.clipboard.enabled` is `true`. | `CLW-03` |
| `widget.clipboard.confirm_clear_history` | General › Confirm clear history | boolean | `true` | `true`, `false` | Ask before clearing the history or deleting an unpinned entry. Pinned entries always ask. Editable only when `widget.clipboard.enabled` is `true`. | `CLW-03` |
| `widget.clipboard.auto_paste` | General › Auto-paste | choice | `"auto"` | `"off"`, `"auto"`, `"ctrl_v"`, `"ctrl_shift_v"`, `"shift_insert"` | Paste a chosen entry into the focused window. Auto uses Ctrl+Shift+V for text and Ctrl+V for images. Editable only when `widget.clipboard.enabled` is `true`. | `CLW-03` |
| `widget.clipboard.image_action_command` | General › Image action command | string | `""` | Any text | Command offered on image entries, such as "gimp {path}" or "satty -f -". {path} is the image file; without it the image arrives on standard input. Editable only when `widget.clipboard.enabled` is `true`. | `CLW-03` |

### Bar › Widgets › Network

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.network.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Network widget is shown on the bar. | `WGT-01` |
| `widget.network.show_label` | Display › Show label | boolean | `false` | `true`, `false` | Show the Wi-Fi network name, or "Ethernet", next to the glyph. Editable only when `bar.position` is `top` or `bottom`. | `NET-01` |

### Bar › Widgets › Bluetooth

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.bluetooth.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Bluetooth widget is shown on the bar. | `WGT-01` |
| `widget.bluetooth.show_label` | Display › Show label | boolean | `false` | `true`, `false` | Show the name of the connected device next to the glyph. Editable only when `bar.position` is `top` or `bottom`. | `BTW-01` |
| `widget.bluetooth.connect_when_enabled` | General › Connect devices when Bluetooth turns on | boolean | `false` | `true`, `false` | Connect paired, trusted devices when Bluetooth turns on, at start-up, and after resume. | `BTW-01` |
| `widget.bluetooth.connection_notifications` | General › Device connection notifications | boolean | `false` | `true`, `false` | Show a notification when a device connects or disconnects on its own, or when a connection you start fails. | `BTW-01` |

### Bar › Widgets › Audio

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.audio.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Audio widget is shown on the bar. | `WGT-01` |
| `widget.audio.show_percentage` | Display › Show percentage | boolean | `false` | `true`, `false` | Show the output volume as a percentage next to the glyph. | `AUD-01` |

### Bar › Widgets › Battery

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.battery.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Battery widget is shown on the bar. | `WGT-01` |
| `widget.battery.show_percentage` | Display › Show percentage | boolean | `true` | `true`, `false` | Show the charge level as a percentage next to the glyph. | `BAT-01` |

### Bar › Widgets › Notifications

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.notifications.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Notifications widget is shown on the bar. | `WGT-01` |
| `widget.notifications.hide_when_no_unread` | Display › Hide when nothing is new | boolean | `false` | `true`, `false` | Hide the widget while there are no unread notifications. | `NTW-01` |

### Bar › Widgets › Session

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `widget.session.visible` | Widget › Show on bar | boolean | `true` | `true`, `false` | Whether the Session widget is shown on the bar. | `WGT-01` |
| `widget.session.actions` | Actions › Actions | list | `["lock", "logout", "suspend", "reboot", "shutdown"]` | A list of: `"lock"`, `"logout"`, `"suspend"`, `"reboot"`, `"shutdown"` | Order of the actions in the session panel. | `SES-01` |
| `widget.session.hidden_actions` | Actions › Hidden actions | list | `[]` | A list of: `"lock"`, `"logout"`, `"suspend"`, `"reboot"`, `"shutdown"` | Actions left out of the session panel. | `SES-01` |
| `widget.session.display` | Layout › Display | choice | `"grid"` | `"grid"`, `"list"` | Large square buttons, or one action per row. | `SES-02` |
| `widget.session.grid_rows` | Layout › Grid rows | choice | `"single"` | `"single"`, `"multiple"` | Keep every action in one row, or wrap onto several rows. Shown only when `widget.session.display` is `grid`. | `SES-03` |
| `widget.session.open_near_widget` | Layout › Open near widget | boolean | `false` | `true`, `false` | Open the session panel next to the widget instead of centred. | `SES-04` |

## Wallpaper

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `wallpaper.enabled` | General › Show wallpaper | boolean | `true` | `true`, `false` | Draw the wallpaper behind the windows on every monitor. Off leaves the background to another program. | `WALL-01` |
| `wallpaper.directory` | General › Wallpaper folder | string | `""` | Any text | Folder the picker and the slideshow take images from. Empty uses your Pictures folder. | `WALL-02` |
| `wallpaper.fill_mode` | General › Fill mode | choice | `"crop"` | `"center"`, `"crop"`, `"fit"`, `"stretch"`, `"repeat"`, `"span"` | How a wallpaper fits the screen. Span stretches one image across all monitors. | `WALL-02` |
| `wallpaper.fill_color` | General › Fill colour | colour or role | `"surface"` | `"#RRGGBB"`, `"#RGB"`, or a palette role: `"outline_variant"`, `"surface"`, `"surface_container_low"`, `"surface_container"`, `"surface_container_high"`, `"on_surface"`, `"on_surface_variant"`, `"primary"`, `"on_primary"`, `"secondary"`, `"on_secondary"`, `"tertiary"`, `"on_tertiary"`, `"error"`, `"on_error"`, `"hover"`, `"on_hover"` | Shown around a wallpaper that does not cover the screen, and when none is chosen. A palette role or a hex colour. | `WALL-07` |
| `wallpaper.per_monitor_directories` | General › Per-monitor folders | boolean | `false` | `true`, `false` | Give each monitor its own wallpaper folder. The picker then sets the wallpaper of its own monitor only. | `WALL-02` |
| `wallpaper.monitor.<name>.directory` | General › Monitor folder | string | `""` | Any text | This monitor's wallpaper folder. Empty uses the wallpaper folder above. Shown only when `wallpaper.per_monitor_directories` is `true`. | `WALL-02` |
| `wallpaper.transition` | Transitions › Transition | list | `["fade", "wipe", "disc", "stripes", "zoom", "honeycomb", "vortex", "pixel", "diamond", "golden", "melt", "crt"]` | A list of: `"fade"`, `"wipe"`, `"disc"`, `"stripes"`, `"zoom"`, `"honeycomb"`, `"vortex"`, `"pixel"`, `"diamond"`, `"golden"`, `"melt"`, `"crt"` | Effects a wallpaper change picks from at random. With none chosen, wallpapers change without a transition. | `WALL-02` |
| `wallpaper.transition_duration` | Transitions › Duration | number | `1500.0` | 100.0 to 30000.0 | How long a transition between wallpapers lasts. | `WALL-02` |
| `wallpaper.edge_smoothness` | Transitions › Edge smoothness | number | `0.3` | 0.0 to 1.0 | How soft the moving edge of a transition is. | `WALL-02` |
| `wallpaper.transition_on_startup` | Transitions › Transition on startup | boolean | `false` | `true`, `false` | Fade the first wallpaper in when Shelly starts, instead of showing it at once. | `WALL-08` |
| `wallpaper.sync_transitions` | Transitions › Same effect on all monitors | boolean | `true` | `true`, `false` | Use one effect on every monitor for each change. | `WALL-02` |
| `wallpaper.automation.enabled` | Slideshow › Auto slideshow | boolean | `false` | `true`, `false` | Change the wallpaper on a timer, and pick a new one when Shelly starts. | `WALL-02` |
| `wallpaper.automation.interval_seconds` | Slideshow › Slideshow interval | integer | `1800` | 1 to 86400 | Time between wallpaper changes. Any change, also from the picker, starts it again. Editable only when `wallpaper.automation.enabled` is `true`. | `WALL-02` |
| `wallpaper.automation.order` | Slideshow › Order | choice | `"random"` | `"random"`, `"alphabetical"` | Random shows every image once before repeating one. Alphabetical goes through them by name. Editable only when `wallpaper.automation.enabled` is `true`. | `WALL-02` |
| `wallpaper.automation.recursive` | Slideshow › Include sub-folders | boolean | `false` | `true`, `false` | Take images from the folders inside the wallpaper folder too, in the slideshow and the picker. | `WALL-02` |
| `wallpaper.automation.pause_on_fullscreen` | Slideshow › Pause while a window is fullscreen | boolean | `false` | `true`, `false` | Hold the slideshow while a window is fullscreen, such as a game or a video. Editable only when `wallpaper.automation.enabled` is `true`. | `WALL-02` |
| `backdrop.enabled` | Backdrop › Backdrop | boolean | `false` | `true`, `false` | Draw a blurred, tinted copy of the wallpaper for niri's overview. niri needs a layer rule placing shelly-backdrop within its backdrop. | `WALL-02` |
| `backdrop.blur_intensity` | Backdrop › Blur intensity | number | `0.5` | 0.0 to 1.0 | How strongly the backdrop is blurred. Editable only when `backdrop.enabled` is `true`. | `WALL-02` |
| `backdrop.tint_intensity` | Backdrop › Tint intensity | number | `0.3` | 0.0 to 1.0 | How strongly the backdrop is tinted with the surface colour. Editable only when `backdrop.enabled` is `true`. | `WALL-02` |

## Launcher

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `launcher.display` | Launcher › Display | choice | `"list"` | `"list"`, `"grid"` | List shows icon, name and description per row. Grid shows icons with names underneath. | `LCH-01` |
| `launcher.recent_first` | Launcher › Recent first | boolean | `false` | `true`, `false` | With nothing typed, list the applications you have launched first, most used at the top. Off, the list is alphabetical. | `LCH-09` |

## Lock Screen

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `lockscreen.enabled` | General › Lock screen | boolean | `true` | `true`, `false` | Lock the session with Shelly's lock screen. Off, nothing locks it and Lock leaves the session panel. | `LOCK-07` |
| `lockscreen.lock_before_suspend` | General › Lock before suspend | boolean | `true` | `true`, `false` | Lock the session before the machine sleeps: lid closed, Suspend, or a suspend started elsewhere. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.dnd` | General › Do Not Disturb while locked | boolean | `false` | `true`, `false` | Turn Do Not Disturb on while the session is locked; it goes back to what it was afterwards. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.grace_period_seconds` | General › Grace period | integer | `0` | 0 to 60 | For this long after locking, any key or mouse movement unlocks without a password. 0 always asks for it. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.monitors` | General › Monitors | list | `[]` | A list of:  | Monitors that show the lock screen; the others stay black. With none chosen, every monitor shows it. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.fingerprint` | Authentication › Fingerprint unlock | boolean | `true` | `true`, `false` | Also unlock with a fingerprint reader, through fprintd. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.allow_empty_password` | Authentication › Empty password | boolean | `false` | `true`, `false` | Let Enter submit an empty password, for security keys and other passwordless PAM setups. Off, a stray Enter cannot count as a failed attempt. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.blurred_desktop` | Background › Desktop capture | boolean | `false` | `true`, `false` | Use a snapshot of the desktop as the background instead of the wallpaper. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.wallpaper` | Background › Wallpaper | string | `""` | Any text | An image for the lock screen. Empty uses each monitor's desktop wallpaper. Shown only when `lockscreen.blurred_desktop` is `false`. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.blur_intensity` | Background › Blur intensity | number | `0.5` | 0.0 to 1.0 | How strongly the background is blurred. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.tint_intensity` | Background › Tint intensity | number | `0.3` | 0.0 to 1.0 | How strongly the tint colour covers the background. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.tint_color` | Background › Tint colour | colour or role | `"surface"` | `"#RRGGBB"`, `"#RGB"`, or a palette role: `"outline_variant"`, `"surface"`, `"surface_container_low"`, `"surface_container"`, `"surface_container_high"`, `"on_surface"`, `"on_surface_variant"`, `"primary"`, `"on_primary"`, `"secondary"`, `"on_secondary"`, `"tertiary"`, `"on_tertiary"`, `"error"`, `"on_error"`, `"hover"`, `"on_hover"` | Colour laid over the background: a palette role or a hex colour. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.transition` | Transition › Transition | list | `["fade", "wipe", "disc", "stripes", "zoom", "honeycomb", "vortex", "pixel", "diamond", "golden", "melt", "crt"]` | A list of: `"fade"`, `"wipe"`, `"disc"`, `"stripes"`, `"zoom"`, `"honeycomb"`, `"vortex"`, `"pixel"`, `"diamond"`, `"golden"`, `"melt"`, `"crt"` | Effects the lock and unlock animation picks from at random. With none chosen, the screen locks at once. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.transition_duration` | Transition › Duration | number | `1500.0` | 100.0 to 30000.0 | How long the lock and unlock animation lasts. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |
| `lockscreen.edge_smoothness` | Transition › Edge smoothness | number | `0.3` | 0.0 to 1.0 | How soft the moving edge of the animation is. Editable only when `lockscreen.enabled` is `true`. | `LOCK-07` |

## Notifications

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `notification.enable_daemon` | General › Notification daemon | boolean | `true` | `true`, `false` | Receive notifications from applications. Off leaves them to another notification daemon. | `NOT-01` |
| `notification.show_app_name` | General › Show app name | boolean | `true` | `true`, `false` | Show the name of the sending application on toasts. | `NOT-02` |
| `notification.show_actions` | General › Show actions | boolean | `true` | `true`, `false` | Show a notification's action buttons on its toast. Clicking a toast still runs its default action. | `NOT-02` |
| `notification.show_progress_bar` | General › Show progress bar | boolean | `true` | `true`, `false` | Show the time a toast has left, and a still bar on critical ones. | `NOT-02` |
| `notification.collapse_on_dismiss` | General › Collapse on dismiss | boolean | `true` | `true`, `false` | Slide the remaining toasts together when one leaves. Off keeps each toast where it appeared. | `NOT-02` |
| `notification.layer` | Toasts › Layer | choice | `"top"` | `"top"`, `"overlay"` | Overlay shows toasts above fullscreen applications. | `NOT-02` |
| `notification.position` | Toasts › Screen position | choice | `"top_right"` | `"top_right"`, `"top_left"`, `"top_center"`, `"bottom_right"`, `"bottom_left"`, `"bottom_center"` | Where toasts appear. | `NOT-02` |
| `notification.newest_on_edge` | Toasts › Newest toast on edge | boolean | `false` | `true`, `false` | Put each new toast against the screen edge and push older ones away, instead of adding it at the far end of the stack. | `NOT-02` |
| `notification.scale` | Toasts › Size | number | `1.0` | 0.5 to 2.5 | Scale of toasts. | `NOT-02` |
| `notification.width` | Toasts › Width | integer | `360` | 240 to 500 | Width of a toast before its size is applied. | `NOT-02` |
| `notification.offset_x` | Toasts › Horizontal margin | integer | `20` | 0 to 200 | Distance of toasts from the left or right screen edge. | `NOT-02` |
| `notification.offset_y` | Toasts › Vertical margin | integer | `8` | 0 to 200 | Distance of toasts from the top or bottom screen edge, or from the bar there. | `NOT-02` |
| `notification.max_visible` | Toasts › Most toasts shown | integer | `0` | 0 to 20 | How many toasts are on screen at once; 0 fills the space there is. The others wait their turn. | `NOT-02` |
| `notification.background_opacity` | Toasts › Background opacity | number | `0.97` | 0.0 to 1.0 | Opacity of the toast background. Text and images stay opaque. | `NOT-02` |
| `notification.border` | Toasts › Border | boolean | `true` | `true`, `false` | Draw an outline around toasts. | `NOT-02` |
| `notification.border_color` | Toasts › Border colour | colour or role | `"outline_variant"` | `"#RRGGBB"`, `"#RGB"`, or a palette role: `"outline_variant"`, `"surface"`, `"surface_container_low"`, `"surface_container"`, `"surface_container_high"`, `"on_surface"`, `"on_surface_variant"`, `"primary"`, `"on_primary"`, `"secondary"`, `"on_secondary"`, `"tertiary"`, `"on_tertiary"`, `"error"`, `"on_error"`, `"hover"`, `"on_hover"` | Outline colour: a palette role or a hex colour. Critical toasts always use the error colour. Editable only when `notification.border` is `true`. | `NOT-02` |
| `notification.border_width` | Toasts › Border width | number | `1.0` | 0.0 to 6.0 | Outline width; 0 hides it. Critical toasts use at least 3 px. Editable only when `notification.border` is `true`. | `NOT-02` |
| `notification.follow_focused_output` | Toasts › Follow focused output | boolean | `false` | `true`, `false` | Show each new toast on the monitor with keyboard focus. Toasts already shown stay where they are. | `NOT-02` |
| `notification.monitors` | Toasts › Monitors | list | `[]` | A list of:  | Monitors that show toasts. With none chosen, every monitor shows them. Shown only when `notification.follow_focused_output` is `false`. | `NOT-02` |
| `notification.group_by_app` | History › Group by application | boolean | `true` | `true`, `false` | Group the notification history by the application that sent each notification. | `NOT-02` |
| `notification.keep_dismissed_in_history` | History › Keep dismissed notifications | boolean | `true` | `true`, `false` | Keep a notification in the history after its toast is dismissed. | `NOT-02` |
| `notification.history_retention_hours` | History › Retention period | integer | `0` | 0 to 8760 | Remove history entries older than this many hours; 0 keeps them. | `NOT-02` |
| `notification.filter_order` | Filtering › Filters | list | `[]` | A list of:  | Per-sender rules for toasts and history. The first enabled filter that matches a notification decides. | `NOT-07` |
| `notification.filter.<name>.enabled` | Filtering › Filter enabled | boolean | `true` | `true`, `false` | Whether this filter is used. | `NOT-07` |
| `notification.filter.<name>.match` | Filtering › App | string | `""` | Any text | The application name, desktop entry or category this filter matches, ignoring case. Part of an application name matches too. | `NOT-07` |
| `notification.filter.<name>.match_content` | Filtering › Content pattern | string | `""` | Any text | A regular expression searched for in the title or body, ignoring case. | `NOT-07` |
| `notification.filter.<name>.show_toast` | Filtering › Show toast | boolean | `true` | `true`, `false` | Show a toast for matching notifications. | `NOT-07` |
| `notification.filter.<name>.save_history` | Filtering › Save to history | boolean | `true` | `true`, `false` | Keep matching notifications in the history. | `NOT-07` |
| `notification.filter.<name>.bypass_dnd` | Filtering › Bypass Do Not Disturb | boolean | `false` | `true`, `false` | Show toasts of matching notifications while Do Not Disturb is on. | `NOT-07` |
| `notification.filter.<name>.allow_permanent` | Filtering › Allow permanent | boolean | `true` | `true`, `false` | Let matching notifications stay until dismissed when they ask to. Off closes them after 6 seconds. | `NOT-07` |
| `notification.filter.<name>.override_duration` | Filtering › Override duration | integer | Not set | 0 to 3600000 | How long toasts of matching notifications stay, whatever they ask for. 0 keeps them until dismissed. | `NOT-07` |
| `notification.filter.<name>.allowed_urgencies` | Filtering › Allowed urgencies | list | `[]` | A list of: `"low"`, `"normal"`, `"critical"` | Urgencies this filter lets through; the others are dropped entirely. None chosen allows all. | `NOT-07` |

## OSD

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `osd.enabled` | General › Enable OSD | boolean | `true` | `true`, `false` | Show a small display when volume, brightness and the other kinds below change. Off shows none. | `OSD-01` |
| `osd.orientation` | General › Orientation | choice | `"horizontal"` | `"horizontal"`, `"vertical"` | Layout of an OSD with a level bar. Text OSDs stay horizontal. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.position` | General › Screen position | choice | `"top_center"` | `"top_right"`, `"top_left"`, `"top_center"`, `"bottom_right"`, `"bottom_left"`, `"bottom_center"`, `"center_right"`, `"center_left"`, `"center"` | Where a horizontal OSD appears. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.position_vertical` | General › Vertical position | choice | `"top_center"` | `"top_right"`, `"top_left"`, `"top_center"`, `"bottom_right"`, `"bottom_left"`, `"bottom_center"`, `"center_right"`, `"center_left"`, `"center"` | Where an OSD appears when the orientation is vertical. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.hide_delay_ms` | General › Hide delay | integer | `1400` | 250 to 10000 | How long an OSD stays after the last change. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.scale` | General › Scale | number | `1.0` | 0.5 to 2.5 | Size of the OSD. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.offset_x` | General › Horizontal margin | integer | `20` | 0 to 200 | Distance from the left or right screen edge. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.offset_y` | General › Vertical margin | integer | `8` | 0 to 200 | Distance from the top or bottom screen edge. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.background_opacity` | General › Background opacity | number | `0.97` | 0.0 to 1.0 | Opacity of the OSD background. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.border` | General › Border | boolean | `true` | `true`, `false` | Draw an outline around the OSD. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.border_color` | General › Border colour | colour or role | `"outline_variant"` | `"#RRGGBB"`, `"#RGB"`, or a palette role: `"outline_variant"`, `"surface"`, `"surface_container_low"`, `"surface_container"`, `"surface_container_high"`, `"on_surface"`, `"on_surface_variant"`, `"primary"`, `"on_primary"`, `"secondary"`, `"on_secondary"`, `"tertiary"`, `"on_tertiary"`, `"error"`, `"on_error"`, `"hover"`, `"on_hover"` | Outline colour: a palette role or a hex colour. Editable only when `osd.border` is `true`. | `OSD-01` |
| `osd.border_width` | General › Border width | number | `1.0` | 0.0 to 6.0 | Outline width; 0 hides it. Editable only when `osd.border` is `true`. | `OSD-01` |
| `osd.follow_focused_output` | General › Follow focused output | boolean | `false` | `true`, `false` | Show the OSD on the monitor with keyboard focus. One already shown stays where it is. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.monitors` | General › Monitors | list | `[]` | A list of:  | Monitors that show the OSD. With none chosen, every monitor shows it. Shown only when `osd.follow_focused_output` is `false`. Editable only when `osd.enabled` is `true`. | `OSD-01` |
| `osd.kinds.volume` | Kinds › Volume | boolean | `true` | `true`, `false` | Show the OSD when the output or input volume changes. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.volume_output` | Kinds › Output volume | boolean | `true` | `true`, `false` | Show the OSD when the speaker volume or device changes. Shown only when `osd.kinds.volume` is `true`. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.volume_input` | Kinds › Input volume | boolean | `true` | `true`, `false` | Show the OSD when the microphone volume or device changes. Shown only when `osd.kinds.volume` is `true`. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.brightness` | Kinds › Brightness | boolean | `true` | `true`, `false` | Show the OSD when the screen brightness changes. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.bluetooth` | Kinds › Bluetooth | boolean | `true` | `true`, `false` | Show the OSD when Bluetooth turns on or off. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.power_profile` | Kinds › Power profile | boolean | `true` | `true`, `false` | Show the OSD when the power profile changes. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.nightlight` | Kinds › Night light | boolean | `true` | `true`, `false` | Show the OSD when night light turns on or off. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.dnd` | Kinds › Do Not Disturb | boolean | `true` | `true`, `false` | Show the OSD when Do Not Disturb turns on or off. Editable only when `osd.enabled` is `true`. | `OSD-02` |
| `osd.kinds.lock_keys` | Kinds › Lock keys | boolean | `true` | `true`, `false` | Show the OSD when Caps Lock, Num Lock or Scroll Lock changes. Editable only when `osd.enabled` is `true`. | `OSD-02` |

## Sounds

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `sounds.startup` | Events › Startup | string | `""` | Any text | Played once when the session starts. | `SND-01` |
| `sounds.shutdown` | Events › Shutdown | string | `""` | Any text | Played when the machine powers off or restarts. | `SND-02` |
| `sounds.usb_insert` | Events › USB device connected | string | `"usb_insert.wav"` | Any text | Played when a USB device is plugged in. | `SND-03` |
| `sounds.usb_remove` | Events › USB device removed | string | `"usb_remove.wav"` | Any text | Played when a USB device is pulled out. | `SND-04` |
| `sounds.notification` | Events › Notification | string | `"notification.wav"` | Any text | Played when a notification appears. | `SND-05` |

## Power

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `power.battery.screen_off_after` | On battery › Turn screen off after | integer | `300` | `0` (Never), `60` (1 minute), `120` (2 minutes), `180` (3 minutes), `300` (5 minutes), `600` (10 minutes), `900` (15 minutes), `1200` (20 minutes), `1800` (30 minutes), `2700` (45 minutes), `3600` (1 hour), `7200` (2 hours) | Idle time on battery before the screens turn off. The session locks 2 seconds later. | `PWR-01` |
| `power.battery.suspend_after` | On battery › Suspend after | integer | `900` | `0` (Never), `60` (1 minute), `120` (2 minutes), `180` (3 minutes), `300` (5 minutes), `600` (10 minutes), `900` (15 minutes), `1200` (20 minutes), `1800` (30 minutes), `2700` (45 minutes), `3600` (1 hour), `7200` (2 hours) | Idle time on battery before the machine suspends. | `PWR-02` |
| `power.battery.refresh_rate` | On battery › Refresh rate | integer | `0` | 1 to 1000, or 0 | Built-in display's rate on battery. Set when the charger is unplugged and when Shelly starts. | `PWR-05` |
| `power.battery.power_profile` | On battery › Power profile | choice | `"unchanged"` | `"unchanged"`, `"power-saver"`, `"balanced"`, `"performance"` | Power profile on battery. Set when the charger is unplugged and when Shelly starts. | `PWR-06` |
| `power.plugged_in.screen_off_after` | Plugged in › Turn screen off after | integer | `600` | `0` (Never), `60` (1 minute), `120` (2 minutes), `180` (3 minutes), `300` (5 minutes), `600` (10 minutes), `900` (15 minutes), `1200` (20 minutes), `1800` (30 minutes), `2700` (45 minutes), `3600` (1 hour), `7200` (2 hours) | Idle time on mains power before the screens turn off. The session locks 2 seconds later. | `PWR-03` |
| `power.plugged_in.suspend_after` | Plugged in › Suspend after | integer | `0` | `0` (Never), `60` (1 minute), `120` (2 minutes), `180` (3 minutes), `300` (5 minutes), `600` (10 minutes), `900` (15 minutes), `1200` (20 minutes), `1800` (30 minutes), `2700` (45 minutes), `3600` (1 hour), `7200` (2 hours) | Idle time on mains power before the machine suspends. | `PWR-04` |
| `power.plugged_in.refresh_rate` | Plugged in › Refresh rate | integer | `0` | 1 to 1000, or 0 | Built-in display's rate on mains power. Set when the charger is plugged in and when Shelly starts. | `PWR-07` |
| `power.plugged_in.power_profile` | Plugged in › Power profile | choice | `"unchanged"` | `"unchanged"`, `"power-saver"`, `"balanced"`, `"performance"` | Power profile on mains power. Set when the charger is plugged in and when Shelly starts. | `PWR-08` |

## Night Light

| Key | Setting | Type | Default | Allowed values | Description | ID |
|---|---|---|---|---|---|---|
| `nightlight.enabled` | Night light › Night light | boolean | `false` | `true`, `false` | Warm the screens' colours at night, following the schedule below. | `NL-01` |
| `nightlight.force` | Night light › Always on | boolean | `false` | `true`, `false` | Hold the night temperature now and ignore the schedule. Editable only when `nightlight.enabled` is `true`. | `NL-02` |
| `nightlight.temperature_day` | Night light › Day temperature | integer | `6500` | 1000 to 10000 | Colour temperature in the day. 6500 K leaves colours as they are. Editable only when `nightlight.enabled` is `true`. | `NL-03` |
| `nightlight.temperature_night` | Night light › Night temperature | integer | `4000` | 1000 to 10000 | Colour temperature at night: lower is warmer. Always at least 100 K below the day temperature. Editable only when `nightlight.enabled` is `true`. | `NL-04` |
| `location.custom_schedule` | Schedule › Schedule | boolean | `false` | `true`, `false` | Follow sunrise and sunset at the weather location, or use fixed times. Editable only when `nightlight.enabled` is `true`. | `NL-05` |
| `location.sunset` | Schedule › Night starts | time | `"20:30"` | `"HH:MM"`, 24-hour | Time the night temperature takes over, as HH:MM. Shown only when `location.custom_schedule` is `true`. Editable only when `nightlight.enabled` is `true`. | `NL-06` |
| `location.sunrise` | Schedule › Day starts | time | `"07:30"` | `"HH:MM"`, 24-hour | Time the day temperature takes over, as HH:MM. Shown only when `location.custom_schedule` is `true`. Editable only when `nightlight.enabled` is `true`. | `NL-06` |

## Defaults

A `config.toml` that sets every setting to its default. Shelly behaves the same with an empty file.

```toml
[appearance]
font_family = ""
system_font_size = 0

[bar]
position = "top"
thickness = 34
autohide = "off"
color = "#0B0B0E"
background_opacity = 1.0
font_size = 13
font_weight = 500
start = ["launcher", "workspaces", "active_window"]
center = ["clock"]
end = ["weather", "cpu", "ram", "gpu", "disk", "wallpaper", "clipboard", "network", "bluetooth", "audio", "battery", "notifications", "session"]

[widget.launcher]
visible = true
display = "icon"
icon = ""
text = "Apps"
bold = false

[widget.workspaces]
visible = true
type = "fixed"
count = 6
scroll_wrap = false
style = "minimal"
show_labels = true
focused_color = "primary"
occupied_color = "secondary"
empty_color = "secondary"
urgent_color = "error"

[widget.active_window]
visible = true
display = "both"
text = "title"
empty_text = ""
bold = false

[widget.clock]
visible = true
format = "{:%H:%M}"
vertical_format = ""
tooltip_format = "{:%A, %B %d, %Y}"
timezone = ""
font_weight = 0
show_week_numbers = false
calendar = "ad"

[widget.weather]
visible = false
unit = "celsius"

[widget.cpu]
visible = false
show_percentage = true
value = "usage"

[widget.ram]
visible = false
show_percentage = true
value = "percentage"

[widget.gpu]
visible = false
show_percentage = true
value = "usage"
device = "discrete"

[widget.disk]
visible = false
show_percentage = true
value = "percentage"

[widget.wallpaper]
visible = true
open_near_widget = false

[widget.clipboard]
visible = true
enabled = true
keep_from_closed_apps = true
history_max_entries = 100
confirm_clear_history = true
auto_paste = "auto"
image_action_command = ""

[widget.network]
visible = true
show_label = false

[widget.bluetooth]
visible = true
show_label = false
connect_when_enabled = false
connection_notifications = false

[widget.audio]
visible = true
show_percentage = false

[widget.battery]
visible = true
show_percentage = true

[widget.notifications]
visible = true
hide_when_no_unread = false

[widget.session]
visible = true
actions = ["lock", "logout", "suspend", "reboot", "shutdown"]
hidden_actions = []
display = "grid"
grid_rows = "single"
open_near_widget = false

[wallpaper]
enabled = true
directory = ""
fill_mode = "crop"
fill_color = "surface"
per_monitor_directories = false
transition = ["fade", "wipe", "disc", "stripes", "zoom", "honeycomb", "vortex", "pixel", "diamond", "golden", "melt", "crt"]
transition_duration = 1500.0
edge_smoothness = 0.3
transition_on_startup = false
sync_transitions = true

# [wallpaper.monitor.<name>]
# directory = ""

[wallpaper.automation]
enabled = false
interval_seconds = 1800
order = "random"
recursive = false
pause_on_fullscreen = false

[backdrop]
enabled = false
blur_intensity = 0.5
tint_intensity = 0.3

[notification]
enable_daemon = true
show_app_name = true
show_actions = true
show_progress_bar = true
collapse_on_dismiss = true
layer = "top"
position = "top_right"
newest_on_edge = false
scale = 1.0
width = 360
offset_x = 20
offset_y = 8
max_visible = 0
background_opacity = 0.97
border = true
border_color = "outline_variant"
border_width = 1.0
follow_focused_output = false
monitors = []
group_by_app = true
keep_dismissed_in_history = true
history_retention_hours = 0
filter_order = []

# [notification.filter.<name>]
# enabled = true
# match = ""
# match_content = ""
# show_toast = true
# save_history = true
# bypass_dnd = false
# allow_permanent = true
# # override_duration is not set by default
# allowed_urgencies = []

[osd]
enabled = true
orientation = "horizontal"
position = "top_center"
position_vertical = "top_center"
hide_delay_ms = 1400
scale = 1.0
offset_x = 20
offset_y = 8
background_opacity = 0.97
border = true
border_color = "outline_variant"
border_width = 1.0
follow_focused_output = false
monitors = []

[osd.kinds]
volume = true
volume_output = true
volume_input = true
brightness = true
bluetooth = true
power_profile = true
nightlight = true
dnd = true
lock_keys = true

[launcher]
display = "list"
recent_first = false

[lockscreen]
enabled = true
lock_before_suspend = true
dnd = false
grace_period_seconds = 0
monitors = []
fingerprint = true
allow_empty_password = false
blurred_desktop = false
wallpaper = ""
blur_intensity = 0.5
tint_intensity = 0.3
tint_color = "surface"
transition = ["fade", "wipe", "disc", "stripes", "zoom", "honeycomb", "vortex", "pixel", "diamond", "golden", "melt", "crt"]
transition_duration = 1500.0
edge_smoothness = 0.3

[nightlight]
enabled = false
force = false
temperature_day = 6500
temperature_night = 4000

[location]
name = ""
# latitude is not set by default
# longitude is not set by default
custom_schedule = false
sunset = "20:30"
sunrise = "07:30"

[power.battery]
screen_off_after = 300
suspend_after = 900
refresh_rate = 0
power_profile = "unchanged"

[power.plugged_in]
screen_off_after = 600
suspend_after = 0
refresh_rate = 0
power_profile = "unchanged"

[sounds]
startup = ""
shutdown = ""
usb_insert = "usb_insert.wav"
usb_remove = "usb_remove.wav"
notification = "notification.wav"
```
