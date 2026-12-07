# Stock Thor parity: the release checklist

This lists everything the stock AYN Thor ROM (Android 13) does, and for each item what LineageOS 24.0 for the Thor
(`odin2thor`) already does, what HypnOS adds, and how to check it on a Thor. The **id** column is the row key in
`tools/gaming-lineage/bench/parity.tsv` (agent 7's harness; `bench parity` runs the adb checks). A row with no id is
not in that file yet: the appendix lists those rows in its format.

**Nothing here has run on a Thor.** "done" means implemented and tested on a PC against a stand-in `/sys`
(`sh android/system/hwd/tests/hwd-test.sh`: 236 checks, with gcc, clang, and gcc with ASan/UBSan, plus
`tests/padmap-test.c`). Every behaviour on hardware is **unverified** until the "test" column has been done on a
Thor.

States:

- **upstream**: LineageOS 24.0 already does it (repository and path cited).
- **done**: HypnOS does it, tested on a PC only.
- **ThorMenu** / **launcher**: needs agent 4's or agent 6's app to drive it. The mechanism is in place.
- **owner**: needs a file or a decision from the owner.
- **gap**: missing, with the fix proposed.

Sources read, all at lineage-24.0 tip:

| Repository | Commit |
|---|---|
| LineageOS `android_device_ayn_odin2thor` | `ebbd45d` |
| `android_device_ayn_qcs8550-common` | `9223cd8` |
| `android_hardware_ayn` | `3f7b4c7` |
| `android_kernel_ayn_qcs8550` and its common-modules | |
| `android_frameworks_base` | `a50a09ec` |
| `android_build` | |
| TheMuppets `proprietary_vendor_ayn_*` | HEAD |
| Wingdom/thor-features (Apache-2.0) | `2398be2` |

Stock behaviour comes from AYN's published feature list, reviews and owner guides. Rows marked "confirm" still need
to be checked on a stock Thor.

## The table

### Screens and display

| id | Feature | Stock | Ours | Test on a Thor | State |
|---|---|---|---|---|---|
| display.two_panels | Two panels, both Android displays | yes | upstream: device tree `display_id_*.xml`, `display_layout_configuration.xml` | `adb shell dumpsys SurfaceFlinger --display-id` shows 2 lines | upstream |
| display.top_120hz | Top panel at 120 Hz | yes | upstream: overlay peak refresh 120, `game_default_frame_rate_override=120` (odin2thor) | `adb shell dumpsys display \| grep -i refreshRate`, then a 120 fps game in a frame counter | upstream |
| display.touch_both | Touch on both | yes | upstream: IDC `fts_ts` (top) and `fts_ts_secondary` (bottom) | tap each panel; `adb shell getevent -p \| grep -c INPUT_PROP_DIRECT` gives 2 | upstream |
| display.brightness_each | Each panel's brightness on its own | yes (Mode panel) | upstream: the layout file has no `leadDisplayAddress`, so each display keeps its own brightness. ThorMenu sets it through DisplayManager. `hypnos-hwd BACKLIGHT` is off on LineageOS (`hwd.conf` `none`; the nodes are `sysfs_leds`, closed to a core domain) | change the bottom panel's brightness from ThorMenu; the top panel must not change | ThorMenu |
| display.bottom_off | Bottom panel off (AYN key long press), and back | yes | upstream device states 0 `DUAL_SCREEN`, 1 `TOP_SCREEN_ONLY`, 2 `BOTTOM_SCREEN_ONLY` (odin2thor `device_state_configuration.xml`). ThorMenu requests the state | `adb shell cmd device_state state 1`: bottom goes dark; `adb shell cmd device_state state 0`: back. Then from ThorMenu | ThorMenu |
| (new) display.top_off | Top panel off (bottom only) | yes | the same, state 2 | `adb shell cmd device_state state 2` | ThorMenu |
| (new) display.touch_off | A panel's touch off (pocket, cover) without turning it off | Screen Launch / Mode panel (confirm) | `hypnos-hwd TOUCH top\|bottom off` grabs the digitiser's evdev node (EVIOCGRAB), so Android gets no touches from it | `adb shell hypnos-hwc TOUCH bottom off`, then tap the bottom panel (nothing); `TOUCH bottom on`, tap (works); `adb shell getevent` shows no events from `fts_ts_secondary` while it is off | done |
| display.video_out | USB-C DisplayPort out | yes, 4K60 | upstream kernel DP alt mode. Agent 8: the display stays disabled until SystemUI's prompt is accepted, unless `persist.sys.display.enable_on_connect.external=true` (honoured on userdebug/eng only; LineageOS release builds are userdebug). home-boot.mk sets it with `HYPNOS_DOCK_HOME=true` | plug a USB-C to HDMI adapter and a TV; `adb shell dumpsys display \| grep -i external` | upstream + home-boot |
| add.dock | Dock mode: the game on the TV, panels dark | yes (confirm stock's exact behaviour) | device state 3 `DOCKED` and its layout (below, "Dock") | below | ThorMenu |
| display.lid_sleep | Lid closes: sleep | yes | upstream `config_lidControlsSleep` (odin2thor overlay) | close the lid: the screen goes off; `adb shell dumpsys power \| grep mWakefulness` gives Asleep | upstream |
| (new) display.screen_launch | "Screen Launch": an app opens on top, bottom or auto | yes | Android launches on the display the request came from. ThorMenu or the launcher can force a display with `ActivityOptions.setLaunchDisplayId`. Per-display focus is upstream (odin2thor overlay) | launch from each panel's launcher | launcher |
| add.dc_dimming | DC dimming (flicker at low brightness) | no (confirm) | gap: use Android's "Extra dim" (Settings > Accessibility; reduces the panel's white point instead of PWM duty). A true DC-dimming mode needs the panel driver. Not implemented | Settings > Accessibility > Extra dim at the lowest brightness: a phone camera at 1/1000 s shows no banding | gap |
| (new) display.oled_care | OLED screen protection (pixel shift / wash) | yes (confirm) | gap: Android's burn-in protection is `config_enableBurnInProtection` (AOD only). Not implemented | none | gap |
| (new) display.density | Stock density (369 dpi top) | yes | upstream device default, unchanged | `adb shell wm density` | upstream |

### Controller

| id | Feature | Stock | Ours | Test on a Thor | State |
|---|---|---|---|---|---|
| input.pad | The built-in pad is a gamepad | yes | upstream: moorechip driver, "Xbox Wireless Controller" 045e:028e v1234; hardware/ayn `Vendor_045e_Product_028e_Version_1234.kl` | `adb shell getevent -p` lists BTN_SOUTH | upstream |
| input.sticks | Hall sticks, full range | yes | upstream: ABS_X/Y/RX/RY ±32767 (flat 500, fuzz 250 in the driver) | a gamepad tester, corners | upstream |
| input.triggers_analog | Hall L2/R2 analog | yes | upstream: ABS_Z/RZ 0-255 in analog or both mode | half press shows about 128 | upstream |
| input.trigger_mode | L2/R2 Analog / Digital / Both, digital threshold | yes | `hypnos-hwd PAD TRIGGERS both\|analog\|digital`, `PAD THRESHOLD quarter\|half\|three_quarters\|full\|0-255` (driver `triggers`, `digital_trigger_threshold`; AynParts' values 63/127/189/230). Kept and written again at start | `adb shell hypnos-hwc PAD TRIGGERS digital`; `getevent` shows BTN_TL2/TR2 and no ABS_Z; reboot; `hypnos-hwc PAD` still shows `triggers=digital` | done |
| input.layout_swap | Xbox / Nintendo layout, kept after reboot | yes ("Style") | `PAD LAYOUT xbox\|nintendo` (the driver's `layout`), kept in `hwd.state.parity` and written at every start. A software A/B X/Y swap is also available as remap `abxy=1` | set nintendo, reboot, press the right face button in a tester: it is A | done |
| input.stick_calibration | Stick calibration | yes (wizard) | upstream AynParts' wizard writes `calibration`. `PAD CALIBRATION <20 values>` keeps it and puts it back at start | run AynParts' wizard, then `hypnos-hwc PAD CALIBRATION $(adb shell cat /sys/class/moorechip-joystick/joystick/calibration)`; reboot | done (the wizard is AynParts') |
| add.deadzones | Dead zones and sensitivity | partly (confirm) | `PAD REMAP SET deadzone=8 outer=92 curve=100`: radial dead zone, outer radius (full scale reached on the diagonals of the not-quite-round gate), response curve | a tester: tiny movements read 0; the diagonals reach full | done (remap layer) |
| (new) input.axis_invert | Axis inversion | no | `PAD REMAP SET invert=ly,ry` | the tester | done (remap layer) |
| (new) input.dpad_swap | D-pad / left stick swap | no | `PAD REMAP SET dpad=swap\|to_stick\|from_stick` | the tester | done (remap layer) |
| add.remap | Any button to any button, kept | partly (BACK mapping) | `PAD REMAP SET remap=158:304,...` (Linux key codes; to 0 drops). Kept | remap BACK (158) to A (304): BACK presses read as A | done (remap layer) |
| (new) input.m1m2 | Back buttons L4/R4 (M1/M2) to a function | yes | `PAD M1\|M2 <function>` on the driver's `m0_function`/`m1_function` (only where the device tree defines them; `CAPS` shows `pad_m1`) | `hypnos-hwc PAD M1 screenshot`, press M1: a screenshot | done (nodes unverified) |
| (new) input.ban_on_use | "Ban on use": buttons, triggers or sticks ignored | yes | `PAD IGNORE none\|all\|buttons\|triggers\|sticks\|triggers_sticks\|<hex>` (the driver's `ignore_mask`) | `PAD IGNORE sticks`: the sticks send nothing; `PAD IGNORE none` | done |
| (new) input.home_guard | "Prevent accidental Home press" | yes | `PAD REMAP SET home_guard=300`: the pad's Home goes through only after a 300 ms hold | brush Home in a game: nothing; hold: Home | done (remap layer) |
| add.mouse_mode | Mouse emulation on a combination | no | `PAD REMAP SET mouse=1 mouse_combo=314,318`: Select + R3 toggles; right stick moves a pointer, R1 left click, L1 right click (a uinput "Hypnos Pad Mouse") | the combination, then move the pointer on the home screen | done (remap layer) |
| input.home_key | The pad's Home goes Home | yes | upstream .kl `102 HOME` | press in a game | upstream |
| input.ayn_key | AYN key: short press opens the panel, long press turns the bottom screen off | yes | `hypnos-hwd` reports `EVENT home tap/hold` (KEY_F24 on gpio-keys); ThorMenu opens on tap. Long press: ThorMenu requests `TOP_SCREEN_ONLY` | press; hold | ThorMenu |
| input.gyro | Gyroscope | yes | upstream sensor HAL | `adb shell dumpsys sensorservice \| grep -i gyro` | upstream |
| input.rumble | Rumble | yes | upstream: the system vibrator. The built-in pad has no force feedback (kernel/ayn common-modules `moorechip-joystick.c` at lineage-24.0 `1a6f0aa` registers no EV_FF), so the remap layer doesn't touch rumble. For a pad that has force feedback, the remap layer's uinput pad offers the same effects and passes uploads, erases and plays to it (padff.c; tests/padff-test.c) | a rumble test in a game with and without `PAD REMAP`; `adb shell dumpsys vibrator_manager` | upstream |
| (new) input.follow_touch | Input goes to the panel last touched | yes | upstream: per-display focus (odin2thor overlay) | touch the bottom panel, press A | upstream |
| input.bt_controller | Bluetooth controllers | yes | upstream | pair one | upstream |

The remap layer runs only when `PAD REMAP` holds something that changes the input. It grabs the built-in pad and
sends through a uinput pad named "Hypnos Pad". That pad keeps the same ids (045e:028e v1234), so Android picks the
same key layout and games see the same controller. Unverified on a Thor:

- whether the grabbed original still shows in Android's input device list. It sends nothing while grabbed. If games
  list two pads, ThorMenu can disable the original through InputManager.
- the SELinux rule for `/dev/uinput` (`uhid_device`), asked of agent 10.

**One writer: hypnos-hwd and AynParts.** hardware/ayn's AynParts (lineage-24.0 `3f7b4c7`, packages/AynParts) writes
the same pad nodes and the stick LEDs, from three places:

- its settings pages: `NodeListPreference` keys `gamepad_layout`, `gamepad_trigger_mode`,
  `gamepad_digital_trigger_threshold`, `gamepad_mappable_0` and `_1`, `gamepad_ignore_mask` (res/xml/ayn_panel.xml)
- its calibration wizard (`CalibrationPersistence.save`)
- its `BootCompletedReceiver`, at `LOCKED_BOOT_COMPLETED`

The receiver writes back what AynParts keeps in its own preferences. It is a directBootAware, device-protected,
system-uid app, so they live in
`/data/user_de/0/org.lineageos.settings.ayn/shared_prefs/org.lineageos.settings.ayn_preferences.xml`. They hold each
key and a `<key>:node` path, plus `joystick_calibration` and the RGB settings. A `<key>:node` is only written once its
page has been opened.

That restore races hypnos-hwd's start. hypnos-hwd resolves it and stays the one writer:

- **Pad nodes.** hypnos-hwd watches them with inotify. When another writer changes a setting hypnos-hwd keeps
  (layout, triggers, threshold, M1, M2, ignore mask), hypnos-hwd writes its own value back at once.
- **Calibration.** A new, valid calibration (AynParts' wizard is the tool for it) is taken in and kept instead.
- **Settings hypnos-hwd never set** are left alone.
- **Fallback.** sysfs inotify on a Thor is unverified. As a fallback, and for AynParts' RGB restore, hypnos-hwd also
  checks the pad and re-applies its lights at `reassert_ms` after start (hwd.conf; 10, 30, 60 and 120 s).

ThorMenu is where the owner changes these settings. AynParts' pages still open, but a change there to a setting
hypnos-hwd keeps is undone. Removing AynParts from the product, or hiding its pad and RGB pages, would avoid that
confusion; its calibration wizard is worth keeping. Host tests cover all of this: another writer's layout and
threshold put back, a wizard calibration kept, a malformed one ignored, and the lights restored.

### Performance, fan, lights

| id | Feature | Stock | Ours | Test on a Thor | State |
|---|---|---|---|---|---|
| menu.performance / add.perf_profiles | Performance Standard / Medium / High | yes | `PERF SET` profiles per docs/gaming-lineage/perf.md: walt kept, limits, floors and top-app `uclamp.min` only; never under the vendor floors 556800/537600/748800 kHz. Re-applied after the vendor post-boot script | `hypnos-hwc PERF SET performance`, then `adb shell cat /sys/devices/system/cpu/cpufreq/policy7/{scaling_governor,scaling_min_freq}`: walt and hispeed_freq | done |
| menu.fan | Fan Quiet / Smart / Sports | yes | `FAN MODE` stock/quiet/moderate/aggressive/max; stock's names `smart` (= quiet) and `sports` (= max). The trips method (moves the trip points bound to the pwm-fan cooling device; thor-features' fanctl method, Apache-2.0) | `hypnos-hwc FAN MODE sports; hypnos-hwc FAN TRIPS` | done |
| (new) fan.curve | Smart fan curve editor (temperature to speed points) | yes | `FAN CURVE 40:0,55:30,70:60,85:100`: mode `custom`. On AYN's kernel each zone's k-th of n fan trips moves to where the curve reaches k/n. Never later than at boot, never under 40 °C; usb-therm as in quiet. Stock's CPU/GPU "reference" choice: both zones' trips follow the same curve | set a steep curve, run a load, `hypnos-hwc FAN` (state rises sooner) | done |
| lights.sticks | Stick RGB | yes | `LEDS` modes off/battery/system/color, levels, breathe | `hypnos-hwc LEDS COLOR ff0000` | done |
| (new) lights.screen_sync | Lights follow the screen (colour and brightness) | ambient LED (confirm) | `LEDS MODE screen` + `LEDS SCREEN <rrggbb>`, sent by the launcher or ThorMenu from a downscaled frame; `LEDS FOLLOW <0-255>` scales the lights by the screen brightness the caller sends | play a video; the sticks change colour | done; sender: launcher |

### Power

| id | Feature | Stock | Ours | Test on a Thor | State |
|---|---|---|---|---|---|
| power.charge_options | Charging limit | yes | upstream LineageOS Health "Charging control" (qcs8550-common common.mk: `charging_control_charging_path` = `/sys/class/qcom-battery/charging_enabled`) | Settings > Battery > Charging control, limit 80 %: charging stops at 80 | upstream |
| (new) power.bypass | "Charge Separation" / direct power supply | yes | `BYPASS ON`: `charging_enabled` 0, so the charger runs the handheld and the battery is not charged (qti_battery_charger.c: there is no input-suspend node). Under 15 %, or while the level cannot be read, it charges again until 20 %. Kept. **Conflicts with Charging control (same node): use one** | charger in, `hypnos-hwc BYPASS ON`; `adb shell dumpsys battery` shows AC powered, status Not charging; level steady over 30 min of play | done |
| power.battery | Battery level, stats | yes | upstream BatteryManager, Settings battery usage | `adb shell dumpsys battery` | upstream |
| power.sleep_resume | Sleep / wake | yes | upstream; `SUSPEND`/`RESUME` from the launcher turn the lights off | power button | upstream |
| (new) power.zram | Virtual RAM (swap) | yes | upstream vendor script: zram 50 % of RAM capped at 4 GB at boot_completed; perf.mk sets lz4 | `adb shell cat /proc/swaps` | upstream |

### Connectivity, storage, system

| id | Feature | Stock | Ours | Test on a Thor | State |
|---|---|---|---|---|---|
| net.wifi | Wi-Fi 7 | yes | upstream qcacld "kiwi" | connect | upstream |
| (new) net.wifi_6ghz | 6 GHz band | yes | **owner**: TheMuppets lineage-24.0 lacks `vendor/firmware/kiwi/amss20.bin` (not in `proprietary_vendor_ayn_qcs8550-common` or `_odin2thor` at HEAD), so the driver falls back to the modem's board file (sha256 `429fc931…`), which has no 6 GHz. `parity.mk` installs the stock blob if the owner puts it at `vendor/hypnos-private/firmware/kiwi/amss20.bin` (sha256 `a4ea7e02c6d5273183776323aec917665cf10205f41bb94aa15e5713341da4ff`, the file thor-features' kiwi module documents). The blob is AYN's and is not redistributed | `adb shell sha256sum /vendor/firmware/kiwi/amss20.bin`; scan shows 6 GHz networks; `adb shell iw dev wlan0 link` freq 5955+ | owner |
| net.bluetooth | Bluetooth 5.3 | yes | upstream | pair headphones | upstream |
| audio.speakers / audio.headphones / audio.mic | Audio, 3.5 mm | yes | upstream | play, plug in, record | upstream |
| storage.sdcard | microSD, exFAT | yes | upstream vold + exfatprogs 1.4.5. **gap**: vold's fsck for an untrusted card times out after 45 s (`kUntrustedFsckSleepTime`, system/vold Utils.h), and a large exFAT card can take longer, so it shows as unmountable. Fix: `android/patches/system_vold/0001-vold-exfat-fsck-timeout.patch` gives exFAT's check 180 s (fs/Exfat.cpp only; vfat keeps 45 s; applies cleanly to lineage-24.0 `11d8982f`, not built). Apply: `cd system/vold && git am <HypnOS>/android/patches/system_vold/0001-vold-exfat-fsck-timeout.patch`. Unverified: which cards need it, and that nothing above vold times out sooner | a 512 GB+ exFAT card full of games: it mounts; `adb logcat -s vold` shows "Check OK" | patch (unbuilt) |
| usb.mtp / usb.host | MTP, USB host | yes | upstream | | upstream |
| apps.updates | OTA | yes (Thor OTA) | the HypnOS OTA route (docs/THOR-LINEAGE-PARITY.md) | | as that doc |
| menu.screenshot | Screenshot (button, M1/M2) | yes | upstream .kl `99 SYSRQ` = screenshot; `PAD M1 screenshot` | | upstream |
| (new) apps.screen_record | Screen recording | yes | upstream SystemUI's recorder tile | | upstream |
| apps.play_store | Google services registration | yes | per edition (bench row) | | as bench |
| (new) apps.auto_launch | App auto-launch at boot | yes | gap: not ported (the launcher is HOME) | | gap |

## Screens

Panels off, both panels' brightness and dock mode belong to the framework, not hypnos-hwd. The backlight nodes are
`sysfs_leds`, which AOSP's neverallow keeps from a core domain (android/system/sepolicy/README.md).

- ThorMenu uses DeviceStateManager to request state 1 (top only), 2 (bottom only), 0 (both) or 3 (docked). This needs
  `CONTROL_DEVICE_STATE`; ThorMenu is platform-signed. `adb shell cmd device_state state N` does the same for testing,
  and `cmd device_state print-states` lists the states.
- Brightness per display: DisplayManager's `setBrightness(displayId, float)` (a hidden API; ThorMenu is
  platform-signed).
- `TOUCH` in hypnos-hwd turns a digitiser off without turning its panel off.

## Dock

The final design follows agent 8's findings (docs/gaming-lineage/home-boot.md, "Dock"):

- A layout can name a display only by an address that includes the monitor's EDID, so it cannot make an arbitrary TV
  the default display.
- The external display stays disabled until accepted, unless `persist.sys.display.enable_on_connect.external=true`.
- Once enabled, it is extended, and the launcher's SECONDARY_HOME appears on it.
- The Home key is ignored on external displays.

**What ships.**

1. Device state `3 DOCKED`. Its layout keeps the top panel as the default display and turns the bottom panel off; the
   TV is extended beside it. The files are `android/product/gaming/thor-parity/device_state_configuration.xml` and
   `display_layout_configuration.xml` (states 0-2 copied unchanged from odin2thor).
2. They cannot replace the device tree's `/vendor` files. hypnos.mk is inherited after `device/ayn/odin2thor/device.mk`,
   and `build/make/core/Makefile` keeps the first PRODUCT_COPY_FILES entry for each destination and ignores later ones
   (`unique_product_copy_files_destinations`, `product_copy_files_ignored`, lines 137-156 at lineage-24.0).
3. So they install to `/system_ext/etc/hypnos/`, and `hypnos-parity.rc` copies them `on post-fs-data` to:
   - `/data/system/devicestate/device_state_configuration.xml`
   - `/data/system/displayconfig/display_layout_configuration.xml`
4. The framework reads the `/data` copies before `/vendor`. Read at frameworks/base lineage-24.0 `a50a09ec`:
   - `services/core/java/com/android/server/policy/DeviceStateProviderImpl.java`: lines 104-106 (the paths); lines
     166-167, where `create()` calls `getConfigurationFile()`; lines 818-833, which check `/data/system/devicestate/`
     first and then `/vendor/etc/devicestate/`.
   - `services/core/java/com/android/server/display/DeviceStateToLayoutMap.java`: lines 65-69 (the paths), line 78 (the
     constructor calls `getConfigFile()`) and lines 90-97 (`/data/system/displayconfig/` first, then `/vendor`).
     LogicalDisplayMapper constructs it (line 245).
   - **Both are read once, when system_server starts.** So the files must be in place before then. `post-fs-data`
     runs before `zygote-start`, and init.rc makes `/data/system` in `post-fs-data`. A change to the files takes
     effect at the next boot.
   - The files are copied every boot, so an OTA's new version replaces the old one. Keep states 0-2 identical to the
     device tree's after each sync.
5. SELinux: init writes `system_data_file` under `/data/system`. That rule is asked of agent 10; not checked on a
   device.

The state carries `PROPERTY_LAPTOP_HARDWARE_CONFIGURATION_DOCKED`. Stock LineageOS does not parse that property:
`addPropertyByString` has no case for it, so it logs "Parsed unknown flag" and ignores it. That is harmless.

**Optional patch:** `android/patches/frameworks_base/0001-devicestate-docked-state-from-xml.patch` (two hunks; checked
to apply cleanly to `a50a09ec`).

- It parses the property, so LogicalDisplayMapper's own docked handling applies.
  `createLayoutWithDefaultSecondaryDisplayLocked` makes the enabled external display the default display, using the
  address of the display actually connected, and turns the internal panel off. The patch also turns off every other
  internal panel (the Thor has two).
- It only works with the aconfig flag `com.android.server.display.feature.flags.change_default_display_lid_closed`
  on. Its default at lineage-24.0 is unverified. Check it with `adb shell aflags list | grep lid_closed`.
- After undocking, the framework drops state 3's layout until reboot (`prepareForTransitionOutOfDockedStateLocked`).
  So with the patch, a second DOCKED without a TV falls back to the default layout and the device sleeps.
- Apply it with `cd frameworks/base && git am <HypnOS>/android/patches/frameworks_base/0001-devicestate-docked-state-from-xml.patch`,
  or `patch -p1 <` the same file. Not built.

Without the patch, the shipped design is the "top logically on" design below.

**What ThorMenu (agent 4) must do.**

1. Offer Dock when `DeviceStateManager.getSupportedDeviceStates()` contains a state named `DOCKED` and an external
   display is connected and enabled (`DisplayManager.getDisplays()`, type EXTERNAL).
2. Request state 3 with `DeviceStateManager.requestState(new DeviceStateRequest.Builder(3).build(), ...)`. Keep the
   request while docked: an override ends when its requester's process dies. Request the previous state when the
   display goes away or the user leaves Dock.
3. Dark top panel:
   - Set the top display's brightness to its minimum.
   - Show a full-screen black activity on it (OLED black pixels are off).
   - Run `hypnos-hwc TOUCH top off` so stray touches do nothing.
   - Undo all three on leaving Dock.
4. Start the launcher's SECONDARY_HOME on the external display with `ActivityOptions.setLaunchDisplayId(extId)`. The
   Home key does nothing there, so map the AYN key's `EVENT home tap` in Dock to bringing that activity to the front.
5. Launch games onto the TV with `setLaunchDisplayId(extId)`.

**What the launcher (agent 6) must do.**

1. Run as SECONDARY_HOME on the external display, with its own Home button there.
2. Launch games on the display it is on: an ActivityOptions launch display id set to its own display.
3. For stick-light sync, sample the screen and send `LEDS SCREEN <rrggbb>` a few times a second while mode `screen`
   is on. Send `LEDS FOLLOW <0-255>` when brightness changes.

**Product:** `persist.sys.display.enable_on_connect.external=true` (agent 8's home-boot.mk, `HYPNOS_DOCK_HOME=true`).
It is honoured on userdebug/eng only; LineageOS release builds are userdebug.

**Test on a Thor:**

```
adb shell cmd device_state print-states        # DOCKED (3) listed
# plug in a TV; accept the prompt or set the property above
adb shell cmd device_state state 3             # bottom off, top on, TV extended
adb shell dumpsys display | grep -E 'mDisplayId|state'
adb shell cmd device_state state 0             # back
```

## SELinux needs (relayed to agent 10)

- `hypnos_hwd`: `uhid_device:chr_file rw_file_perms`, for `/dev/uinput` (the remap layer).
- `input_device`: read and `ioctl` for EVIOCGRAB (TOUCH, the remap layer). `r_file_perms` includes ioctl. Check
  that no allowxperm narrows it.
- `init`: create and write `system_data_file` in `/data/system/{devicestate,displayconfig}`.
- The pad nodes (`vendor_sysfs_joystick_type`), `/sys/class/qcom-battery` (`vendor_sysfs_battery_supply`) and the LEDs
  are already in the README's table.
- `hypnos-hwd.rc` drops every capability (an empty `capabilities` line). It runs as root, groups `system input uhid`, and an `on boot` block chowns the
  nodes it writes. Validator: see the report.

## Appendix: rows for parity.tsv (agent 7's file)

These use parity.tsv's format. Send them to agent 7 to add:

```
display.top_off	parity	display	The top panel can be turned off (bottom only) and back on	both	cmd device_state print-states	contains:BOTTOM_SCREEN_ONLY	cmd device_state state 2, then 0
display.touch_off	addition	display	A panel's touch can be turned off without turning the panel off	both	hypnos-hwc CAPS	contains:touch_bottom	hypnos-hwc TOUCH bottom off; tap; TOUCH bottom on
display.dock_state	addition	display	A DOCKED device state exists for dock mode	adb	cmd device_state print-states	contains:DOCKED	then add.dock by hand
display.screen_launch	parity	display	Apps open on the panel chosen (Screen Launch)	manual			confirm stock's Auto/Top/Bottom
display.oled_care	parity	display	OLED screen protection	manual			confirm on stock; gap in ours
input.m1m2	parity	input	Back buttons L4/R4 (M1/M2) take a function	both	hypnos-hwc CAPS	contains:pad_m1	hypnos-hwc PAD M1 screenshot, press M1
input.ban_on_use	parity	input	Buttons, triggers or sticks can be ignored (Ban on use)	both	hypnos-hwc PAD	contains:ignore=	hypnos-hwc PAD IGNORE sticks; the sticks send nothing
input.home_guard	parity	input	Accidental Home presses ignored (Home needs a hold)	manual			hypnos-hwc PAD REMAP SET home_guard=300
input.axis_invert	addition	input	Stick axes can be inverted	manual			hypnos-hwc PAD REMAP SET invert=ly
input.dpad_swap	addition	input	D-pad and left stick can be swapped	manual			hypnos-hwc PAD REMAP SET dpad=swap
input.follow_touch	parity	input	Pad input goes to the panel last touched	manual
fan.curve	parity	fan	Custom fan curve (temperature to speed points)	both	hypnos-hwc FAN	contains:curve=	hypnos-hwc FAN CURVE 40:0,55:30,70:60,85:100
lights.screen_sync	addition	lights	Stick lights follow the screen's colour and brightness	manual			needs the launcher sending LEDS SCREEN
power.bypass	parity	power	Charge separation: the charger runs the handheld, the battery is not charged	both	hypnos-hwc BYPASS	regex:^OK (on|off)	charger in, BYPASS ON, dumpsys battery: Not charging
power.zram	parity	power	Virtual RAM (zram swap)	adb	cat /proc/swaps	contains:zram
net.wifi_6ghz	parity	network	6 GHz Wi-Fi networks are found	both	sha256sum /vendor/firmware/kiwi/amss20.bin	contains:a4ea7e02c6d5273183776323aec917665cf10205f41bb94aa15e5713341da4ff	then scan for a 6 GHz network
storage.exfat_large	parity	storage	A large exFAT card (512 GB+) mounts	manual			vold's 45 s fsck timeout
apps.screen_record	parity	apps	Screen recording	manual
apps.auto_launch	parity	apps	An app can be set to start at boot	manual			gap in ours
```
