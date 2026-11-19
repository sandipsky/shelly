# Wayland protocols beyond what GTK speaks itself (ARCH-21).
#
# wayland-scanner turns each XML into a client header and a C source. The ext-*
# protocols come from the system's wayland-protocols package; the wlr-* ones are not
# part of it, so their XML is kept here (taken from the reference, and one from upstream
# wlr-protocols; see THIRD_PARTY_NOTICES.md).

wayland_protocols_dir = wayland_protocols_dep.get_variable('pkgdatadir')

protocol_xmls = {
  'ext-workspace-v1': wayland_protocols_dir / 'staging' / 'ext-workspace' / 'ext-workspace-v1.xml',
  # Clipboard history (ARCH-27): ext-data-control-v1 first, the wlroots one as fallback.
  'ext-data-control-v1': wayland_protocols_dir / 'staging' / 'ext-data-control' / 'ext-data-control-v1.xml',
  'wlr-data-control-unstable-v1': meson.current_source_dir() / 'wlr-data-control-unstable-v1.xml',
  'wlr-foreign-toplevel-management-unstable-v1': meson.current_source_dir() / 'wlr-foreign-toplevel-management-unstable-v1.xml',
  'wlr-output-management-unstable-v1': meson.current_source_dir() / 'wlr-output-management-unstable-v1.xml',
  # Clipboard auto-paste (CLW-03).
  'virtual-keyboard-unstable-v1': meson.current_source_dir() / 'virtual-keyboard-unstable-v1.xml',
  # The lock screen's desktop capture, for its transitions and blurred_desktop (LOCK-07).
  'wlr-screencopy-unstable-v1': meson.current_source_dir() / 'wlr-screencopy-unstable-v1.xml',
  # Idle time (PWR-10).
  'ext-idle-notify-v1': wayland_protocols_dir / 'staging' / 'ext-idle-notify' / 'ext-idle-notify-v1.xml',
  # Screens off and on where the compositor has no IPC of its own for it (PWR-11). Not in
  # the reference: taken from upstream wlr-protocols.
  'wlr-output-power-management-unstable-v1': meson.current_source_dir() / 'wlr-output-power-management-unstable-v1.xml',
  # Night light's colour temperature (NL-10).
  'wlr-gamma-control-unstable-v1': meson.current_source_dir() / 'wlr-gamma-control-unstable-v1.xml',
}

protocol_headers = []
protocol_sources = []
foreach name, xml : protocol_xmls
  protocol_headers += custom_target(
    name + '-client-header',
    input: xml,
    output: name + '-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  protocol_sources += custom_target(
    name + '-private-code',
    input: xml,
    output: name + '-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )
endforeach

# Generated code: not ours to hold to warnings-as-errors.
protocols_lib = static_library(
  'shelly-protocols',
  protocol_sources,
  protocol_headers,
  dependencies: [wayland_client_dep],
  override_options: ['werror=false', 'warning_level=1'],
)

protocols_dep = declare_dependency(
  link_with: protocols_lib,
  sources: protocol_headers,
  include_directories: include_directories('.'),
  dependencies: [wayland_client_dep],
)
