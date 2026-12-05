# Layers (requirements 3.3). Dependencies point downwards only:
#
#   ui/          surfaces, widgets, panels            -> services, compositor, core
#   services/    state and signals, no widgets        -> compositor, core
#   compositor/  CompositorBackend and its backends   -> core
#   core/        config, tokens, glyphs, utilities    -> nothing in Shelly
#
# ARCH-03 asks for one static "libshelly-core" holding both the core and the shared UI
# components, while 3.3 keeps GTK widgets out of core/ so it stays unit-testable. So it
# is built as two static libraries: shelly-core (no GTK widgets; what the unit tests
# link) and shelly-components (ui/components/). Both executables link the pair.

src_inc = include_directories('.')

# ---- Generated sources ------------------------------------------------------------------

build_config = configuration_data()
build_config.set_quoted('SHELLY_VERSION', meson.project_version())
build_config.set_quoted('SHELLY_APP_ID_SHELL', app_id_shell)
build_config.set_quoted('SHELLY_APP_ID_SETTINGS', app_id_settings)
build_config.set_quoted('SHELLY_APP_ID_GALLERY', app_id_gallery)
build_config.set_quoted('SHELLY_INSTALLED_DATA_DIR', pkgdatadir)
build_config.set_quoted('SHELLY_PAM_HELPER_PATH', libexecdir / 'shelly-pam-helper')
build_config_h = configure_file(output: 'shelly_build_config.hpp', configuration: build_config)

# DS-31: the glyph table comes from the names inside the font itself.
glyph_table_h = custom_target(
  'glyph-table',
  input: tabler_font,
  output: 'glyph_table.hpp',
  command: [python, files('../tools/gen_glyphs.py'), '--font', '@INPUT@', '--header', '@OUTPUT@'],
  depend_files: files('../tools/gen_glyphs.py'),
)

# DS-10: the C++ mirror of tokens.css.
tokens_h = custom_target(
  'tokens',
  input: '../data/css/tokens.css',
  output: 'tokens_generated.hpp',
  command: [python, files('../tools/gen_tokens.py'), '--css', '@INPUT@', '--header', '@OUTPUT@'],
  depend_files: files('../tools/gen_tokens.py'),
)

generated_headers = [build_config_h, glyph_table_h, tokens_h]

# ---- shelly-core --------------------------------------------------------------------------

core_sources = files(
  'core/audio.cpp',
  'core/autohide.cpp',
  'core/battery.cpp',
  'core/bikram_sambat.cpp',
  'core/bluetooth.cpp',
  'core/bluetooth_uuid.cpp',
  'core/calendar.cpp',
  'core/clipboard.cpp',
  'core/color.cpp',
  'core/config/docgen.cpp',
  'core/config/schema.cpp',
  'core/config/search.cpp',
  'core/config/snapshot.cpp',
  'core/config/store.cpp',
  'core/config/writer.cpp',
  'core/fuzzy_match.cpp',
  'core/gamepad.cpp',
  'core/launcher.cpp',
  'core/lock.cpp',
  'core/glyphs.cpp',
  'core/gpu.cpp',
  'core/idle.cpp',
  'core/ipc.cpp',
  'core/log.cpp',
  'core/network.cpp',
  'core/night_light.cpp',
  'core/notifications.cpp',
  'core/osd.cpp',
  'core/main_context.cpp',
  'core/paths.cpp',
  'core/power_mode.cpp',
  'core/private_file.cpp',
  'core/serial_worker.cpp',
  'core/sound.cpp',
  'core/sysmon.cpp',
  'core/time_format.cpp',
  'core/toast_stack.cpp',
  'core/wallpaper.cpp',
  'core/weather.cpp',
  'core/window_state.cpp',
)

core_lib = static_library(
  'shelly-core',
  core_sources,
  generated_headers,
  include_directories: src_inc,
  dependencies: [giomm_dep, toml_dep, threads_dep, json_dep],
)

core_dep = declare_dependency(
  link_with: core_lib,
  sources: generated_headers,
  include_directories: src_inc,
  dependencies: [giomm_dep, threads_dep],
)

# ---- shelly-components ----------------------------------------------------------------------

components_sources = files(
  'ui/components/accessible.cpp',
  'ui/components/button.cpp',
  'ui/components/card.cpp',
  'ui/components/chip.cpp',
  'ui/components/chip_group.cpp',
  'ui/components/color_button.cpp',
  'ui/components/dropdown.cpp',
  'ui/components/empty_state.cpp',
  'ui/components/font_dropdown.cpp',
  'ui/components/icon.cpp',
  'ui/components/icon_button.cpp',
  'ui/components/panel.cpp',
  'ui/components/progress_bar.cpp',
  'ui/components/reorderable_list.cpp',
  'ui/components/rotated_bin.cpp',
  'ui/components/row.cpp',
  'ui/components/scroll_area.cpp',
  'ui/components/segmented.cpp',
  'ui/components/slider.cpp',
  'ui/components/spinner.cpp',
  'ui/components/stepper.cpp',
  'ui/components/stylesheet.cpp',
  'ui/components/swatch.cpp',
  'ui/components/switch.cpp',
  'ui/components/text_field.cpp',
  'ui/components/thumbnail.cpp',
  'ui/components/toast.cpp',
  'ui/components/tooltip.cpp',
)

components_lib = static_library(
  'shelly-components',
  components_sources,
  include_directories: src_inc,
  dependencies: [core_dep, gtkmm_dep, fontconfig_dep],
)

components_dep = declare_dependency(
  link_with: components_lib,
  include_directories: src_inc,
  dependencies: [core_dep, gtkmm_dep],
)

# ---- shelly-compositor ----------------------------------------------------------------------
#
# CompositorBackend and its four implementations (ARCH-11, ARCH-12). The socket-based
# backends need no display, so the unit tests link this library too.

compositor_sources = files(
  'compositor/backend.cpp',
  'compositor/fullscreen_watch.cpp',
  'compositor/generic/generic_backend.cpp',
  'compositor/hyprland/hyprland_backend.cpp',
  'compositor/hyprland/hyprland_model.cpp',
  'compositor/ipc/unix_socket.cpp',
  'compositor/mango/mango_backend.cpp',
  'compositor/mango/mango_model.cpp',
  'compositor/niri/niri_backend.cpp',
  'compositor/niri/niri_model.cpp',
  'compositor/output_management.cpp',
  'compositor/output_power.cpp',
  'compositor/workspace_model.cpp',
)

compositor_lib = static_library(
  'shelly-compositor',
  compositor_sources,
  include_directories: src_inc,
  dependencies: [core_dep, protocols_dep, wayland_client_dep, gtk_wayland_dep, json_dep],
)

compositor_dep = declare_dependency(
  link_with: compositor_lib,
  include_directories: src_inc,
  dependencies: [core_dep, protocols_dep, wayland_client_dep, gtk_wayland_dep],
)

# ---- shelly-services --------------------------------------------------------------------------
#
# State and signals, no widgets (requirements 3.3). No display needed either, so the
# unit tests link this library.

services_sources = files(
  'services/account_service.cpp',
  'services/app_identity.cpp',
  'services/app_index.cpp',
  'services/audio_service.cpp',
  'services/bluetooth_service.cpp',
  'services/brightness_service.cpp',
  'services/calculator.cpp',
  'services/clipboard_service.cpp',
  'services/data_control.cpp',
  'services/dbus.cpp',
  'services/drm_clients.cpp',
  'services/fingerprint_service.cpp',
  'services/gamepad_service.cpp',
  'services/http_client.cpp',
  'services/idle_service.cpp',
  'services/launcher_service.cpp',
  'services/lock_keys_service.cpp',
  'services/lock_service.cpp',
  'services/login_session.cpp',
  'services/network_service.cpp',
  'services/night_light_service.cpp',
  'services/notification_service.cpp',
  'services/nvml.cpp',
  'services/pam_authenticator.cpp',
  'services/power_mode_service.cpp',
  'services/power_profiles_service.cpp',
  'services/rfkill.cpp',
  'services/screensaver_service.cpp',
  'services/screen_capture.cpp',
  'services/session_service.cpp',
  'services/sound_player.cpp',
  'services/sound_service.cpp',
  'services/sysmon_probe.cpp',
  'services/system_font.cpp',
  'services/system_monitor.cpp',
  'services/time_service.cpp',
  'services/upower_service.cpp',
  'services/usb_service.cpp',
  'services/virtual_keyboard.cpp',
  'services/wallpaper_service.cpp',
  'services/weather_service.cpp',
  'services/wireplumber.cpp',
)

services_lib = static_library(
  'shelly-services',
  services_sources,
  include_directories: src_inc,
  dependencies: [
    core_dep,
    compositor_dep,
    wireplumber_dep,
    pipewire_dep,
    soup_dep,
    json_dep,
    qalculate_dep,
    xkbcommon_dep,
    udev_dep,
    evdev_dep,
    dl_dep,
  ],
)

services_dep = declare_dependency(
  link_with: services_lib,
  include_directories: src_inc,
  dependencies: [
    core_dep,
    compositor_dep,
    wireplumber_dep,
    pipewire_dep,
    soup_dep,
    qalculate_dep,
    udev_dep,
    evdev_dep,
    dl_dep,
  ],
)

# ---- The shell's own UI: bar, widgets ---------------------------------------------------------

shell_ui_sources = files(
  'ui/bar/bar_lanes.cpp',
  'ui/bar/bar_manager.cpp',
  'ui/bar/bar_widget.cpp',
  'ui/bar/percent_label.cpp',
  'ui/bar/bar_window.cpp',
  'ui/bar/widget_factory.cpp',
  'ui/bar/widget_host.cpp',
  'ui/lock/lock_screen.cpp',
  'ui/lock/lock_window.cpp',
  'ui/notifications/notification_ui.cpp',
  'ui/notifications/toast_manager.cpp',
  'ui/osd/osd_manager.cpp',
  'ui/panels/clipboard_panel.cpp',
  'ui/panels/launcher_panel.cpp',
  'ui/panels/panel_manager.cpp',
  'ui/panels/session_panel.cpp',
  'ui/panels/shell_panels.cpp',
  'ui/panels/wallpaper_panel.cpp',
  'ui/widgets/active_window/active_window_widget.cpp',
  'ui/widgets/audio/audio_widget.cpp',
  'ui/widgets/battery/battery_widget.cpp',
  'ui/widgets/bluetooth/bluetooth_panel.cpp',
  'ui/widgets/bluetooth/bluetooth_widget.cpp',
  'ui/widgets/clipboard/clipboard_widget.cpp',
  'ui/widgets/clock/calendar_popup.cpp',
  'ui/widgets/clock/clock_widget.cpp',
  'ui/widgets/launcher/launcher_widget.cpp',
  'ui/widgets/network/network_widget.cpp',
  'ui/widgets/network/wifi_panel.cpp',
  'ui/widgets/notifications/notification_panel.cpp',
  'ui/widgets/notifications/notifications_widget.cpp',
  'ui/widgets/session/session_widget.cpp',
  'ui/widgets/sysmon/sysmon_widget.cpp',
  'ui/widgets/wallpaper/wallpaper_widget.cpp',
  'ui/widgets/weather/weather_widget.cpp',
  'ui/widgets/workspaces/workspaces_widget.cpp',
  'ui/wallpaper/gl_renderer.cpp',
  'ui/wallpaper/wallpaper_manager.cpp',
  'ui/wallpaper/wallpaper_surface.cpp',
)

# ---- Executables ------------------------------------------------------------------------------

# ARCH-20: layer_shell_dep first, so libgtk4-layer-shell precedes libwayland-client.
shelly_exe = executable(
  'shelly',
  'shell_main.cpp',
  'app/shell_application.cpp',
  shell_ui_sources,
  dependencies: [layer_shell_dep, services_dep, compositor_dep, components_dep, core_dep, gtkmm_dep, epoxy_dep],
  install: true,
)

# ARCH-04, LOCK-06: the PAM conversation, in a process of its own, started for each
# attempt. It links libpam and nothing of Shelly's but the header-only wire protocol.
shelly_pam_helper_exe = executable(
  'shelly-pam-helper',
  'pam_helper/pam_helper_main.cpp',
  include_directories: src_inc,
  dependencies: [pam_dep],
  cpp_args: ['-DSHELLY_PAM_SERVICE="shelly"'],
  install: true,
  install_dir: get_option('libexecdir'),
)

# The Settings app links the services library for the system font (APP-04). It has no
# layer surfaces, so the gtk4-layer-shell link order (ARCH-20) does not concern it.
shelly_settings_exe = executable(
  'shelly-settings',
  'settings_main.cpp',
  'settings/availability.cpp',
  'settings/filters_editor.cpp',
  'settings/launcher_icon_picker.cpp',
  'settings/layout.cpp',
  'settings/location_picker.cpp',
  'settings/monitor_folders_editor.cpp',
  'settings/monitors_editor.cpp',
  'settings/night_light_schedule_row.cpp',
  'settings/setting_row.cpp',
  'settings/settings_application.cpp',
  'settings/settings_page.cpp',
  'settings/session_actions_editor.cpp',
  'settings/settings_window.cpp',
  'settings/shell_presence.cpp',
  'settings/sidebar.cpp',
  'settings/wallpaper_picker_row.cpp',
  'settings/widget_editor.cpp',
  dependencies: [services_dep, components_dep, core_dep, gtkmm_dep],
  install: true,
)

# DS-52: every component in every state. Dev-only, never installed.
shelly_gallery_exe = executable(
  'shelly-gallery',
  'gallery_main.cpp',
  'gallery/gallery_window.cpp',
  dependencies: [components_dep, core_dep, gtkmm_dep],
  install: false,
)

# Writes docs/CONFIG.md from the schema (CFG-02). Dev-only.
config_doc_exe = executable(
  'shelly-config-doc',
  'tools/config_doc_main.cpp',
  dependencies: [core_dep],
  install: false,
)

run_target(
  'config-doc',
  command: [config_doc_exe, '--write', meson.project_source_root() / 'docs' / 'CONFIG.md'],
)
