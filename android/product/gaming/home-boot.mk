#
# HypnOS gaming fragment: boot straight into the launcher, the Home button, the first run, sleep without a lock
# screen. docs/gaming-lineage/home-boot.md explains every choice; android/homeboot holds the modules.
#
# Included by: android/product/hypnos.mk, with the other gaming fragments.
#
# Depends on (owned elsewhere, not set here):
#   - Exactly one HOME app, chosen by HYPNOS_LAUNCHER (lineage_hypnos_thor.mk): HypnosLauncher (gaming/launcher.mk)
#     or Cocoon (gaming/cocoon.mk), each with its own overlay for the bottom panel's SECONDARY_HOME
#     (config_secondaryHomePackage). "The launcher" below means whichever one is built.
#   - Launcher3* and LineageSetupWizard removed (android/product/strip). Provision does NOT come back: main.mk
#     collects overrides from the unfiltered package list, so LineageSetupWizard's "overrides: Provision"
#     (packages/apps/SetupWizard/app/Android.bp) still applies (found by the strip work).
#   - Provisioning: HypnosProvisionOverlay (android/product/strip/provision, installed by gaming/strip.mk in both
#     editions) sets def_device_provisioned / def_user_setup_complete = true. It is the ONLY provisioning mechanism;
#     this fragment doesn't repeat it.
#   - No lock screen, half-length animations (android/product/overlay/HypnosSettingsProvider).
#
# Switches (set in the environment before "breakfast", like HYPNOS_STRIP_AGGRESSIVE):
#   HYPNOS_BOOTANIMATION  short (default) | lineage | none
#   HYPNOS_NAVBAR         hidden (default) | shown     first-boot value of persist.hypnos.navbar (top screen)
#   HYPNOS_FIRSTRUN       false (default) | true       the lean first run inside the launcher (HypnosFirstRun)
#   HYPNOS_DOCK_HOME      false (default) | true       an external display turns on without asking (userdebug only)
#

HYPNOS_HOMEBOOT_DIR := vendor/hypnos/android/homeboot

# --- First run: none by default. Provisioned from the first boot ------------------------------------------------
# With HypnosProvisionOverlay (above) and no wizard or Provision installed, the first HOME after boot is the launcher
# (after Settings' FallbackHome for the moment user 0's storage takes to unlock). Language, Wi-Fi, time zone and (full
# edition) the Google account are reached from the launcher or the Thor menu through Settings' own screens. Our
# overlays: no keyguard and no wallpaper wait (Frameworks), rotation (SettingsProvider), Home key (LineageSDK), stats
# off (LineageSettingsProvider: LineageOS turns them on because its wizard asks; nobody asks here).
PRODUCT_PACKAGES += \
    HypnosHomeBootFrameworksOverlay \
    HypnosHomeBootSettingsProviderOverlay \
    HypnosHomeBootLineageSDKOverlay \
    HypnosHomeBootLineageSettingsOverlay

# HYPNOS_FIRSTRUN=true: the lean first run (language, Wi-Fi, time zone, the storage card), drawn by the launcher on
# its own first start, not a wizard before it. This adds only its platform half, HypnosFirstRun: a call()-only
# provider on /system_ext that does the settings writes (no UI, no boot receiver, nothing on the boot path). The
# launcher finds it by its authority, org.hypnos.firstrun; absent (the default), the launcher shows no first run.
# The interface is in docs/gaming-lineage/home-boot.md, "Optional lean first run".
# (Not yet called by any launcher: with the switch on, the helper is installed and nothing uses it.)
HYPNOS_FIRSTRUN ?= false
ifeq ($(HYPNOS_FIRSTRUN),true)
PRODUCT_PACKAGES += \
    HypnosFirstRun
endif
# --- Boot animation -----------------------------------------------------------------------------------------------
# LineageOS's (vendor/lineage/bootanimation) ends with a "c" part of 210 frames at 60 fps: 3.5 s played to the end
# AFTER the system is ready, during which WindowManager keeps input off and sys.boot_completed waits
# (WindowManagerService.performEnableScreen -> checkBootAnimationCompleteLocked). Ours stops within 100 ms.
HYPNOS_BOOTANIMATION ?= short
ifeq ($(HYPNOS_BOOTANIMATION),short)
PRODUCT_PACKAGES += \
    hypnos-bootanimation.zip
# /product/media/ + this name (frameworks/base cmds/bootanimation/BootAnimation.cpp findBootAnimationFile)
PRODUCT_PRODUCT_PROPERTIES += \
    ro.product.bootanim.file=hypnos-bootanimation.zip
endif
ifeq ($(HYPNOS_BOOTANIMATION),none)
# No animation at all: bootanimation exits at once (cmds/bootanimation/BootAnimationUtil.cpp bootAnimationDisabled).
# The panels show the bootloader's splash, then black, until the launcher draws. Saves the animation's GPU/CPU time
# during boot (small) at the cost of no sign of life for several seconds.
PRODUCT_SYSTEM_PROPERTIES += \
    debug.sf.nobootanimation=1
endif

# --- The top screen's navigation bar (init/init.hypnos-homeboot.rc) ---------------------------------------------
HYPNOS_NAVBAR ?= hidden
PRODUCT_PACKAGES += \
    init.hypnos-homeboot.rc
PRODUCT_PRODUCT_PROPERTIES += \
    persist.hypnos.navbar=$(HYPNOS_NAVBAR)
# Its property context (sepolicy/private) is added in android/product/BoardConfigHypnos.mk: the sepolicy dirs are
# board variables, not product variables.

# --- No "ThemeHomeDelay" before the first Home --------------------------------------------------------------------
# com.android.systemui.shared.enable_home_delay pinned DISABLED and READ_ONLY (android/homeboot/release). It is
# already off in LineageOS 24.0's release, but read-write, so a runtime device_config value could make Home wait up to
# 15 s for SystemUI's theme on every boot. A release-config contribution, the only way a product can set an aconfig
# value (build/make core/release_config.mk: PRODUCT_RELEASE_CONFIG_MAPS).
PRODUCT_RELEASE_CONFIG_MAPS += \
    $(HYPNOS_HOMEBOOT_DIR)/release/release_config_map.textproto

# --- Docking to a TV or monitor: opt-in ---------------------------------------------------------------------------
# HYPNOS_DOCK_HOME=true. On Android 17 an external display stays OFF after it is plugged in until the user accepts
# SystemUI's "connected display" prompt (ExternalDisplayPolicy.handleExternalDisplayConnectedLocked). This property
# skips the prompt, but only on userdebug and eng builds (ExternalDisplayPolicy.shouldAutoEnable). Once on, the
# display is "extended" by default (Settings.Secure.mirror_built_in_display = 0), so WindowManager gives it system
# decorations and starts the secondary home on it: the launcher's SECONDARY_HOME (docs/gaming-lineage/home-boot.md, "Dock").
HYPNOS_DOCK_HOME ?= false
ifeq ($(HYPNOS_DOCK_HOME),true)
PRODUCT_SYSTEM_PROPERTIES += \
    persist.sys.display.enable_on_connect.external=true
endif

# --- Keeping a game alive behind the launcher ---------------------------------------------------------------------
# Home only moves the launcher's task to the front (RootWindowContainer.startHomeOnTaskDisplayArea); the game is paused
# and stopped, not finished. These make sure nothing turns that into a kill:
#   - "Don't keep activities" off (Settings.Global.ALWAYS_FINISH_ACTIVITIES; AOSP default 0, not changed).
#   - lmkd: ro.lmk.kill_heaviest_task (hypnos.mk); the PREVIOUS app adj protects the game just left. Further lmkd
#     tuning belongs to the memory/performance fragments (the strip and performance fragments).
# Nothing to set here.
