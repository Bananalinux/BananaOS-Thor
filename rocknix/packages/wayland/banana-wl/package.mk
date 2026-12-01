# SPDX-License-Identifier: MIT
# banana-wl: BananaOS's Wayland compositor (system/banana-wl), the session's compositor of BananaOS's menu on the AYN
# Thor in place of sway when ROCKNIX's setting banana.compositor is banana-wl (usr/libexec/banana/compositor chooses, in
# sway.service: sway stays in the image and is the default and the fallback). Put into a ROCKNIX checkout by
# BananaOS's tools/rocknix-banana.sh with BANANA_WL=1, which copies system/banana-wl to sources/banana-wl and lists
# this package in the device's ADDITIONAL_PACKAGES.

PKG_NAME="banana-wl"
PKG_VERSION="local"
PKG_LICENSE="MIT"
PKG_SITE="https://github.com/JorreFog/BananaLinux"
PKG_URL=""
# (built against ROCKNIX's own wlroots, never another's: its patch 0001-plane-rotation changes the public
# struct wlr_output_state and struct wlr_output, and meson.build checks for it (banana-wl --version says "ROCKNIX's
# wlroots"); xcb for that wlroots' Xwayland headers; grim for the quick menu's picture and the screenshot hotkey)
PKG_DEPENDS_TARGET="toolchain wlroots wayland wayland-protocols libxkbcommon libinput libdrm pixman libxcb grim"
PKG_LONGDESC="BananaOS's Wayland compositor for the dual-screen frontend (banana.compositor = banana-wl)"
PKG_TOOLCHAIN="meson"

unpack() {
  mkdir -p ${PKG_BUILD}
  cp -a ${PKG_DIR}/sources/banana-wl/. ${PKG_BUILD}/
}

post_makeinstall_target() {
  # the chooser (sway.service's ExecStart through this package's drop-in, system.d/sway.service.d)
  mkdir -p ${INSTALL}/usr/libexec/banana
    cp ${PKG_DIR}/sources/compositor ${INSTALL}/usr/libexec/banana/compositor
    chmod 0755 ${INSTALL}/usr/libexec/banana/compositor
  # (banana-wl --version says whether its wlroots had ROCKNIX's plane rotation: the log's first line on the Thor)
  grep -aq "ROCKNIX's wlroots" ${INSTALL}/usr/bin/banana-wl ||
    echo "banana-wl: note: this wlroots has no ROCKNIX plane-rotation patch (built against it as it is)"
}
