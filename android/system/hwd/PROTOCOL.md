# hypnos-hwd's protocol

`hypnos-hwd` owns the AYN Thor's own hardware on Android: the fan, the stick lights, the CPU and GPU clock profiles,
both panels' backlights, the Home (AYN) button and the statistics the quick menu shows. It does what BananaOS's Linux
tools did (`usr/libexec/banana/handheld`, `sysstat`, `usr/bin/banana-perf`, the menu's Home button handling), in one
small native process. The launcher (`android/launcher`) is its client.

## Connecting

- A Unix stream socket, `/dev/socket/hypnos-hwd` (made by init, `hypnos-hwd.rc`). From Java/Kotlin:
  `LocalSocket` with `LocalSocketAddress("hypnos-hwd", LocalSocketAddress.Namespace.RESERVED)`.
- Who may connect is SELinux's decision (`sepolicy/private/hypnos_hwd.te`): `platform_app`, `priv_app`,
  `system_app` and `shell`. The launcher must be a privileged or platform-signed app; an ordinary app is refused.
- Up to 16 clients at once. A client that stops reading is dropped, never waited for.

## Lines

Everything is UTF-8 text, one line per message, `\n` at the end (`\r\n` accepted). Words are separated by spaces;
command words are case-insensitive, values are not (`FAN MODE quiet`).

A request is one line; its reply is exactly one line:

```
OK[ <payload>]
ERR <code>[ <detail>]
```

`<code>` is one of `unknown` (no such command), `badarg` (a value it doesn't take), `unsupported` (this kernel or
this handheld doesn't have it), `failed` (the kernel refused the write), `toolong` (a line over 511 bytes: the
connection is closed), `busy` (17th client: closed). With all 16 taken, a client that has sent nothing for 30 s
and is not subscribed is closed to make room for the new one (the longest idle first): hold a connection open only
to use it, or `SUBSCRIBE` on it.

Replies come in the order requests were sent. Payloads of `GET`-type commands are `key=value` words separated by
spaces; a key the kernel gives no value for is left out (never empty), so a client reads what is there and shows the
rest as unknown.

After `SUBSCRIBE`, the connection also receives event lines at any time, between replies:

```
EVENT <source> <what>
```

A client that both subscribes and sends requests must tell `EVENT` lines from replies by their first word. The
launcher is expected to keep one connection subscribed for events and use another (or the same, with that care) for
requests.

## Commands

| Request | Reply | What it does |
|---|---|---|
| `PING` | `OK pong 1` | the protocol version is the last word (1) |
| `VERSION` | `OK 1` | |
| `CAPS` | `OK <words>` | what this handheld has: `fan`, `fan_trips` or `fan_pwm` (which fan control, below), `leds`, `perf`, `gpuboost`, `backlight_top`, `backlight_bottom`, `temps`, `home`; then the stock-parity ones: `pad` (and `pad_m1`, `pad_m2` where the device tree gives M1/M2), `touch_top`, `touch_bottom`, `bypass`, `remap` |
| `SUBSCRIBE` / `UNSUBSCRIBE` | `OK` | events on this connection, or not |
| `STATS` | `OK cpu=.. cpu_mhz=..` | sysstat's values (below). The first call after start has no `cpu=` (nothing to compare with). Cheap enough once a second |
| `FAN` (or `FAN GET`) | `OK mode=quiet backend=trips pwm=60 pct=23 state=2 max_state=8 trips=32 manual_pct=50 soc_c=47` | the profile, the fan's drive (pwm 0-255, pct 0-100), the cooling device's state, the mean CPU/GPU temperature |
| `FAN MODE <profile>` | `OK` | `stock`, `quiet`, `moderate`, `aggressive`, `max`, `custom` (the curve below; moderate's ladder without one); stock's names `smart` (= `quiet`) and `sports` (= `max`); on `fan_pwm` also `off` and `manual`. Kept across boots. `FAN` shows `curve=` |
| `FAN CURVE <t:p,...>` | `OK` | stock's "Smart" curve editor: 2-8 points `°C:%`, 30-100 °C rising, 0-100 % never falling (`40:0,55:30,70:60,85:100`); at most 127 bytes. Mode becomes `custom`; kept. On `fan_pwm` the daemon follows the curve; on `fan_trips` a zone's k-th of n fan trips goes where the curve reaches k/n (never later than at boot, never under 40 °C; usb-therm as in `quiet`) |
| `FAN SET <0-100>` | `OK` | a fixed speed (`fan_pwm` only: `ERR unsupported` on `fan_trips`). Mode becomes `manual` |
| `FAN TRIPS` | `OK <zone>:<trip>=<now>/<boot> ...` | the trips bound to the fan (`fan_trips`): for a details page and for debugging |
| `LEDS` (or `LEDS GET`) | `OK mode=system color=8a58ea level=140 effect=none system=psx rings=8` | |
| `LEDS MODE <mode>` | `OK` | `off`, `battery` (green; amber while charging; red under 20 %), `system` (the playing system's colour, below), `color`, `screen` (the colour `LEDS SCREEN` last gave) |
| `LEDS SCREEN <rrggbb>` | `OK` | the screen's colour, sampled by the launcher or ThorMenu (for example the average of a downscaled frame, a few times a second); shown in mode `screen` only, never switches the mode; not kept |
| `LEDS FOLLOW <0-255>\|off` | `OK` | the lights' brightness follows the screen's: the screen brightness the caller last sent scales the lights' level (never under 8); `off` stops. The daemon reads no backlight node for this (SELinux keeps them from it): the caller sends the value when brightness changes. Kept (on/off) |
| `LEDS COLOR <c>` | `OK` | `rrggbb` (or `#rrggbb`) or a name: violet yellow red green blue purple pink cyan white amber. Sets mode `color` |
| `LEDS LEVEL <l>` | `OK` | `low` (64), `medium` (140), `high` (255) or 0-255 |
| `LEDS EFFECT <e>` | `OK` | `none` or `breathe` (a 2 s pulse, done by the daemon) |
| `LEDS SYSTEM <id>` | `OK` | the system now playing, by its `systems.conf` id: its maker's colour when mode is `system` (Nintendo red, Sega blue, Sony cyan, NEC purple, arcade pink, the rest HypnOS violet) |
| `PERF` (or `PERF GET`) | `OK profile=balanced gpu_boost=0 policy0=walt:2016/2016 policy3=..` | each cluster's governor and max/top clock in MHz |
| `PERF SET <profile>` | `OK` | `ui`, `powersave`, `balanced`, `steady`, `performance`, `superdrastic` (below). Kept across boots |
| `GPUBOOST` | `OK off available=0` | |
| `GPUBOOST on\|off` | `OK` | the GPU's top clock raised (where the kernel's table has it, else `ERR unsupported`); the clock profile's GPU limits are worked out again over the new range (`powersave` keeps its 70 % cap either way) |
| `BACKLIGHT top\|bottom` | `OK <value> <max>` | a panel's backlight, raw. `ERR unsupported` on LineageOS (hwd.conf `none`, below) |
| `BACKLIGHT top\|bottom <value>` | `OK` | written raw, not kept (below) |
| `GAME START <system> [<profile>]` | `OK` | at a game's start: `LEDS SYSTEM <system>` and `PERF SET <profile>` (the system's `perf` from systems.conf) in one. Where the per-game profile in front (`PROFILE`, below) sets `perf` or `system`, the profile's value stays and the session's is kept for when that game leaves |
| `GAME END` | `OK` | at its end: `PERF SET ui` (likewise kept for after the profiled game, while one is still applied) |
| `PROFILE ...` | | the per-game profiles: `FOREGROUND`, `ACTIVE`, `GET`, `SET`, `CLEAR`, `LIST` (docs/gaming-lineage/gaming.md, "Per-game hardware profiles"); `EVENT profile <pkg> <keys>` / `EVENT profile none` to subscribers |
| `SUSPEND` / `RESUME` | `OK` | the screens went off / on: the lights off (lit, they keep the SoC awake; ROCKNIX does the same), the fan stopped on `fan_pwm` (unless the SoC is at 90 °C or its temperature can't be read); back after |
| `QUIT` | `OK bye` | closes the connection |

### Stock parity (parity.c)

The stock Thor ROM's own settings LineageOS leaves out or leaves to AynParts. hypnos-hwd is the **only writer** of
these nodes: ThorMenu and the launcher go through it. AynParts (hardware/ayn) writes the same nodes from its pages
and restores its own values at boot. hypnos-hwd watches the nodes (inotify) and writes a setting it keeps back as soon
as another writer changes it. A new valid `calibration` (AynParts' wizard) is the exception: it is taken in and kept.
It also re-checks the nodes and re-applies the lights at `reassert_ms` after start (docs/gaming-lineage/parity.md,
"One writer"). Kept in `/data/misc/hypnos/hwd.state.parity` and written again at every start.
Replies: `OK`, `ERR badarg <what>`, `ERR unsupported <what>` (no such node on this kernel), `ERR failed <what>`.

| Request | Reply | What it does |
|---|---|---|
| `PAD` (or `PAD GET`) | `OK layout=xbox triggers=both threshold=127 m1=none m2=none ignore=0 firmware=.. remap=off` | the pad driver's settings as it has them now (moorechip-joystick sysfs); `remap` is `on`, `waiting` (kept, the pad or uinput not there yet) or `off` |
| `PAD LAYOUT xbox\|nintendo` | `OK` | stock's "Style": the driver's own A/B X/Y positions |
| `PAD TRIGGERS both\|analog\|digital` | `OK` | L2/R2 as axes, as buttons, or both |
| `PAD THRESHOLD <0-255>\|quarter\|half\|three_quarters\|full` | `OK` | where a digital trigger fires (AynParts' names: 63, 127, 189, 230) |
| `PAD M1\|M2 <function>` | `OK` | the back buttons (L4/R4): `none home select start back a b x y l1 l2 l3 r1 r2 r3 down up left right c z mode assist app_switch dnd brightness_down brightness_up volume_down volume_up screenshot power` (the driver's function map). `ERR unsupported` where the device tree gives no m0/m1 |
| `PAD IGNORE <mask>` | `OK` | stock's "Ban on use": `none all buttons triggers sticks triggers_sticks` or the driver's hex mask (bits 0-15 buttons, 16-17 triggers, 18-19 sticks) |
| `PAD CALIBRATION <20 ints a:b:...>` | `OK` | the driver's stick calibration, as AynParts' wizard writes it; at most 159 bytes (a longer one, from the wizard too, is not kept) |
| `PAD REMAP` | `OK on\|off active=0\|1 mouse=0\|1 <words>` | the remap layer's settings |
| `PAD REMAP SET <words>` | `OK` or `OK waiting` | merged into the kept words: `deadzone=0-50` (radial, %), `outer=50-100` (radius read as full), `curve=50-300` (exponent x100), `invert=lx,ly,rx,ry`, `dpad=none\|swap\|to_stick\|from_stick`, `abxy=0\|1` (A/B and X/Y swapped in software), `remap=<from>:<to>,...` (Linux key codes; to 0 drops), `home_guard=<ms>` (Home only after a hold: stock's "prevent accidental Home"), `mouse=0\|1`, `mouse_combo=<codes>` (held together: mouse mode on/off), `mouse_speed=<px/s>`. With anything set, the daemon grabs the pad (EVIOCGRAB) and sends through a uinput pad "Hypnos Pad" with the same ids (045e:028e v1234, so the same key layout) and, with `mouse=1`, a "Hypnos Pad Mouse" (right stick moves, R1 left click, L1 right click). Where the real pad has force feedback, "Hypnos Pad" offers the same effects and passes them through (padff.c); AYN's built-in pad has none: the Thor's rumble is the system vibrator. Words that change nothing: the pad is let go |
| `PAD REMAP OFF\|RESET` | `OK` | the layer off, the words cleared |
| `PAD MOUSE [on\|off]` | `OK` | mouse mode now (the combination does the same); `ERR unsupported` unless the layer runs with `mouse=1` |
| `TOUCH` | `OK top=on\|off\|none bottom=..` | each digitiser (`fts_ts` top, `fts_ts_secondary` bottom) |
| `TOUCH top\|bottom on\|off` | `OK` | off: the digitiser's evdev node grabbed, so Android gets no touches from it (a pocketed or covered screen). Not kept: a restart gives touch back |
| `TOUCH RESTORE` | `OK` | both digitisers given back |
| `BYPASS` | `OK on\|off held=0\|1 charging_enabled=1 battery=80 floor=15` | |
| `BYPASS ON\|OFF` | `OK` | stock's "direct power supply": with a charger in, the battery is not charged (`/sys/class/qcom-battery/charging_enabled` 0) and the charger runs the handheld. Under `bypass_floor_pct` (15), or while the level can't be read, the battery charges again until `bypass_resume_pct` (20). Kept. LineageOS's charging control (Settings > Battery > Charging control) writes the same node: use one or the other |

Panels off, dock mode and per-screen brightness are not commands here: the framework does them (device states and
DisplayManager), driven by ThorMenu. docs/gaming-lineage/parity.md, "Screens" and "Dock".

### Events

| Line | When |
|---|---|
| `EVENT home down` | the Home (AYN) button went down |
| `EVENT home tap` | it came up before the hold time (3 s): **the menu over the game, or back into the game** |
| `EVENT home hold` | still down at 3 s: **the quick menu**, sent while the button is held (not at release) |
| `EVENT home release` | it came up after a hold (the quick menu is already up; nothing more to do) |

The daemon only reports; what a tap or a hold does is the launcher's. It never grabs the device, so the focused app
(the game) also receives the key (`KEYCODE_F24`, which no emulator binds by default). If the kernel drops events
(`SYN_DROPPED`), the daemon skips to the next report and reads the button's state there: a release lost in the gap
ends the press (as a tap) instead of turning into a hold. A press belongs to the device it went down on: another
watched device going away, or its own Home being let go, doesn't end it.

The button is `KEY_F24` on `gpio-keys` (`hwd.conf`: `home_keys`, `home_devices`). The pad's own keys are separate:
its `KEY_HOME` (102) is already Android's HOME (hardware/ayn's `Vendor_045e_Product_028e_Version_1234.kl`), which
brings the launcher to the front by itself, and its `BTN_MODE` (316) is `KEYCODE_BUTTON_MODE`, delivered to the game.

### STATS keys

As HypnOS's `sysstat`:

| Key | Meaning |
|---|---|
| `cpu` | percent busy since the last `STATS` call |
| `cpu_mhz` | the fastest core's clock |
| `cpu_c`, `gpu_c` | the hottest CPU zone and GPU zone, °C |
| `gpu` | GPU busy percent (`kgsl-3d0/gpu_busy_percentage`; mainline msm has no such file) |
| `gpu_mhz` | the GPU's clock |
| `mem_used_mb`, `mem_total_mb`, `mem_pct` | memory in use: total less available |
| `power_state` | Charging, Discharging, Full, Not_charging (the kernel's status, spaces as `_`: one word) |
| `battery` | percent |
| `power_mw` | into the battery positive, out of it negative |
| `fan_pct` | the fan's drive, 0-100 |

On LineageOS a key is missing wherever SELinux keeps the daemon from a node whose vendor label isn't granted
(`sepolicy/vendor/hypnos_hwd.te` lists the vendor types granted: kgsl for `gpu`/`gpu_mhz`, the battery supply, the
fan's hwmon; read `adb shell dmesg | grep avc` on a first boot for any label that differs on the device). The
launcher can always take the battery from `BatteryManager` (`BATTERY_PROPERTY_CAPACITY`,
`BATTERY_PROPERTY_CURRENT_NOW` and the sticky `ACTION_BATTERY_CHANGED`'s voltage) and memory from
`ActivityManager.getMemoryInfo()`, which need no permission.

## How each piece works

### Fan: two backends

- **`fan_trips`** (AYN's kernel, which LineageOS uses). The fan is a thermal cooling device (`type` `pwm-fan`,
  `max_state` 8) that the kernel's `step_wise` governor drives from several zones; `pwm1` written by hand is undone
  at the next evaluation. So a profile moves the **trip points bound to the fan**, the way
  [thor-fanctl](https://github.com/Wingdom/thor-features) (Apache-2.0) does, with its safety rules: a CPU/GPU trip
  is only ever lowered from its boot value and never under 40 °C, and `usb-therm`'s first fan trip (43 °C at boot,
  inherited from Qualcomm's reference design: the fan ran at idle while charging) goes to 60 °C within 35-70 °C.
  Every trip is written and read back on each change, which also makes each zone evaluate again (they don't poll).
  The boot values are recorded once per boot (`/data/misc/hypnos/hwd.state.trips`, keyed by the boot id), so a
  restarted daemon doesn't mistake its own moved trips for them. No `off` and no fixed speed: the kernel keeps the
  fan, and every trip stays.

  | Profile | usb-therm | CPU/GPU fan ladder |
  |---|---|---|
  | `stock` | as at boot | as at boot |
  | `quiet` (default) | 60 °C | as at boot |
  | `moderate` | 60 °C | 5 °C sooner |
  | `aggressive` | 60 °C | 10 °C sooner |
  | `max` | 60 °C | 30 °C sooner, floored at 40 °C: runs from 40 °C |

- **`fan_pwm`** (mainline with ROCKNIX's device tree). Nothing maps a zone to the fan, so the daemon runs ROCKNIX's
  SM8550 curve on `pwm1` every 3 s from the mean of the `cpu*` and `gpu*` zones (`handheld`'s `fan_loop`), plus
  `off`, `manual` and `FAN SET`; above 90 °C it goes to full whatever the profile, and so it does when none of
  those zones can be read any more.

### Lights

AYN's kernel names one LED per ring segment, `left:stick:0`-`3` and `right:stick:0`-`3`, and takes
`multi_intensity` as `R G B` and `brightness` 0-255 (LineageOS's `hardware/ayn`: AynParts' `LightUtils`,
`services/charger_rgb`). Mainline with ROCKNIX's device tree names them `rgb:l1`-`rgb:r4`, wired `B G R`. Both are
found by looking; `hwd.conf` overrides.

LineageOS's own **AynParts** (Settings > AYN, `org.lineageos.settings.ayn`) also writes the lights' colour when its
"RGB lighting" is enabled (off by default), and restores it at boot. With both, the last writer wins: the launcher
should be the only place the lights are set (the ROM can remove AynParts, or leave its RGB switch off).

### Clock profiles

docs/gaming-lineage/perf.md is the specification. On AYN's kernel every cluster stays on the vendor's `walt` (its
input boost and the perf HAL are tuned for it; mainline: `schedutil`); only limits and floors move, each the nearest
clock in the cluster's own table at or under the share:

| Profile | policy0 (A510) | policy3 (A715/A710) | policy7 (X3) | GPU | top-app `cpu.uclamp.min` |
|---|---|---|---|---|---|
| `ui`, `balanced` | full range | full range | full range | own governor, full | 0 |
| `powersave` | full range | max ~70 % | max ~60 % | max ~70 % | 0 |
| `steady` | floor 55 % | floor 55 % | floor 55 % | full | 0 |
| `performance` | floor `walt/hispeed_freq` | floor hispeed | floor hispeed | min ~50 % | 10 |
| `superdrastic` | floor hispeed | `performance` governor | `performance` governor | `performance` governor | 20 |

No profile goes under the vendor's floors (`hwd.conf` `cpu_floor_khz`: 556800 / 537600 / 748800 kHz, from Qualcomm's
`init.kernel.post_boot-kalama_default_3_4_1.sh`). That script runs at boot and sets `vendor.post_boot.parsed=1` when
done; `hypnos-hwd.rc` restarts the daemon then, so its profile is the one in force.

On a Qualcomm Android build the vendor power HAL (`vendor.qti.hardware.perf`) also moves these limits for its boosts
(app launch, touch). The daemon's caps are what it sets last; a boost may lift them for its duration.

### Backlights

`panel0-backlight` is the top (6") panel and `panel1-backlight` the bottom (3.92") one on AYN's kernel. On Android the
framework owns brightness (each display's brightness setting, through the display HAL), so `BACKLIGHT ... <value>`
is a raw override that the framework's next change replaces, and it isn't kept. The launcher should set brightness
the Android way (the `Settings.System.SCREEN_BRIGHTNESS` of the default display, and per-display brightness through
`DisplayManager` where the build allows), and use the daemon to read the raw levels or where that way doesn't reach
the bottom panel.

On LineageOS `hwd.conf` sets both to `none`: the backlight nodes are `sysfs_leds`, which SELinux keeps from
hypnos-hwd's core domain (android/system/sepolicy/README.md), and `BACKLIGHT` answers `ERR unsupported`.

### Sleep

Android suspends by itself. A client should send `SUSPEND` on `ACTION_SCREEN_OFF` and `RESUME` on `ACTION_SCREEN_ON`.
**None does yet** (docs/gaming-lineage/launcher.md: not done in the launcher; ThorMenu already has a screen-off
receiver for deep sleep): until one does, the stick lights stay lit and, on `fan_pwm`, the fan follows its curve
while the screens are off.

## Configuration and files

| Path | What |
|---|---|
| `/system_ext/bin/hypnos-hwd` | the daemon |
| `/system_ext/bin/hypnos-hwc` | a command-line client: `adb shell hypnos-hwc STATS`, `hypnos-hwc -e 4` prints 4 events |
| `/system_ext/etc/hypnos/hwd.conf` | node overrides (`hwd.conf` here lists every node, measured or not) |
| `/data/misc/hypnos/hwd.state` | the settings kept across boots |
| `/data/misc/hypnos/hwd.state.trips` | the fan trips' boot values, for this boot |
| `/data/misc/hypnos/hwd.state.parity` | the stock-parity settings (PAD, BYPASS) |
| `/dev/socket/hypnos-hwd` | the socket |
| `adb logcat -s hypnos-hwd` | its log: what it found at start, the Home device it watches, a failed save, a client turned away |

## Testing without a Thor

`sh android/system/hwd/tests/hwd-test.sh` builds the daemon and the client with the host's compiler and runs every
command above against two made-up `/sys` trees (AYN's kernel and mainline) and a pipe standing in for the button's
input device, the stock-parity commands on made-up pad, charger and digitiser nodes, `tests/padmap-test.c` and
`tests/padff-test.c` (the remap transform and its rumble, under ASan and UBSan), and `tests/hwd-fuzz.py` (the line
parser fuzzed against a sanitizer build: every sub-command with every extreme argument, then random lines; then
the files it reads at start, damaged, one set per start). `tests/evshim.c`, preloaded, makes plain files answer
evdev's name and id ioctls (the choice between two pads of the same name, a pad that appears late) and a FIFO answer
EVIOCGKEY (Home held through a gap in the events).
`HYPNOS_SYS`, `HYPNOS_PROC`, `HYPNOS_DEV` and `HYPNOS_HWD_STATE` move the roots, as HypnOS's shell tools' tests do.
