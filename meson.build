project(
  'shelly',
  'cpp',
  'c', # Only for the Wayland protocol code that wayland-scanner generates.
  version: '0.1.0',
  meson_version: '>= 1.1.0',
  default_options: [
    'cpp_std=c++20',
    'warning_level=3',
    'werror=true', # NFR-08: warnings are errors.
    'buildtype=debugoptimized',
  ],
)

cpp = meson.get_compiler('cpp')
fs = import('fs')
python = find_program('python3')

add_project_arguments(
  cpp.get_supported_arguments(
    '-Wshadow',
    '-Wnon-virtual-dtor',
    '-Wimplicit-fallthrough',
    '-Wextra-semi',
  ),
  language: 'cpp',
)

# Placeholder application IDs until the owner picks a domain (requirements 3.4).
# Everything that needs an ID takes it from here.
app_id_shell = 'io.shelly.Shell'
app_id_settings = 'io.shelly.Settings'
app_id_gallery = 'io.shelly.Gallery' # Dev-only gallery; never installed.

prefix = get_option('prefix')
datadir = prefix / get_option('datadir')
libexecdir = prefix / get_option('libexecdir')
pkgdatadir = datadir / meson.project_name()

# ---- Dependencies -----------------------------------------------------------------
#
# include_type 'system' keeps third-party headers out of our warnings-as-errors.

# gtkmm versions follow GTK's, so this is also the GTK >= 4.16 floor (CSS custom properties).
gtkmm_dep = dependency('gtkmm-4.0', version: '>= 4.16', include_type: 'system')
giomm_dep = dependency('giomm-2.68', include_type: 'system')
# ARCH-20: gtk4-layer-shell has to come before libwayland-client on the link line.
# It is listed first wherever it is used, and tests/check_link_order.py checks the binary.
layer_shell_dep = dependency('gtk4-layer-shell-0', version: '>= 1.1', include_type: 'system')
toml_dep = dependency('tomlplusplus', version: '>= 3.4', include_type: 'system')
fontconfig_dep = dependency('fontconfig', include_type: 'system')
# Extra Wayland protocols are bound on GDK's own connection (ARCH-21): gtk4-wayland
# gives access to it, wayland-scanner turns protocol XML into code, and
# wayland-protocols supplies the XML of the ext-* protocols (ext-workspace-v1: 1.39).
gtk_wayland_dep = dependency('gtk4-wayland', version: '>= 4.16', include_type: 'system')
wayland_client_dep = dependency('wayland-client', include_type: 'system')
wayland_protocols_dep = dependency('wayland-protocols', version: '>= 1.39')
wayland_scanner = find_program('wayland-scanner', native: true)
# JSON for the Hyprland and niri IPC, as in the reference (docs/DECISIONS.md, D59).
json_dep = dependency('nlohmann_json', version: '>= 3.9', include_type: 'system')
threads_dep = dependency('threads')
# Audio (AUD-04): WirePlumber's client library and its mixer-api and default-nodes-api
# modules, as in the reference (docs/DECISIONS.md, D127). It brings libpipewire with it.
wireplumber_dep = dependency('wireplumber-0.5', include_type: 'system')
# The sound player's streams (SND-11). WirePlumber already brings it; linked by name
# because its functions are called directly.
pipewire_dep = dependency('libpipewire-0.3', include_type: 'system')
# Weather and the place search (WX-01, WX-03): HTTP on the main loop (D2). HTTPS needs
# glib-networking at run time.
soup_dep = dependency('libsoup-3.0', include_type: 'system')
# The launcher's calculator (LCH-05): the reference's engine, used offline.
qalculate_dep = dependency('libqalculate', include_type: 'system')
# Clipboard auto-paste types a chord through a virtual keyboard with a fixed keymap, as the
# reference does (CLW-03). GTK already depends on it.
xkbcommon_dep = dependency('xkbcommon', include_type: 'system')
# The wallpaper's shaders in a GtkGLArea (WALL-05, ARCH-23): GL entry points through
# libepoxy, which GTK itself uses.
epoxy_dep = dependency('epoxy', include_type: 'system')
# The lock screen's password check (LOCK-06, ARCH-04): libpam, linked by shelly-pam-helper
# alone; the shell never loads it.
pam_dep = dependency('pam', required: false, include_type: 'system')
if not pam_dep.found()
  pam_dep = cpp.find_library('pam', has_headers: ['security/pam_appl.h'])
endif
# Game controller input for idle (PWR-20, PWR-21): joystick devices from udev, their
# events through libevdev (requirements 3.1).
udev_dep = dependency('libudev', include_type: 'system')
evdev_dep = dependency('libevdev', include_type: 'system')
# The GPU widget on NVIDIA's driver (GPU-11): the driver's management library is loaded at
# run time, where there is one, and never linked. dlopen() is in libc since glibc 2.34;
# older ones keep it in libdl.
dl_dep = cpp.find_library('dl', required: false)

# ---- Owner-supplied assets ------------------------------------------------------------
#
# They stay in assets/ under the names the owner gave them. The build reads them from
# there and stages or installs them under the names the requirements use (DS-30).
tabler_font = files('assets/tabler.ttf')
settings_icon = files('assets/settings.svg')
# SND-10: the sounds that are defaults, under their own names in <data>/sounds.
sound_names = ['notification.wav', 'usb_insert.wav', 'usb_remove.wav']
sound_files = []
foreach name : sound_names
  sound_files += files('assets' / name)
endforeach

subdir('data')
subdir('protocols')
subdir('src')

if get_option('tests').allowed()
  subdir('tests')
endif

# `meson devenv -C build` gives a shell in which both executables run uninstalled (BLD-02).
devenv = environment()
devenv.set('SHELLY_DATA_DIR', staged_data_dir)
meson.add_devenv(devenv)

summary(
  {
    'Shell application ID': app_id_shell,
    'Settings application ID': app_id_settings,
    'Data directory': pkgdatadir,
    'Uninstalled data directory': staged_data_dir,
    'Tests': get_option('tests').allowed(),
    'Sanitizers (b_sanitize)': get_option('b_sanitize'),
  },
  section: 'Shelly',
)
