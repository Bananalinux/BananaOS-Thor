#
# HypnOS on LineageOS: what is taken out of the image.
#
# Which of these modules are installed is decided by android/product/gaming/strip.mk (the edition switch
# HYPNOS_EDITION=lite|full and the opt-in switches). The full inventory with a KEEP/REMOVE/ASK-OWNER verdict for
# every package, and the RAM each removal is expected to save, is docs/gaming-lineage/strip.md.
#
# How the removal works. Each module below installs nothing (LOCAL_UNINSTALLABLE_MODULE) and only lists packages in
# LOCAL_OVERRIDES_PACKAGES. build/make/core/main.mk (lineage-24.0, read in LineageOS/android_build):
# product-installed-modules computes the overrides of EVERY module in PRODUCT_PACKAGES (module-overrides reads
# PACKAGES.<m>.OVERRIDES, which app_prebuilt_internal.mk sets from LOCAL_OVERRIDES_PACKAGES) and filters them out of
# the list by name; expand-required-modules then refuses to bring them back as REQUIRED dependencies. The filter is
# by module name, so it works for apps, runtime resource overlays and native executables alike. NOT BUILT on
# lineage-24.0 yet: the pattern (a /dev/null prebuilt that only overrides) is common in LineageOS-based ROMs.
#
# Two consequences of that code worth knowing (they are why some entries below are as they are):
#  * Overrides are computed over the UNFILTERED list, so removing a module does NOT undo what it overrode. Removing
#    LineageSetupWizard (overrides "Provision") does not bring AOSP Provision back: nothing would mark the device
#    set up. That is why strip/provision/ ships HypnosProvisionOverlay (device_provisioned / user_setup_complete
#    default to 1), installed whenever HypnosStrip is. (An earlier version of this file said Provision returned;
#    it does not.)
#  * A name that no makefile defines is simply ignored, so listing a module that a given configuration does not
#    build is harmless. android/product/strip/check-overrides.sh lists names nothing defines in a synced tree.
#

LOCAL_PATH := $(call my-dir)

# ---------------------------------------------------------------------------------------------------------------
# HypnosStrip: always installed (both editions). Nothing left in the image depends on these.
# ---------------------------------------------------------------------------------------------------------------
include $(CLEAR_VARS)
LOCAL_MODULE := HypnosStrip
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_UNINSTALLABLE_MODULE := true
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_SRC_FILES := /dev/null
# Removing LineageSetupWizard (below) also removes Provision (see the header), so whatever installs HypnosStrip must
# install HypnosProvisionOverlay too, or the device is never marked set up. REQUIRED makes that hold even where a
# product lists HypnosStrip without gaming/strip.mk (as hypnos.mk does): base_rules.mk records LOCAL_REQUIRED_MODULES
# for uninstallable modules as well, and main.mk's expand-required-modules installs them. Product module, like the
# overlay it requires, so no cross-partition requirement.
LOCAL_PRODUCT_MODULE := true
LOCAL_REQUIRED_MODULES := HypnosProvisionOverlay
LOCAL_OVERRIDES_PACKAGES := \
    Launcher3QuickStep \
    Launcher3 \
    Launcher3Go \
    Launcher3QuickStepGo \
    QuickSearchBox \
    Launcher3Overlay \
    Launcher3ResCommon \
    DualScreenLauncher3ResCommon \
    LineageSetupWizard \
    EmergencyInfo \
    Backgrounds \
    ThemePicker \
    LiveWallpapersPicker \
    QuickAccessWallet \
    BasicDreams \
    PhotoTable \
    WAPPushManager \
    SimAppDialog \
    SecureElement \
    DeviceAsWebcam \
    CameraExtensionsProxy \
    MusicFX \
    AudioFX \
    PrintRecommendationService \
    BuiltInPrintService \
    BookmarkProvider \
    EasterEgg
# Why each goes (sources: vendor/lineage config/common_mobile.mk, wifionly.mk; build/make target/product/
# handheld_system.mk, handheld_system_ext.mk, handheld_product.mk, full_base.mk; hardware/ayn overlay/*):
#   Launcher3QuickStep    the stock launcher (common_mobile.mk, handheld_system_ext.mk). HypnOS's launcher is the only
#                         HOME (HypnosLauncher, or Cocoon: gaming/launcher.mk, cocoon.mk). Resident process at idle: it
#                         is HOME and SystemUI keeps its TouchInteractionService bound. ALSO Android's only recents UI:
#                         config_recentsComponentName = com.android.launcher3/com.android.quickstep.RecentsActivity
#                         (frameworks/base core/res config.xml) and SystemUI has no RecentsActivity of its own any more,
#                         so without it the Overview key and swipe-up do nothing and Settings offers no gesture
#                         navigation. App switching: android/navkeys (app-switch hold = last app) and the Thor menu's
#                         switcher.
#   Launcher3, Launcher3Go, Launcher3QuickStepGo  the other launcher flavours (packages/apps/Launcher3 Android.bp),
#                         listed so a Go or non-QuickStep config does not bring one back.
#   QuickSearchBox        Launcher3's search widget (handheld_product.mk).
#   Launcher3Overlay, Launcher3ResCommon, DualScreenLauncher3ResCommon  static RROs that target
#                         com.android.launcher3 (vendor/lineage overlay/rro_packages; hardware/ayn overlay/lineage
#                         and overlay/dualscreen, the latter inherited by device/ayn/odin2thor device.mk). With no
#                         launcher3 they overlay nothing; dropping them saves idmap work at boot.
#   LineageSetupWizard    first-run wizard (common.mk). Boot goes straight to Cocoon; HypnosProvisionOverlay marks
#                         the device set up (see the header). Language / Wi-Fi / accounts are set in Settings.
#                         ASK-OWNER: the stock Thor shows a first-run wizard; keeping one is a one-line change.
#   EmergencyInfo         emergency contacts/medical info (wifionly.mk): a phone feature, no modem to call with.
#   Backgrounds, ThemePicker, LiveWallpapersPicker  wallpaper/style pickers (common_mobile.mk, full_base.mk). Cocoon
#                         draws its own background on both screens. Dark theme stays in Settings > Display;
#                         LineageBlackTheme (pure black for the AMOLED panels) is kept.
#   QuickAccessWallet     the wallet tile/screen (common_mobile.mk): needs NFC payments; the Thor has no NFC.
#   BasicDreams, PhotoTable  screensavers (handheld_system.mk, full_base.mk); dreams are switched off by
#                         overlay/HypnosFrameworks.
#   WAPPushManager, SimAppDialog  SMS/WAP push and SIM dialogs (full_base.mk, handheld_system.mk): no modem.
#   SecureElement         OMAPI service, a PERSISTENT process (com.android.se: android:persistent="true",
#                         unconditionally, AOSP packages/apps/SecureElement AndroidManifest.xml). The Thor has no
#                         secure element: no android.hardware.secure_element in qcs8550-common vintf/manifest_kalama
#                         .xml or either proprietary-files.txt, no NFC. With no client and no HAL it is pure idle RAM.
#   DeviceAsWebcam, CameraExtensionsProxy  camera features; the Thor has no camera (qcs8550-common common.mk:
#                         PRODUCT_NO_CAMERA := true).
#   MusicFX               the AOSP equalizer panel players open (handheld_system.mk); AudioFX is also excluded
#                         below. Not resident; ASK-OWNER if the stock Thor had an equalizer.
#   AudioFX               LineageOS's equalizer, only in LineageOS's "full" config (common_mobile_full.mk); listed
#                         so a switch back to it does not bring it in (TARGET_EXCLUDES_AUDIOFX set from hypnos.mk or
#                         a fragment is read too late, see gaming/strip.mk).
#   PrintRecommendationService, BuiltInPrintService  printer discovery and the Mopria-style default print service
#                         (handheld_system.mk). BuiltInPrintService starts discovery when the print UI opens.
#   BookmarkProvider      AOSP browser bookmarks provider; Jelly (kept) keeps its own.
#   EasterEgg             the version easter egg.
include $(BUILD_PREBUILT)

# ---------------------------------------------------------------------------------------------------------------
# HypnosStripUpdater: installed unless HYPNOS_OTA_URI is set (gaming/strip.mk). LineageOS's Updater would offer
# LineageOS's own odin2thor builds (default server download.lineageos.org/api/v2/devices/{device}/builds), which
# are not HypnOS. With HYPNOS_OTA_URI set, Updater stays and reads HypnOS's feed instead (sysprop
# lineage.updater.uri, packages/apps/Updater DeviceInfoUtils.kt; HTTPS only, UpdatesNetworkDataSource.kt): that is
# parity with the stock Thor's OTA updater. Not resident either way (a daily WorkManager job).
# ---------------------------------------------------------------------------------------------------------------
include $(CLEAR_VARS)
LOCAL_MODULE := HypnosStripUpdater
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_UNINSTALLABLE_MODULE := true
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_SRC_FILES := /dev/null
LOCAL_OVERRIDES_PACKAGES := \
    Updater
include $(BUILD_PREBUILT)

# ---------------------------------------------------------------------------------------------------------------
# HypnosStripExtras: only with HYPNOS_STRIP_EXTRAS=true (off by default in both editions). Everyday apps a stock
# handheld also offers. None runs at idle (no persistent process, no bound service), so removing them saves storage
# and first-boot dexopt time, not RAM. They are kept by default for parity; ASK-OWNER which ones the stock Thor has.
# ---------------------------------------------------------------------------------------------------------------
include $(CLEAR_VARS)
LOCAL_MODULE := HypnosStripExtras
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_UNINSTALLABLE_MODULE := true
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_SRC_FILES := /dev/null
LOCAL_OVERRIDES_PACKAGES := \
    ExactCalculator \
    DeskClock \
    Glimpse \
    Canvas
#   ExactCalculator       calculator (common.mk).
#   DeskClock             clock, alarms, timers (handheld_product.mk). Alarms are a capability: removing it leaves
#                         no alarm UI.
#   Glimpse               gallery (common_mobile.mk): the only app that opens a screenshot from its notification.
#   Canvas                LineageOS's image editor (common_mobile.mk): the screenshot "Edit" action.
include $(BUILD_PREBUILT)

# ---------------------------------------------------------------------------------------------------------------
# HypnosStripAggressive: only with HYPNOS_STRIP_AGGRESSIVE=true. Lighter at idle (TeleService is a persistent
# process, the "phone" process, started at boot even without a modem), but each of these is something parts of the
# framework or Settings look for. Untested on the Thor: try it once the default build boots, and check Settings
# (Network & internet, Accounts, Users, Printing, Accessibility), the status bar, and a few emulators for crashes.
# ---------------------------------------------------------------------------------------------------------------
include $(CLEAR_VARS)
LOCAL_MODULE := HypnosStripAggressive
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_UNINSTALLABLE_MODULE := true
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_SRC_FILES := /dev/null
LOCAL_OVERRIDES_PACKAGES := \
    TeleService \
    TelephonyProvider \
    TelephonyProviderHsum \
    MmsService \
    ManagedProvisioning \
    PrintSpooler \
    PrivateSpace \
    AvatarPicker \
    AccessibilityMenu \
    WallpaperCropper \
    DeviceDiagnostics \
    cameraserver
# Why each is risky:
#   TeleService (com.android.phone: android:persistent="true", packages/services/Telephony AndroidManifest.xml),
#   TelephonyProvider (runs in that same process), MmsService  the Thor has no modem and these do nothing useful,
#                         but system_server's telephony/subscription code and SystemUI's signal controllers expect the
#                         "phone" service. Watch Settings > Network & internet and the status bar.
#   ManagedProvisioning   work profiles and device-owner setup (a full edition with work accounts needs it).
#   PrintSpooler          the print framework's spooler; PrintManagerService binds it at user unlock, so it is a
#                         cached process after boot. An app calling PrintManager gets an error instead of a dialog.
#   PrivateSpace          Android's private space.
#   AvatarPicker          profile photo picker (Settings > Users).
#   AccessibilityMenu     the large accessibility menu; other accessibility services stay.
#   WallpaperCropper      used when an app sets a wallpaper; goes with the wallpaper service being off
#                         (overlay/HypnosFrameworksAggressive).
#   DeviceDiagnostics     diagnostics UI.
#   cameraserver          native daemon started by init at boot (handheld_system.mk), with no camera HAL on the
#                         Thor. Apps asking CameraManager for cameras should get an empty list; an app that insists
#                         on media.camera may log errors or wait. Small (a few MB), test emulators that probe it.
include $(BUILD_PREBUILT)

# ---------------------------------------------------------------------------------------------------------------
# HypnosStripAggressiveLite: only lite edition AND HYPNOS_STRIP_AGGRESSIVE=true. Things the full edition's Google
# sync adapters need (MindTheGapps' GoogleCalendarSyncAdapter writes to CalendarProvider).
# ---------------------------------------------------------------------------------------------------------------
include $(CLEAR_VARS)
LOCAL_MODULE := HypnosStripAggressiveLite
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_UNINSTALLABLE_MODULE := true
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_SRC_FILES := /dev/null
LOCAL_OVERRIDES_PACKAGES := \
    CalendarProvider
#   CalendarProvider      no calendar app is in the image (Etar is only in LineageOS's "full" config); an app that
#                         writes events (none of ours) fails.
include $(BUILD_PREBUILT)

# ---------------------------------------------------------------------------------------------------------------
# HypnosStripGapps: full edition only (gaming/strip.mk). Parts of MindTheGapps (vendor/gapps, branch cinnamonbun,
# arm64/arm64-vendor.mk and common/common-vendor.mk) that a game handheld does not need and that cost RAM.
# Google Play, Play Services, the Google setup wizard, TTS (SpeechServicesByGoogle), TalkBack, Digital Wellbeing
# and Family Link stay: they are part of a stock Google Android device and some games/apps expect them.
# ---------------------------------------------------------------------------------------------------------------
include $(CLEAR_VARS)
LOCAL_MODULE := HypnosStripGapps
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_UNINSTALLABLE_MODULE := true
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_SRC_FILES := /dev/null
LOCAL_OVERRIDES_PACKAGES := \
    Velvet \
    VelvetTitan \
    AndroidAutoStub
#   Velvet, VelvetTitan   the Google app (search, Assistant, hotword). Keeps background services alive after boot;
#                         installable from Play by anyone who wants it. ASK-OWNER if the stock Thor preinstalls it.
#   AndroidAutoStub       Android Auto: a car-phone feature, no use on a handheld without a modem.
include $(BUILD_PREBUILT)
