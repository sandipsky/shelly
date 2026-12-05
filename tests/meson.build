# Unit tests (TEST-01). No display needed: they link the core, the compositor layer and
# the services, none of which opens a window.
#
# Catch2 3 was chosen over doctest and GoogleTest; see docs/DECISIONS.md.

catch2_dep = dependency(
  'catch2-with-main',
  version: '>= 3',
  required: get_option('tests'),
  include_type: 'system',
)

if catch2_dep.found()
  # LOCK-06, LOCK-21: a stand-in for shelly-pam-helper that speaks its protocol.
  fake_pam_helper = executable(
    'fake-pam-helper',
    'fake_pam_helper.cpp',
    include_directories: src_inc,
  )

  unit_tests = executable(
    'shelly-tests',
    'fake_socket_server.cpp',
    'support.cpp',
    'test_app_identity.cpp',
    'test_autohide.cpp',
    'test_bikram_sambat.cpp',
    'test_calendar.cpp',
    'test_clipboard.cpp',
    'test_color.cpp',
    'test_compositor_ipc.cpp',
    'test_compositor_models.cpp',
    'test_config_load.cpp',
    'test_config_schema.cpp',
    'test_config_store.cpp',
    'test_config_writer.cpp',
    'test_glyphs.cpp',
    'test_gpu.cpp',
    'test_idle.cpp',
    'test_ipc.cpp',
    'test_launcher.cpp',
    'test_lock.cpp',
    'test_log_paths.cpp',
    'test_night_light.cpp',
    'test_notifications.cpp',
    'test_osd.cpp',
    'test_power_mode.cpp',
    'test_scroll_time.cpp',
    'test_settings_search.cpp',
    'test_sound.cpp',
    'test_status_widgets.cpp',
    'test_system_font.cpp',
    'test_toast_stack.cpp',
    'test_tokens.cpp',
    'test_wallpaper.cpp',
    'test_weather.cpp',
    'test_window_state.cpp',
    'test_workspace_model.cpp',
    dependencies: [core_dep, services_dep, compositor_dep, toml_dep, catch2_dep],
    cpp_args: ['-DSHELLY_FAKE_PAM_HELPER="' + fake_pam_helper.full_path() + '"'],
  )
  test('unit', unit_tests, timeout: 120, depends: [fake_pam_helper])
endif

# CFG-02: the committed docs/CONFIG.md matches the schema.
test(
  'config-doc-is-current',
  config_doc_exe,
  args: ['--check', meson.project_source_root() / 'docs' / 'CONFIG.md'],
)

# CFG-07, IPC-01: the command line of the real binary.
test(
  'command-line',
  python,
  args: [files('check_cli.py'), shelly_exe],
  timeout: 60,
)

# ARCH-20: gtk4-layer-shell precedes libwayland-client in the final binary.
test(
  'link-order',
  python,
  args: [files('check_link_order.py'), shelly_exe],
)
