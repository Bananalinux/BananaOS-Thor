#
# BananaOS gaming LineageOS: memory and responsiveness tuning for the AYN Thor (owner: agent 6).
#
# Included by: the integration agent / lead adds
#     $(call inherit-product, vendor/banana/android/product/gaming/perf.mk)
# to android/product/banana.mk (this fragment edits nothing else). Full rationale, expected effect, how each item
# is measured and its risk: docs/gaming-lineage/perf.md.
#
# Rules kept here:
#   * every line has a one-line reason, every upstream claim names the repo and path it was read from;
#   * nothing here duplicates a value already set upstream or in banana.mk (a property defined twice in one
#     partition fails the build in build/make/tools/post_process_props.py). Already set elsewhere, so NOT here:
#       ro.lmk.kill_heaviest_task=true, ro.config.low_ram=false           (android/product/banana.mk)
#       PRODUCT_DEXPREOPT_SPEED_APPS += SystemUI,
#       dalvik.vm.systemuicompilerfilter=speed                            (vendor/lineage config/common.mk, lineage-24.0)
#       window/transition animation scale 50 %, no lock screen, no dreams  (android/product/overlay/)
#       dalvik heap: phone-xhdpi-6144-dalvik-heap.mk                       (device/ayn/qcs8550-common common.mk)
#   * anything that could hurt games or stability is behind a BANANA_PERF_* switch and off by default.
#
# Switches (set in the environment before "breakfast", like BANANA_STRIP_AGGRESSIVE):
#   BANANA_PERF_ZRAM_COMP    zram compressor written before the vendor script initialises zram0. Default lz4.
#                            Set to "none" to leave the kernel's default.
#   BANANA_PERF_MGLRU=true   turn on the kernel's multi-generational LRU (built in, off at boot). Default off.
#   BANANA_PERF_USAP=true    keep a pool of pre-forked app processes (faster cold starts, a few MB each). Default off.
#   BANANA_PERF_KEEP_BLUR=true  keep SystemUI's window blurs. Default: blurs off.
#   BANANA_PERF_LMKD_STOCK=true  leave lmkd on AOSP's defaults (only kill_heaviest_task from banana.mk). Default:
#                            the gaming values below.
#   BANANA_PERF_SPEED_APPS   module names compiled with "speed" at build time. Default: the HOME app of the
#                            BANANA_LAUNCHER mode (BananaLauncher or Cocoon) and ThorMenu.
#

# --- What this adds to the image ------------------------------------------------------------------------------------

# android/perf/Android.bp
PRODUCT_PACKAGES += \
    init.banana.perf.rc \
    BananaPerfFrameworksOverlay

# --- Memory: zram ---------------------------------------------------------------------------------------------------
#
# The Thor already gets zram: 50 % of RAM capped at 4 GB, set up at boot completion by the vendor's
# /vendor/bin/init.kernel.post_boot.sh (TheMuppets proprietary_vendor_ayn_qcs8550-common, started by
# init.qti.kernel.rc), with zram.ko from system_dlkm (qcs8550-common modules/modules.load.system_dlkm). So no fstab
# line is added and qcs8550-common is not forked. The size is kept: 4 GB is 50 % of an 8 GB Thor, 25 % of a 16 GB
# one. Only the compressor is chosen (android/perf/init/init.banana.perf.rc).
BANANA_PERF_ZRAM_COMP ?= lz4
ifneq ($(BANANA_PERF_ZRAM_COMP),none)
# Reason: lz4 swaps pages back in faster than the kernel's default lzo-rle; that speeds up resuming a game or the launcher.
PRODUCT_PRODUCT_PROPERTIES += \
    ro.banana.perf.zram_comp=$(BANANA_PERF_ZRAM_COMP)
endif

ifeq ($(BANANA_PERF_MGLRU),true)
# Reason: cheaper reclaim and better working-set protection; off by default until measured on a Thor.
PRODUCT_PRODUCT_PROPERTIES += \
    persist.banana.perf.mglru=1
endif

# --- Memory: lmkd ---------------------------------------------------------------------------------------------------
#
# lmkd reads ro.lmk.* (system/memory/lmkd lmkd.cpp, android-17.0.0_r1, update_props(); a
# persist.device_config.lmkd_native.* value overrides each one). The device sets none of them
# (qcs8550-common properties/*.prop), and init.qcom.rc sets lmkd.reinit=1 at boot completion, which re-reads them.
# The game is the foreground app (adj 0) and the launcher is HOME (adj 600). lmkd kills from the highest adj down, and
# none of the kill reasons below goes under adj 201 unless memory is critical. So these values bring the kills of
# cached apps forward and leave the game and the launcher where they were.
ifneq ($(BANANA_PERF_LMKD_STOCK),true)
# Reason: kill cached apps once the page cache thrashes at 50 % of the file LRU, not 100 %. A game streaming assets
# stutters while its file pages are evicted and read back, long before free memory runs out. (Default 100; 30 on
# low-RAM devices.)
PRODUCT_PRODUCT_PROPERTIES += \
    ro.lmk.thrashing_limit=50
# Reason: treat swap as low at 15 % free, not 10 % (with 4 GB of zram: 600 MB, not 400 MB). A full zram makes every
# reclaim slow, and a game feels that as hitches. Cached apps go first.
PRODUCT_PRODUCT_PROPERTIES += \
    ro.lmk.swap_free_low_percentage=15
endif

# --- Memory: SystemUI ----------------------------------------------------------------------------------------------

ifneq ($(BANANA_PERF_KEEP_BLUR),true)
# Reason: SystemUI blurs whatever is behind the shade on every frame (BlurUtils.kt in LineageOS frameworks_base
# reads this property; the device enables blur with ro.surface_flinger.supports_background_blur=1). Over a running
# game that is a full-screen GPU pass at 120 Hz. persist: a user can turn blurs back on with
# "adb shell setprop persist.sysui.disableBlur false" and a reboot.
PRODUCT_PRODUCT_PROPERTIES += \
    persist.sysui.disableBlur=true
endif

# --- Keeping games alive -------------------------------------------------------------------------------------------

# Reason: ActivityManager's phantom process killer (PhantomProcessList.java, active while the feature flag
# settings_enable_monitor_phantom_procs is true, its default in FeatureFlagUtils.java) kills an app's child
# processes beyond 32 in total (ActivityManagerConstants DEFAULT_MAX_PHANTOM_PROCESSES; trimPhantomProcessesIfNecessary
# returns early when the flag is false). Emulators and PC-game layers that
# run several processes (Wine-based ones, Termux-based tools) die from it mid-game. This is the same switch as
# Developer options > "Disable child process restrictions"; FeatureFlagUtils.isEnabled reads
# persist.sys.fflag.override.<flag>, and a value in Settings.Global still wins.
PRODUCT_PRODUCT_PROPERTIES += \
    persist.sys.fflag.override.settings_enable_monitor_phantom_procs=false

# --- Speed: compiled code ------------------------------------------------------------------------------------------
#
# PRODUCT_DEXPREOPT_SPEED_APPS (build/make core/product.mk, dex_preopt_config.mk "SpeedApps") compiles these modules
# fully ahead of time at build time. Reason: no JIT warm-up the first time the launcher or the menu is opened, and no JIT
# code cache. That cache is anonymous memory in each process; AOT code is clean file pages the kernel can drop.
# On-device dexopt keeps a "speed" odex: ART service only replaces compiled code that is worse than its target, and
# its target for the HOME app is speed-profile (art libartservice Dexopter.java, adjustCompilerFilter).
# If the launcher is updated from outside the image, Android compiles the update with speed-profile (still good).
# The HOME app follows BANANA_LAUNCHER (lineage_banana_thor.mk, read before this file): BananaLauncher (banana, the
# default; android/launcher) or Cocoon (cocoon; android/cocoon). ThorMenu is the quick menu over games, both modes.
ifeq ($(BANANA_LAUNCHER),cocoon)
BANANA_PERF_SPEED_APPS ?= Cocoon ThorMenu
else
BANANA_PERF_SPEED_APPS ?= BananaLauncher ThorMenu
endif
PRODUCT_DEXPREOPT_SPEED_APPS += \
    $(BANANA_PERF_SPEED_APPS)

ifeq ($(BANANA_PERF_USAP),true)
# Reason: Zygote keeps a few pre-forked app processes ready (ZygoteConfig.java: USAP_POOL_ENABLED, read from
# dalvik.vm.usap_pool_enabled), saving the fork on each cold app start. Costs a few MB of RAM per pooled process at
# idle, so it is off by default; it is worth measuring on the 12 and 16 GB models.
PRODUCT_PRODUCT_PROPERTIES += \
    dalvik.vm.usap_pool_enabled=true
endif
