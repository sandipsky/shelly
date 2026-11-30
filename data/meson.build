# Shelly's data directory: CSS, the icon font, the launcher widget's bundled SVGs (LW-02),
# the event sounds (SND-10), and (uninstalled only) the application icon.
#
# Everything is staged under <build>/data in the installed layout, so pointing
# SHELLY_DATA_DIR at that directory runs both executables without installing (BLD-02).

staged_data_dir = meson.current_build_dir()

# The launcher widget's bundled SVGs (LW-02): data/icons/launcher/<name>.svg.
launcher_svgs = ['orbit-symbolic.svg', 'shell-symbolic.svg', 'shell.svg']

# gallery.css styles the dev-only gallery and is staged but never installed.
installed_css_files = ['tokens.css', 'components.css', 'bar.css', 'panels.css', 'settings.css', 'lock.css']

# Meson's own copy helpers cannot write into a subdirectory of the build tree, and the
# font and icon need new names anyway, so one small script lays the tree out.
stage_data = custom_target(
  'stage-data',
  input: [
    tabler_font,
    settings_icon,
    files(
      'css/tokens.css',
      'css/components.css',
      'css/settings.css',
      'css/gallery.css',
      'css/bar.css',
      'css/panels.css',
      'icons/launcher/orbit-symbolic.svg',
      'icons/launcher/shell-symbolic.svg',
      'icons/launcher/shell.svg',
      'css/lock.css',
    ),
    sound_files,
  ],
  output: 'stage-data.stamp',
  command: [
    python,
    files('../tools/stage_data.py'),
    '--out', staged_data_dir,
    '--stamp', '@OUTPUT@',
    '--copy', '@INPUT0@', 'fonts/tabler-icons.ttf',
    '--copy', '@INPUT1@', 'icons/hicolor/scalable/apps/' + app_id_settings + '.svg',
    '--copy', '@INPUT2@', 'css/tokens.css',
    '--copy', '@INPUT3@', 'css/components.css',
    '--copy', '@INPUT4@', 'css/settings.css',
    '--copy', '@INPUT5@', 'css/gallery.css',
    '--copy', '@INPUT6@', 'css/bar.css',
    '--copy', '@INPUT7@', 'css/panels.css',
    '--copy', '@INPUT8@', 'icons/launcher/orbit-symbolic.svg',
    '--copy', '@INPUT9@', 'icons/launcher/shell-symbolic.svg',
    '--copy', '@INPUT10@', 'icons/launcher/shell.svg',
    '--copy', '@INPUT11@', 'css/lock.css',
    '--copy', '@INPUT12@', 'sounds' / sound_names[0],
    '--copy', '@INPUT13@', 'sounds' / sound_names[1],
    '--copy', '@INPUT14@', 'sounds' / sound_names[2],
  ],
  build_by_default: true,
)

# ---- Install (BLD-04) -----------------------------------------------------------------

foreach name : installed_css_files
  install_data('css' / name, install_dir: pkgdatadir / 'css')
endforeach

foreach name : launcher_svgs
  install_data('icons/launcher' / name, install_dir: pkgdatadir / 'icons' / 'launcher')
endforeach

# SND-10: the owner's sounds, the defaults of three of the five events.
install_data(sound_files, install_dir: pkgdatadir / 'sounds')

# DS-30 names data/fonts/tabler-icons.ttf; the source is the owner's assets/tabler.ttf.
install_data(tabler_font, install_dir: pkgdatadir / 'fonts', rename: 'tabler-icons.ttf')

# The Settings application icon, the owner's assets/settings.svg.
install_data(
  settings_icon,
  install_dir: datadir / 'icons' / 'hicolor' / 'scalable' / 'apps',
  rename: app_id_settings + '.svg',
)

# LOCK-06, BLD-04: the lock screen's PAM service, named "shelly".
install_data('pam/shelly', install_dir: get_option('sysconfdir') / 'pam.d')

configure_file(
  input: 'shelly-settings.desktop.in',
  output: app_id_settings + '.desktop',
  configuration: {'APP_ID': app_id_settings},
  install: true,
  install_dir: datadir / 'applications',
)
