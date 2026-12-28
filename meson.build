project('azoth', 'c',
  version: '0.1',
  meson_version: '>=1.3',
  default_options: ['warning_level=0', 'buildtype=debug', 'sysconfdir=/etc'])

cc = meson.get_compiler('c')

add_project_arguments(
  '-DWLR_USE_UNSTABLE',
  '-D_POSIX_C_SOURCE=200809L',
  '-DSYSCONFDIR="@0@"'.format(get_option('prefix') / get_option('sysconfdir')),
  cc.get_supported_arguments(
    '-Wpedantic', '-Wall', '-Wextra', '-Wdeclaration-after-statement',
    '-Wno-unused-parameter', '-Wshadow', '-Wunused-macros',
    '-Werror=strict-prototypes', '-Werror=implicit', '-Werror=return-type',
    '-Werror=incompatible-pointer-types', '-Wfloat-conversion'),
  language: 'c')

deps = [
  dependency('scenefx-0.5', include_type: 'system',
    default_options: ['examples=false']),
  dependency('wlroots-0.20'),
  dependency('wayland-server'),
  dependency('xkbcommon'),
  dependency('libinput'),
  cc.find_library('m'),
]

ckdl = cc.find_library('kdl', has_headers: 'kdl/kdl.h', required: false)
if not ckdl.found()
  ckdl = subproject('ckdl').get_variable('ckdl_dep')
endif
deps += ckdl

add_project_arguments('-DXWAYLAND', language: 'c')
deps += [dependency('xcb'), dependency('xcb-icccm')]

wayland_scanner = find_program(
  dependency('wayland-scanner').get_variable(pkgconfig: 'wayland_scanner'))
wl_protocols = dependency('wayland-protocols').get_variable(pkgconfig: 'pkgdatadir')

protocols = [
  ['enum-header', wl_protocols / 'staging/cursor-shape/cursor-shape-v1.xml'],
  ['enum-header', wl_protocols / 'staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml'],
  ['enum-header', wl_protocols / 'unstable/pointer-constraints/pointer-constraints-unstable-v1.xml'],
  ['enum-header', 'protocols/wlr-layer-shell-unstable-v1.xml'],
  ['server-header', 'protocols/wlr-output-power-management-unstable-v1.xml'],
  ['server-header', wl_protocols / 'stable/xdg-shell/xdg-shell.xml'],
]

generated = []
foreach p : protocols
  generated += custom_target(
    input: p[1],
    output: '@BASENAME@-protocol.h',
    command: [wayland_scanner, p[0], '@INPUT@', '@OUTPUT@'])
endforeach

generated += vcs_tag(
  command: ['git', 'describe', '--tags', '--dirty'],
  fallback: meson.project_version(),
  input: 'src/version.h.in',
  output: 'version.h')

# the default binds are those of config.kdl
generated += custom_target(
  input: 'config.kdl',
  output: 'defaults.h',
  capture: true,
  command: ['sh', '-c', '''od -An -v -tx1 "$1" | sed -E "s/[0-9a-f]{2}/0x&,/g"''', 'sh', '@INPUT@'])

sources = files(
  'src/anim/spring.c',
  'src/anim/window.c',
  'src/config/binds.c',
  'src/config/error.c',
  'src/config/load.c',
  'src/config/parse.c',
  'src/config/reload.c',
  'src/config/settings.c',
  'src/core/globals.c',
  'src/core/main.c',
  'src/core/server.c',
  'src/core/spawn.c',
  'src/core/transaction.c',
  'src/input/constraints.c',
  'src/input/devices.c',
  'src/input/drag.c',
  'src/input/gesture.c',
  'src/input/ime.c',
  'src/input/keyboard.c',
  'src/input/pointer.c',
  'src/input/seat.c',
  'src/input/tablet.c',
  'src/input/touch.c',
  'src/input/warp.c',
  'src/layout/columns.c',
  'src/layout/drop.c',
  'src/layout/scroll.c',
  'src/layout/workspace.c',
  'src/output/management.c',
  'src/output/monitor.c',
  'src/overview/draw.c',
  'src/overview/overview.c',
  'src/overview/place.c',
  'src/shell/idle.c',
  'src/shell/layer.c',
  'src/shell/lock.c',
  'src/shell/xdg.c',
  'src/shell/xwayland.c',
  'src/util/log.c',
  'src/util/util.c',
  'src/window/actions.c',
  'src/window/focus.c',
  'src/window/geometry.c',
)

executable('azoth', sources, generated,
  include_directories: include_directories('.', 'src'),
  dependencies: deps,
  # keep azoth's symbols from overriding same-named ones in libraries
  gnu_symbol_visibility: 'hidden',
  install: true)

install_man('azoth.1')
install_data('azoth.desktop',
  install_dir: get_option('datadir') / 'wayland-sessions',
  install_mode: 'rw-r--r--')

# install the default config, never overwriting an edited one
meson.add_install_script('sh', '-c',
  'test -e "$DESTDIR$1" || install -Dm644 "$MESON_SOURCE_ROOT/config.kdl" "$DESTDIR$1"',
  'sh', get_option('prefix') / get_option('sysconfdir') / 'azoth/config.kdl')
