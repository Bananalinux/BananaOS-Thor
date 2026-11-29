#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Assemble the AzaharPlus bundle for ROCKNIX on the AYN Thor (as rocknix/artemis/bundle.py does for Artemis).

usage: bundle.py <sysroot> <azahar-binary> <device-libs.txt> <outdir> [extra-bundle-soname...]

Layout of <outdir>:
  bin/azahar      the program (named as ROCKNIX's, so start_azahar.sh's set_kill and gptokeyb find it by name); its
                  DT_RPATH ($ORIGIN/../lib, linked in by build.sh) makes every library and plugin it loads look in lib/
  bin/qt.conf     the Qt plugins in plugins/
  lib/            all of Qt 6.12 it uses (the Thor has Qt 6.10) and every other library the Thor lacks
  plugins/        xcb (ROCKNIX's start_azahar.sh runs it on Xwayland on the SM8550's two screens) and Wayland
Libraries the Thor already has (glibc, Mesa/EGL/GL/Vulkan loader, libdrm, wayland, xcb, ALSA...) are not copied, so
its own builds are used. Extra sonames on the command line are always bundled."""
import os, shutil, subprocess, sys

sysroot, binary, devlist, out = sys.argv[1:5]
force = set(sys.argv[5:])
qt = os.path.join(sysroot, "usr/lib/qt6")
libdir = os.path.join(sysroot, "usr/lib")
device = {l.strip() for l in open(devlist) if l.strip()}
NEVER = {"libc.so.6", "libm.so.6", "ld-linux-aarch64.so.1", "libdl.so.2", "libpthread.so.0", "librt.so.1",
         "libEGL.so.1", "libGLX.so.0", "libOpenGL.so.0", "libGLESv2.so.2", "libGL.so.1", "libgbm.so.1",
         "libdrm.so.2", "libvulkan.so.1", "libwayland-client.so.0", "libwayland-egl.so.1",
         "libwayland-cursor.so.0", "libwayland-server.so.0", "libgcc_s.so.1"}
PLUGINS = ["platforms/libqxcb.so", "platforms/libqwayland.so", "platforms/libqoffscreen.so",
           "xcbglintegrations/libqxcb-egl-integration.so", "xcbglintegrations/libqxcb-glx-integration.so",
           "wayland-shell-integration/libxdg-shell.so",
           "wayland-graphics-integration-client/libqt-plugin-wayland-egl.so",
           "wayland-decoration-client/libbradient.so",
           "imageformats/libqsvg.so", "imageformats/libqjpeg.so", "imageformats/libqgif.so", "imageformats/libqico.so",
           "iconengines/libqsvgicon.so"]


def needed(path):
    r = subprocess.run(["readelf", "-dW", path], capture_output=True, text=True)
    return [l.split("[", 1)[1].rstrip("]") for l in r.stdout.splitlines() if "(NEEDED)" in l]


def bundle(soname):
    if soname in NEVER:
        return False
    if soname in force or soname.startswith("libQt6"):
        return True
    return soname not in device


if os.path.exists(out):
    shutil.rmtree(out)
os.makedirs(os.path.join(out, "bin"))
os.makedirs(os.path.join(out, "lib"))
shutil.copy2(binary, os.path.join(out, "bin/azahar"))
roots = [os.path.join(out, "bin/azahar")]
for p in PLUGINS:
    src = os.path.join(qt, "plugins", p)
    if not os.path.exists(src):
        print("no plugin", p, file=sys.stderr)
        continue
    dst = os.path.join(out, "plugins", p)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst)
    roots.append(dst)

seen, todo, fromdev, missing = set(), list(roots), set(), set()
while todo:
    for so in needed(todo.pop()):
        if so in seen:
            continue
        seen.add(so)
        if not bundle(so):
            fromdev.add(so)
            continue
        src = os.path.join(libdir, so)
        if not os.path.exists(src):
            missing.add(so)
            continue
        dst = os.path.join(out, "lib", so)
        shutil.copy2(os.path.realpath(src), dst)
        todo.append(dst)
open(os.path.join(out, "bin/qt.conf"), "w").write("[Paths]\nPrefix=..\nLibraries=lib\nPlugins=plugins\n")
print("bundled:", len(os.listdir(os.path.join(out, "lib"))), "libs:", " ".join(sorted(os.listdir(os.path.join(out, "lib")))))
print("from device:", " ".join(sorted(fromdev)))
not_on_device = sorted(s for s in fromdev if s not in device and s not in NEVER)
if not_on_device:
    print("WARNING not on device:", " ".join(not_on_device))
if missing:
    print("MISSING in sysroot:", " ".join(sorted(missing)))
    sys.exit(1)
