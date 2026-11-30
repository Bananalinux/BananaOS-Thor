# banana-wl: BananaOS's Wayland compositor, around one program or for the whole session (banana-wl.c says what it does).
# Built against wlroots 0.19 (Buildroot 2026.02's), on the AYN Thor by package/banana-wl; on a computer:
#   meson setup build && ninja -C build    (wlroots-0.19 and its development files: system/tests/banana-wl-test.sh)
project('banana-wl', 'c', version: '0.1', license: 'MIT', meson_version: '>=0.60.0',
	default_options: ['c_std=c11', 'warning_level=2', 'buildtype=release'])
add_project_arguments('-DWLR_USE_UNSTABLE', '-Wno-unused-parameter', language: 'c')

wlroots = dependency('wlroots-0.19')
deps = [
	wlroots,
	dependency('wayland-server'),
	dependency('xkbcommon'),
	dependency('pixman-1'),
	dependency('libdrm'),
	dependency('libinput'),
]
# (wlroots' Xwayland headers include xcb's)
if wlroots.get_variable(pkgconfig: 'have_xwayland', default_value: 'false') == 'true'
	deps += dependency('xcb')
endif

# the protocols' server headers that wlroots' own headers include
scanner = find_program(dependency('wayland-scanner', native: true).get_variable(pkgconfig: 'wayland_scanner'), native: true)
# (wayland-protocols: wlroots 0.19's own minimum)
wp = dependency('wayland-protocols', version: '>=1.41').get_variable(pkgconfig: 'pkgdatadir')
headers = []
foreach xml : [
	wp / 'stable/xdg-shell/xdg-shell.xml',
	wp / 'staging/tearing-control/tearing-control-v1.xml',
	wp / 'staging/content-type/content-type-v1.xml',
	wp / 'staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml',
	'protocol/wlr-layer-shell-unstable-v1.xml',
]
	headers += custom_target(xml.underscorify() + '_h', input: xml, output: '@BASENAME@-protocol.h',
		command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
endforeach

# frame pacing for clients (pacing.c: wlroots 0.19 has no managers for these), where wayland-protocols has them (1.38+)
srcs = ['banana-wl.c']
c_args = []
fs = import('fs')
pacing_xml = [wp / 'staging/fifo/fifo-v1.xml', wp / 'staging/commit-timing/commit-timing-v1.xml']
if fs.exists(pacing_xml[0]) and fs.exists(pacing_xml[1])
	srcs += 'pacing.c'
	c_args += '-DBANANA_WL_PACING'
	foreach xml : pacing_xml
		headers += custom_target(xml.underscorify() + '_h', input: xml, output: '@BASENAME@-protocol.h',
			command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
		srcs += custom_target(xml.underscorify() + '_c', input: xml, output: '@BASENAME@-protocol.c',
			command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
	endforeach
else
	warning('wayland-protocols without fifo-v1 and commit-timing-v1: banana-wl without its frame pacing')
endif

# ROCKNIX's wlroots (projects/ROCKNIX/packages/wayland/lib/wlroots, patch 0001-plane-rotation) adds a field to the
# public struct wlr_output_state (buffer_transform) and one to struct wlr_output: a banana-wl built against plain
# wlroots headers must never run on it (the structs' sizes differ). Built against its headers, banana-wl says so
# (--version, the log) and logs the plane's turn with direct scan-out
cc = meson.get_compiler('c')
if cc.has_member('struct wlr_output_state', 'buffer_transform', dependencies: deps,
		prefix: '#define WLR_USE_UNSTABLE\n#include <wlr/types/wlr_output.h>')
	c_args += '-DBANANA_WLR_PLANE_ROTATION'
endif

executable('banana-wl', srcs, headers, c_args: c_args, dependencies: deps, install: true)
