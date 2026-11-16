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
  'core/color.cpp',
  'core/config/docgen.cpp',
  'core/config/schema.cpp',
  'core/config/snapshot.cpp',
  'core/config/store.cpp',
  'core/config/writer.cpp',
  'core/glyphs.cpp',
  'core/ipc.cpp',
  'core/log.cpp',
  'core/paths.cpp',
  'core/serial_worker.cpp',
)

core_lib = static_library(
  'shelly-core',
  core_sources,
  generated_headers,
  include_directories: src_inc,
  dependencies: [giomm_dep, toml_dep, threads_dep],
)

core_dep = declare_dependency(
  link_with: core_lib,
  sources: generated_headers,
  include_directories: src_inc,
  dependencies: [giomm_dep, threads_dep],
)

# ---- shelly-components ----------------------------------------------------------------------

components_sources = files(
  'ui/components/button.cpp',
  'ui/components/card.cpp',
  'ui/components/chip.cpp',
  'ui/components/dropdown.cpp',
  'ui/components/empty_state.cpp',
  'ui/components/icon.cpp',
  'ui/components/icon_button.cpp',
  'ui/components/panel.cpp',
  'ui/components/progress_bar.cpp',
  'ui/components/reorderable_list.cpp',
  'ui/components/row.cpp',
  'ui/components/scroll_area.cpp',
  'ui/components/segmented.cpp',
  'ui/components/slider.cpp',
  'ui/components/stepper.cpp',
  'ui/components/stylesheet.cpp',
  'ui/components/swatch.cpp',
  'ui/components/switch.cpp',
  'ui/components/text_field.cpp',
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

# ---- Executables ------------------------------------------------------------------------------

# ARCH-20: layer_shell_dep first, so libgtk4-layer-shell precedes libwayland-client.
shelly_exe = executable(
  'shelly',
  'shell_main.cpp',
  'app/shell_application.cpp',
  dependencies: [layer_shell_dep, components_dep, core_dep, gtkmm_dep],
  install: true,
)

shelly_settings_exe = executable(
  'shelly-settings',
  'settings_main.cpp',
  'settings/settings_application.cpp',
  'settings/settings_window.cpp',
  dependencies: [components_dep, core_dep, gtkmm_dep],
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
