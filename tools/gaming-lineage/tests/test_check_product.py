#!/usr/bin/env python3
"""Tests for tools/gaming-lineage/check_product.py.

Builds a tiny fake LineageOS tree (build/make, device/ayn/odin2thor, vendor/lineage) in a temporary directory and a
fake HypnOS repository holding a COPY of this repository's real android/product (so the real hypnos.mk,
lineage_hypnos_thor.mk and gaming fragments are what gets evaluated), then breaks things one at a time.

    python3 -I tools/gaming-lineage/tests/test_check_product.py
"""

import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
from unittest import mock
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.dirname(HERE))
import check_product  # noqa: E402

FAKE_LINEAGE_ODIN2THOR = """\
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)

# Inherit from odin2thor device
$(call inherit-product, device/ayn/odin2thor/device.mk)

# Inherit some common Lineage stuff.
$(call inherit-product, vendor/lineage/config/common_full_tablet_wifionly.mk)

PRODUCT_NAME := lineage_odin2thor
PRODUCT_DEVICE := odin2thor
PRODUCT_MANUFACTURER := AYN
PRODUCT_BRAND := AYN
PRODUCT_MODEL := Thor
PRODUCT_SYSTEM_DEVICE := thor
PRODUCT_SYSTEM_NAME := Thor

PRODUCT_BUILD_PROP_OVERRIDES += \\
    SystemDevice=Thor \\
    SystemName=thor \\
    DeviceProduct=odin2thor
"""


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(textwrap.dedent(text))


class Fixture:
    def __init__(self):
        self.dir = tempfile.mkdtemp(prefix="check-product-test-")
        self.top = os.path.join(self.dir, "top")
        self.hypnos = os.path.join(self.dir, "hypnos")
        t, b = self.top, self.hypnos
        write(f"{t}/build/make/target/product/core_64_bit_only.mk", "PRODUCT_VENDOR_PROPERTIES += ro.zygote=zygote64\n")
        write(f"{t}/build/make/target/product/full_base.mk", "PRODUCT_PACKAGES += Settings\n")
        write(f"{t}/build/make/core/envsetup.mk", "ART_APEX_JARS := com.android.art:core-oj\n")
        write(f"{t}/device/ayn/odin2thor/lineage_odin2thor.mk", FAKE_LINEAGE_ODIN2THOR)
        write(f"{t}/device/ayn/odin2thor/device.mk", """\
            PRODUCT_PACKAGES += charger_rgb
            PRODUCT_SOONG_NAMESPACES += $(LOCAL_PATH)
            $(call inherit-product, hardware/ayn/overlay/dualscreen/dualscreen.mk)
            """)
        write(f"{t}/device/ayn/odin2thor/Android.bp", 'soong_namespace {}\ncc_binary {\n    name: "charger_rgb",\n}\n')
        write(f"{t}/hardware/ayn/overlay/dualscreen/dualscreen.mk", """\
            PRODUCT_PACKAGES += DualScreenFrameworksResCommon
            PRODUCT_SOONG_NAMESPACES += $(LOCAL_PATH)
            """)
        write(f"{t}/hardware/ayn/overlay/dualscreen/Android.bp",
              'soong_namespace {}\nruntime_resource_overlay {\n    name: "DualScreenFrameworksResCommon",\n}\n')
        write(f"{t}/vendor/lineage/config/common_mini_tablet_wifionly.mk", """\
            PRODUCT_PACKAGES += Launcher3QuickStep
            ifneq ($(TARGET_EXCLUDES_AUDIOFX),true)
            PRODUCT_PACKAGES += AudioFX
            endif
            """)
        write(f"{t}/vendor/lineage/config/common_full_tablet_wifionly.mk", "PRODUCT_PACKAGES += Etar\n")
        write(f"{t}/packages/apps/Launcher3/Android.bp",
              'android_app {\n    name: "Launcher3QuickStep",\n    overrides: ["Launcher3"],\n}\n')
        # The fake HypnOS repository: the real product files, plus stand-ins for modules other areas define.
        shutil.copytree(os.path.join(REPO, "android"), f"{b}/android")   # all areas' real modules and fragments
        # Stand-ins for the two HOME apps and their gated fragments, until the owners' versions are merged.
        write(f"{b}/android/launcher-standin/Android.bp", 'android_app {\n    name: "HypnosLauncher",\n}\n')
        for frag, value, module in (("launcher.mk", "hypnos", "HypnosLauncher"), ("cocoon.mk", "cocoon", "Cocoon")):
            with open(f"{b}/android/product/gaming/{frag}") as f:
                gated = "HYPNOS_LAUNCHER" in "".join(l for l in f if not l.startswith("#"))
            if not gated:   # still the placeholder
                with open(f"{b}/android/product/gaming/{frag}", "a") as f:
                    f.write(f"ifeq ($(HYPNOS_LAUNCHER),{value})\nPRODUCT_PACKAGES += {module}\nendif\n")
        if not os.path.exists(f"{b}/android/cocoon"):   # until the Cocoon area's module is merged
            write(f"{b}/android/cocoon/Android.bp", 'android_app_import {\n    name: "Cocoon",\n    apk: "Cocoon.apk",\n}\n')
            write(f"{b}/android/cocoon/Cocoon.apk", "")

    def run(self, *extra, manifest=False):
        argv = ["--top", self.top, "--hypnos", self.hypnos,
                "--forbid", "Launcher3,Launcher3QuickStep", "-v"]
        if manifest:
            argv += ["--manifest", f"{self.hypnos}/android/manifest/hypnos.xml"]
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = check_product.main(argv + list(extra))
        return rc, buf.getvalue()

    def run_raw(self, argv):
        buf, err = io.StringIO(), io.StringIO()
        with redirect_stdout(buf), redirect_stderr(err):
            rc = check_product.main(argv)
        return rc, buf.getvalue() + err.getvalue()

    def append(self, rel, text):
        with open(os.path.join(self.hypnos, rel), "a") as f:
            f.write(textwrap.dedent(text))

    def cleanup(self):
        shutil.rmtree(self.dir)


class CheckProductTest(unittest.TestCase):
    def setUp(self):
        self.fx = Fixture()

    def tearDown(self):
        self.fx.cleanup()

    def errors(self, out):
        return [l for l in out.splitlines() if l.startswith("ERROR")]

    def test_mistyped_top_or_hypnos_is_a_usage_error(self):
        rc, _ = self.fx.run_raw(["--top", self.fx.top + "-typo", "--hypnos", self.fx.hypnos])
        self.assertEqual(rc, 2)
        self.assertFalse(os.path.exists(self.fx.top + "-typo"))   # and nothing is created there
        rc, _ = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.dir])
        self.assertEqual(rc, 2)

    def test_d_without_a_value_is_a_usage_error(self):
        for d in ("HYPNOS_EDITION", "HYPNOS EDITION=full", "=full"):
            rc, out = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.hypnos, "-D", d])
            self.assertEqual(rc, 2, d)
            self.assertIn("want NAME=VALUE", out)
        rc, _ = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.hypnos, "-D", "HYPNOS_EDITION=full"])
        self.assertNotEqual(rc, 2)

    def test_forbid_given_twice_keeps_both_lists(self):
        # run() passes --forbid Launcher3,Launcher3QuickStep first; a second --forbid must not drop that list
        rc, out = self.fx.run("--forbid", "NoSuchModuleX")
        self.assertIn("forbidden module: Launcher3QuickStep is overridden by", out)

    def test_only_one_boot_animation(self):
        t = self.fx.top
        with open(f"{t}/vendor/lineage/config/common_mini_tablet_wifionly.mk", "a") as f:
            f.write("PRODUCT_PACKAGES += bootanimation.zip bootanimation-dark.zip\n")
        write(f"{t}/vendor/lineage/bootanimation/Android.bp",
              'prebuilt_media {\n    name: "bootanimation.zip",\n}\n'
              'install_symlink {\n    name: "bootanimation-dark.zip",\n}\n')
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)
        self.assertIn("INFO  boot animation: hypnos-bootanimation.zip only", out)
        rc, out = self.fx.run("-D", "HYPNOS_BOOTANIMATION=lineage")   # ours left out: LineageOS's stays, alone
        self.assertEqual(rc, 0, out)
        self.assertNotIn("boot animation", out)
        bp = f"{self.fx.hypnos}/android/homeboot/Android.bp"
        with open(bp) as f:
            text = f.read()
        self.assertIn('"bootanimation-dark.zip",\n    ],', text)
        with open(bp, "w") as f:
            f.write(re.sub(r"\n    overrides: \[[^\]]*\],", "", text, count=1))
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("ERROR boot animation: hypnos-bootanimation.zip and LineageOS's bootanimation.zip, "
                      "bootanimation-dark.zip would both be installed", out)

    def test_misspelt_forbid_names(self):
        # the shallow clones lack most upstream modules: an unknown name alone is only INFO (no always-firing warning)
        rc, out = self.fx.run("--forbid", "NoSuchModuleX,Launcher3QuickStepGo")
        self.assertEqual(rc, 0, out)
        self.assertIn("INFO  forbidden module: --forbid NoSuchModuleX: not defined in the clones", out)
        self.assertNotIn("--forbid Launcher3QuickStepGo", out)   # known-modules.txt: defined upstream
        self.assertNotIn("--forbid Launcher3:", out)              # overridden by name: known
        # close to a module that is defined: a warning naming it
        rc, out = self.fx.run("--forbid", "Launcher3QuickStepp")
        self.assertEqual(rc, 0, out)
        self.assertIn("WARN  forbidden module: --forbid Launcher3QuickStepp: defined nowhere in the clones, but "
                      "Launcher3QuickStep is", out)
        # one of ours is always in the tree: a name like ours that nothing defines is an error
        rc, out = self.fx.run("--forbid", "HypnosLaunchr")
        self.assertEqual(rc, 1)
        self.assertIn("ERROR forbidden module: --forbid HypnosLaunchr: no Android.bp/Android.mk in this "
                      "repository", out)
        # a full checkout has every module's sources: any name defined nowhere is an error
        for d in check_product.FULL_TREE_MARKERS:
            os.makedirs(os.path.join(self.fx.top, d), exist_ok=True)
        rc, out = self.fx.run("--forbid", "NoSuchModuleX")
        self.assertEqual(rc, 1)
        self.assertIn("ERROR forbidden module: --forbid NoSuchModuleX: no Android.bp/Android.mk in this checkout", out)

    def test_a_misspelt_switch_in_the_environment_is_a_warning(self):
        # (the caller's own HYPNOS_* variables left out: CI sets HYPNOS_SDK_DIR, which the fixture's tree doesn't read)
        clean = {k: v for k, v in os.environ.items() if not k.startswith("HYPNOS_")}
        with mock.patch.dict(os.environ, dict(clean, HYPNOS_EDITON="full"), clear=True):
            rc, out = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.hypnos])
        self.assertIn("WARN  environment: HYPNOS_EDITON is set, but no file under android/ reads it", out)
        with mock.patch.dict(os.environ, dict(clean, HYPNOS_EDITION="full"), clear=True):
            rc, out = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.hypnos])
        self.assertNotIn("environment:", out)

    def test_d_with_a_misspelt_switch_is_a_usage_error(self):
        rc, out = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.hypnos, "-D", "HYPNOS_EDITON=full"])
        self.assertEqual(rc, 2)
        self.assertIn("HYPNOS_EDITON: no file under android/ reads it", out)
        rc, _ = self.fx.run_raw(["--top", self.fx.top, "--hypnos", self.fx.hypnos, "-D", "TARGET_FOO=1"])
        self.assertNotEqual(rc, 2)   # only HYPNOS_* names are ours to know

    def test_tree_without_any_lineage_repository_is_an_error(self):
        empty = os.path.join(self.fx.dir, "empty-top")
        os.makedirs(empty)
        rc, out = self.fx.run_raw(["--top", empty, "--hypnos", self.fx.hypnos])
        self.assertEqual(rc, 1)
        self.assertIn("nothing to check the product against", out)

    def test_real_product_files_are_clean(self):
        rc, out = self.fx.run()
        self.assertEqual(self.errors(out), [], out)
        self.assertEqual(rc, 0)
        # HypnosStrip and (in hypnos mode) HypnosLauncher both override it; the checker names the first it finds
        self.assertRegex(out, r"Launcher3QuickStep is overridden by (HypnosStrip|HypnosLauncher)")
        # gamemode.mk's $(or $(HYPNOS_EMULATORS),core) is evaluated, so no $(error) and core = RetroArch;
        # its APK is not fetched, but hypnos-apk-retroarch has an enabled: guard, so that is no warning.
        self.assertNotIn("APK not fetched", out)
        # exfatprogs is not cloned, but it is a known lineage-24.0 project.
        self.assertIn("INFO  known upstream module: fsck.exfat", out)

    def test_missing_non_apk_source_is_a_different_warning(self):
        write(f"{self.fx.hypnos}/android/system/etc/Android.bp",
              'prebuilt_etc {\n    name: "hypnos-thing.conf",\n    src: "thing.conf",\n}\n')
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)
        self.assertIn("WARN  missing module source: hypnos-thing.conf", out)
        self.assertIn("not installed (Soong still parses it)", out)

    def test_guarded_module_without_source_is_only_info(self):
        write(f"{self.fx.hypnos}/android/system/etc/Android.bp",
              'android_app_import {\n    name: "hypnos-guarded",\n    apk: "x.apk",\n'
              '    enabled: select(soong_config_variable("hypnos", "have"), {\n        true: true,\n'
              '        default: false,\n    }),\n}\n')
        rc, out = self.fx.run()
        self.assertNotIn("WARN  APK not fetched: hypnos-guarded", out)
        self.assertIn("INFO  guarded module: hypnos-guarded", out)

    def test_board_variable_in_a_fragment(self):
        self.fx.append("android/product/gaming/perf.mk", "PRODUCT_PRIVATE_SEPOLICY_DIRS += vendor/hypnos/x\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("ERROR board variable in a product makefile", out)

    def test_find_ignore_prunes_like_soong(self):
        write(f"{self.fx.hypnos}/tools/x/fixtures/bad/Android.bp", 'cc_binary {\n    name: "fx",\n    srcs: ["no.c"],\n}\n')
        rc, out = self.fx.run()
        self.assertIn("missing module source: fx", out)
        write(f"{self.fx.hypnos}/tools/x/fixtures/.find-ignore", "")
        rc, out = self.fx.run()
        self.assertNotIn("missing module source: fx", out)

    def test_read_order_is_alphabetical_after_the_parent(self):
        rc, out = self.fx.run()
        order = [l for l in out.splitlines() if "read order" in l][0].split("read order: ", 1)[1].split(" -> ")
        frags = [os.path.basename(p) for p in order if "/gaming/" in p]
        self.assertEqual(frags, sorted(frags))
        self.assertEqual(len(frags), 11)
        self.assertLess(order.index("device/ayn/odin2thor/device.mk"),
                        order.index("vendor/hypnos/android/product/hypnos.mk"))
        self.assertLess(order.index("vendor/hypnos/android/product/hypnos.mk"),
                        order.index("vendor/lineage/config/common_mini_tablet_wifionly.mk"))

    def test_missing_fragment_is_an_error(self):
        os.remove(f"{self.fx.hypnos}/android/product/gaming/perf.mk")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("inherit-product vendor/hypnos/android/product/gaming/perf.mk does not exist", out)

    def test_missing_upstream_makefile_in_a_present_repo_is_an_error(self):
        os.remove(f"{self.fx.top}/hardware/ayn/overlay/dualscreen/dualscreen.mk")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("hardware/ayn/overlay/dualscreen/dualscreen.mk does not exist", out)

    def test_makefile_in_an_absent_repo_is_only_info(self):
        self.fx.append("android/product/gaming/bench.mk",
                       "$(call inherit-product, frameworks/native/build/phone-xhdpi-6144-dalvik-heap.mk)\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)
        self.assertIn("INFO  not in the clones", out)

    def test_undefined_own_module(self):
        self.fx.append("android/product/gaming/thormenu.mk", "PRODUCT_PACKAGES += HypnosTestApp\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("ERROR undefined module: HypnosTestApp", out)
        rc, out = self.fx.run("--expect-external", "HypnosTestApp")
        self.assertEqual(rc, 0, out)

    def test_launcher_default_is_hypnos(self):
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)
        self.assertIn("HYPNOS_LAUNCHER=hypnos: HypnosLauncher installed", out)

    def test_launcher_cocoon(self):
        write(f"{self.fx.hypnos}/android/cocoon/prebuilt/Cocoon.apk", "")   # what fetch.sh puts there
        rc, out = self.fx.run("-D", "HYPNOS_LAUNCHER=cocoon")
        self.assertEqual(rc, 0, out)
        self.assertIn("HYPNOS_LAUNCHER=cocoon: Cocoon installed", out)
        shutil.rmtree(f"{self.fx.hypnos}/android/cocoon")
        rc, out = self.fx.run("-D", "HYPNOS_LAUNCHER=cocoon")
        self.assertEqual(rc, 1)
        self.assertIn("Cocoon", "".join(l for l in out.splitlines() if l.startswith("ERROR")))

    def test_launcher_bad_value(self):
        rc, out = self.fx.run("-D", "HYPNOS_LAUNCHER=launcher3")
        self.assertEqual(rc, 1)
        self.assertIn("HYPNOS_LAUNCHER must be hypnos or cocoon", out)

    def test_two_home_apps(self):
        self.fx.append("android/product/gaming/gamemode.mk", "PRODUCT_PACKAGES += Cocoon\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("Cocoon is installed although HYPNOS_LAUNCHER=hypnos", out)

    def test_launcher_not_installed(self):
        p = f"{self.fx.hypnos}/android/product/gaming/launcher.mk"
        with open(p, "w") as f:
            f.write("# empty\n")
        rc, out = self.fx.run()
        self.assertIn("needs the HOME app HypnosLauncher installed (defined but not in PRODUCT_PACKAGES)", out)

    def test_comment_markers_inside_strings(self):
        # "/*" in a glob, "//" in a URL and `/*` in a raw string are not comments: the module after them is seen.
        write(f"{self.fx.hypnos}/android/testapp/Android.bp",
              'filegroup {\n    name: "hypnos-test-frames",\n    srcs: ["part0/*.png", `part1/*.png`],\n'
              '    // a real comment\n    url: "https://example.org/x",\n}\n'
              'android_app {\n    name: "HypnosTestApp",\n}\n'
              'filegroup {\n    name: "hypnos-test-more",\n    srcs: ["part2/*/frame.png"],\n}\n'
              '/* a real\n   block comment */\n')
        self.fx.append("android/product/gaming/thormenu.mk", "PRODUCT_PACKAGES += HypnosTestApp\n")
        rc, out = self.fx.run()
        self.assertNotIn("undefined module: HypnosTestApp", out)
        self.assertEqual(rc, 0, out)

    def test_soong_namespace_must_be_listed(self):
        write(f"{self.fx.hypnos}/android/testapp/Android.bp",
              'soong_namespace {}\nandroid_app {\n    name: "HypnosTestApp",\n}\n')
        self.fx.append("android/product/gaming/thormenu.mk", "PRODUCT_PACKAGES += HypnosTestApp\n")
        rc, out = self.fx.run()
        self.assertIn("ERROR namespace: HypnosTestApp", out)
        self.fx.append("android/product/gaming/thormenu.mk",
                       "PRODUCT_SOONG_NAMESPACES += vendor/hypnos/android/testapp\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)

    def test_duplicate_sysprops(self):
        self.fx.append("android/product/gaming/perf.mk", "PRODUCT_PRODUCT_PROPERTIES += ro.lmk.kill_heaviest_task=false\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("ERROR duplicate sysprop: [product]", out)

    def test_same_value_or_optional_sysprop_is_fine(self):
        self.fx.append("android/product/gaming/perf.mk", """\
            PRODUCT_PRODUCT_PROPERTIES += ro.lmk.kill_heaviest_task=true
            PRODUCT_PRODUCT_PROPERTIES += ro.hypnos.thing?=1
            """)
        self.fx.append("android/product/gaming/parity.mk", "PRODUCT_PRODUCT_PROPERTIES += ro.hypnos.thing=2\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)

    def test_same_prop_in_different_partitions_is_fine(self):
        self.fx.append("android/product/gaming/perf.mk", "PRODUCT_VENDOR_PROPERTIES += ro.lmk.kill_heaviest_task=false\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)

    def test_edition_switch(self):
        self.fx.append("android/product/gaming/strip.mk", """\
            ifeq ($(HYPNOS_EDITION),full)
            PRODUCT_PACKAGES += GmsCore
            endif
            """)
        rc, out = self.fx.run()
        self.assertEqual(rc, 0, out)   # lite: GmsCore not added, so not reported
        rc, out = self.fx.run("-D", "HYPNOS_EDITION=full")
        self.assertIn("needs MindTheGapps at vendor/gapps", out)          # hypnos-gapps.xml not synced
        write(f"{self.fx.top}/vendor/gapps/arm64/arm64-vendor.mk", "PRODUCT_PACKAGES += Phonesky\n")
        rc, out = self.fx.run("-D", "HYPNOS_EDITION=full")
        self.assertNotIn("needs MindTheGapps at vendor/gapps", out)
        self.assertIn("ERROR undefined module: GmsCore", out)
        rc, out = self.fx.run("-D", "HYPNOS_EDITION=bogus")
        self.assertIn("HYPNOS_EDITION must be lite or full", out)

    def test_fragment_sees_hypnos_mk_variables_but_not_a_later_fragment(self):
        # strip.mk is read after cocoon.mk (alphabetical), so cocoon.mk can't see a variable strip.mk sets.
        self.fx.append("android/product/gaming/strip.mk", "HYPNOS_FROM_STRIP := yes\n")
        self.fx.append("android/product/gaming/cocoon.mk", """\
            ifeq ($(HYPNOS_FROM_STRIP),yes)
            PRODUCT_PACKAGES += SeenTooEarly
            endif
            ifeq ($(HYPNOS_EDITION),full)
            PRODUCT_PACKAGES += SeenEditionFull
            endif
            """)
        rc, out = self.fx.run()
        self.assertNotIn("SeenTooEarly", out)
        self.assertNotIn("SeenEditionFull", out)
        write(f"{self.fx.top}/vendor/gapps/arm64/arm64-vendor.mk", "PRODUCT_PACKAGES += Phonesky\n")
        rc, out = self.fx.run("-D", "HYPNOS_EDITION=full")
        self.assertIn("ERROR undefined module: SeenEditionFull", out)

    def test_stock_launcher_without_override_is_forbidden(self):
        p = f"{self.fx.hypnos}/android/product/gaming/strip.mk"
        with open(p) as f:
            text = f.read()
        with open(p, "w") as f:
            f.write(text.replace("    HypnosStrip\n", "    HypnosProvisionOverlay\n"))
        # HypnosLauncher overrides the stock launchers too; take that away as well so nothing removes them
        bp = f"{self.fx.hypnos}/android/launcher/Android.bp"
        with open(bp) as f:
            text = f.read()
        with open(bp, "w") as f:
            f.write(text.replace('        "Launcher3QuickStep",\n', ""))
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("ERROR forbidden module: Launcher3QuickStep would be installed", out)

    def test_device_line_drift(self):
        p = f"{self.fx.top}/device/ayn/odin2thor/lineage_odin2thor.mk"
        with open(p, "a") as f:
            f.write("PRODUCT_CHARACTERISTICS := tablet,nosdcard\n")
        rc, out = self.fx.run()
        self.assertEqual(rc, 1)
        self.assertIn("ERROR device lines", out)

    def test_manifest_pins(self):
        d = f"{self.fx.top}/device/ayn/odin2thor"
        env = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t",
                   GIT_COMMITTER_EMAIL="t@t")
        for cmd in (["init", "-q"], ["add", "-A"], ["commit", "-qm", "x"]):
            subprocess.run(["git", *cmd], cwd=d, check=True, env=env, capture_output=True)
        rc, out = self.fx.run(manifest=True)
        self.assertIn("ERROR manifest: device/ayn/odin2thor: clone is at", out)
        self.assertIn("WARN  manifest: kernel/ayn/qcs8550", out)   # no clone: not checked, not an error
        self.assertNotIn("linkfile src android/product/BoardConfigHypnos.mk missing", out)



class Wrapper(unittest.TestCase):
    def test_usage_and_help(self):
        sh = os.path.join(os.path.dirname(HERE), "check-product.sh")
        for args, rc in (([], 2), (["--help"], 0), (["-h"], 0)):
            p = subprocess.run(["sh", sh, *args], capture_output=True, text=True)
            self.assertEqual(p.returncode, rc, args)
            self.assertIn("Exit status: 0 no errors", p.stdout)   # the whole header, options included
            self.assertIn("--expect-external", p.stdout)
            self.assertNotIn("set -eu", p.stdout)


if __name__ == "__main__":
    unittest.main()
