#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Assemble a self-contained Artemis bundle for ROCKNIX on the AYN Thor.

usage: bundle.py <sysroot> <artemis-binary> <device-libs.txt> <outdir> [extra-bundle-soname...]

Layout of <outdir>:
  bin/artemis                 the program
  lib/                        every library the device lacks, plus all of Qt 6.12 (the device has Qt 6.10)
  plugins/, qml/              the Qt plugins and QML modules Artemis uses
Libraries the device already has (glibc, mesa/EGL/GL, libdrm, wayland, ffmpeg 63, SDL2...) are NOT copied, so
the device's own hardware-specific builds are used. Extra sonames on the command line are always bundled
(for when the device's copy is too old: a symbol-version error on the device names them)."""
import os, shutil, subprocess, sys

sysroot, binary, devlist, out = sys.argv[1:5]
force = set(sys.argv[5:])
qt = os.path.join(sysroot, "usr/lib/qt6")
libdir = os.path.join(sysroot, "usr/lib")
device = {l.strip() for l in open(devlist) if l.strip()}
# never bundled: glibc and the GPU/display stack must be the device's own
NEVER = {"libc.so.6", "libm.so.6", "ld-linux-aarch64.so.1", "libdl.so.2", "libpthread.so.0", "librt.so.1",
         "libEGL.so.1", "libGLX.so.0", "libOpenGL.so.0", "libGLESv2.so.2", "libGL.so.1", "libgbm.so.1",
         "libdrm.so.2", "libvulkan.so.1", "libwayland-client.so.0", "libwayland-egl.so.1",
         "libwayland-cursor.so.0", "libwayland-server.so.0", "libgcc_s.so.1"}

PLUGINS = ["platforms/libqwayland.so", "platforms/libqeglfs.so", "platforms/libqoffscreen.so",
           "platforms/libqminimal.so",
           "egldeviceintegrations/libqeglfs-kms-integration.so",
           "wayland-shell-integration/libxdg-shell.so",
           "wayland-graphics-integration-client/libqt-plugin-wayland-egl.so",
           "wayland-graphics-integration-client/libdmabuf-server.so",
           "wayland-decoration-client/libbradient.so",
           "tls/libqopensslbackend.so", "tls/libqcertonlybackend.so",
           "imageformats/libqsvg.so", "imageformats/libqjpeg.so", "imageformats/libqgif.so",
           "imageformats/libqico.so",
           "iconengines/libqsvgicon.so", "networkinformation/libqglib.so",
           "generic/libqevdevtouchplugin.so", "generic/libqevdevkeyboardplugin.so",
           "generic/libqevdevmouseplugin.so"]
QML = ["QtQuick", "QtQml", "QtCore", "QtNetwork"]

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
shutil.copy2(binary, os.path.join(out, "bin/artemis"))
roots = [os.path.join(out, "bin/artemis")]
for p in PLUGINS:
    src = os.path.join(qt, "plugins", p)
    if not os.path.exists(src):
        print("no plugin", p, file=sys.stderr); continue
    dst = os.path.join(out, "plugins", p)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst); roots.append(dst)
for m in QML:
    shutil.copytree(os.path.join(qt, "qml", m), os.path.join(out, "qml", m), symlinks=False)
for dp, _, fs in os.walk(os.path.join(out, "qml")):
    roots += [os.path.join(dp, f) for f in fs if f.endswith(".so")]

seen, todo, fromdev, missing = set(), list(roots), set(), set()
while todo:
    for so in needed(todo.pop()):
        if so in seen:
            continue
        seen.add(so)
        if not bundle(so):
            fromdev.add(so); continue
        src = os.path.join(libdir, so)
        if not os.path.exists(src):   # libproxy keeps its backend in a subfolder
            src = os.path.join(libdir, "libproxy", so)
        if not os.path.exists(src):
            missing.add(so); continue
        dst = os.path.join(out, "lib", so)
        shutil.copy2(os.path.realpath(src), dst)
        todo.append(dst)
# OpenSSL 4's provider modules (the default provider is built in; legacy is not needed)
open(os.path.join(out, "bin/qt.conf"), "w").write(
    "[Paths]\nPrefix=..\nLibraries=lib\nPlugins=plugins\nQmlImports=qml\n")
print("bundled:", len(os.listdir(os.path.join(out, "lib"))), "libs")
print("from device:", " ".join(sorted(fromdev)))
not_on_device = sorted(s for s in fromdev if s not in device and s not in NEVER)
if not_on_device:
    print("WARNING not on device:", " ".join(not_on_device))
if missing:
    print("MISSING in sysroot:", " ".join(sorted(missing)))
