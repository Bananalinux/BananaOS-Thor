# The first run

Roadmap R8 (`structure.md`). Five pages the launcher shows once, after Home is up: language, Wi-Fi, time zone, games
storage, "You're set". There is still no setup wizard in the image and the device is still provisioned from the first
boot (`home-boot.md`, "First run: no wizard"): these pages are an ordinary activity of the launcher, not a step of the
boot.

Code: `android/launcher/src/main/java/org/hypnos/launcher/FirstRun.java` (the pages as a state machine, plain Java),
`FirstRunView.java` (the drawing), `FirstRunActivity.java` (the real settings), and the helper that changes them,
`android/homeboot/firstrun` (`HypnosFirstRun`; its interface is in `home-boot.md`, "The first run's helper").

## When it runs

- **After Home.** `HomeActivity.onResume` calls `FirstRunActivity.offer(this)`, the only line in the launcher's shared
  files. 1.5 s later, once per start of the launcher's process, it starts `FirstRunActivity` in a task of its own
  (`org.hypnos.launcher.firstrun`, not in Recents). Home, the bottom screen and the Thor menu are all running under
  it. Nothing in the boot waits for it, and anything it throws is caught and logged: what is left is Home.
- **Once.** The launcher keeps `done` in its device-protected preferences (`firstrun`), set when the last page is
  left by any of its ways out (also when every page was skipped). It also tells the helper (`finish`).
- **Not for ever.** Each start counts as an offer (`offers`). Pressing Home during the pages closes them without
  finishing; they are offered again at the launcher's next start. After three offers without a finish
  (`FirstRun.MAX_OFFERS`) they are not offered again: pages that fail every time must not come back at every boot.
- **The build switch.** `HYPNOS_FIRSTRUN` (`android/product/gaming/home-boot.mk`), now `true` by default, adds
  `HypnosFirstRun`. `offer()` looks for the helper's provider: an image built with `HYPNOS_FIRSTRUN=false` has no
  first run at all.
- To see it again on a device: `adb shell am start -n org.hypnos.launcher/.FirstRunActivity` as root, or clear the
  launcher's `firstrun` preferences file and restart the launcher.

## The pages

One layout for all five, on the top screen (the pad's keys go there): at the left the HypnOS mark, the step, the
title and two or three lines on what the page is for, over a large shape that morphs into another with each page
(Material's loading shapes, held still); at the right the page's rows in a container; at the foot the pad's hints and
the Skip button.

| Page | Rows | What A does | Real API |
|---|---|---|---|
| Language | the languages the build ships, each under its own name, the current one ticked and focused | sets the system language and goes on | helper `locales`, `setLocale` (`LocalePicker.updateLocales`, `CHANGE_CONFIGURATION`) |
| Wi-Fi | a switch; the networks in reach, strongest first, with "Open" or "Password"; "Other network" | the switch turns Wi-Fi on or off; an open network is joined directly; a network with a password, and "Other network", open the system's Wi-Fi panel (`Settings.Panel.ACTION_WIFI`, else `ACTION_WIFI_SETTINGS`); the joined network goes on | helper `wifiState`, `setWifiEnabled`, `wifiScan`, `wifiConnect` (`WifiManager`, `NETWORK_SETTINGS`); polled every 1.5 s while the page is in front, a scan every third poll |
| Time zone | "Set the time from the network" (a switch); the places of the world west to east, as "Berlin · GMT+1", the current one ticked and focused | sets the zone and goes on | ICU's canonical location zones; helper `setTimeZone` (`AlarmManager.setTimeZone`), `setAutoTime` |
| Games storage | by what the card is: none; a card with a `roms` folder (ready); a card without one ("Use SD card for games"); a card that can't be read ("Erase and format"); checking or formatting | makes `roms/` on the card (the launcher then reads its games there: `Core.storageChanged`); erases a card only after a second A on the row, which then reads "Press A again to erase it"; "Keep games on the internal storage" always goes on | helper `card`, `formatCard` (`StorageManager.getDisks`, `partitionPublic`); polled every 1.5 s |
| You're set | "Show the button guide" (only if something answers its intent), "Start playing" | ends the first run; the first also opens the guide | below |

A password is not typed in these pages: a Wi-Fi password needs a keyboard and the system's own panel has one, the
network list and the error states for it. That is the one place the pages hand over to a system screen. The pages
stay under the panel and go on polling when it closes.

Without an answer from the helper (it is there but a call fails) the pages still work: the card is read with the
public `StorageManager`, and language, Wi-Fi and time zone become one row each that opens Settings' own screen.

The words are English only, as the rest of the launcher: choosing a language changes the system and every app with
translations, not these pages.

### Rules (tested: `tests/java/FirstRunTest.java`, 112 checks)

- Every page has **Skip** (Y, Start, or the button at the foot): the next page, nothing changed. It reads "Next" once
  the page's own thing is done (connected; the games folder exists) and "Finish" on the last page.
- **B** goes back a page. On the first page it does nothing. On the last page it goes back; it does not end.
- **A** does what the focused row says. A dimmed row does nothing, a row that is working (joining a network) does
  nothing more. A join that fails (the helper refuses it, or it is not joined within 20 s) stops working on its row,
  which reads "Couldn't connect" with an error mark; A on it tries again.
- Erasing a card asks on the row itself; B, moving off the row or leaving the page takes the question back. The focus
  starts on the safe row, never on Erase.
- The end is reached once, whatever the path, and nothing acts after it.
- Up and down move a row, L1 and R1 (L2, R2) a screenful. A held button acts once; only the d-pad repeats.
- Touch: a tap on a row, on Skip, on the "B Back" hint; a drag scrolls the rows and picks nothing.

### Motion and cost

Springs only (the launcher's `Tokens`): the focus pill follows the focus and squeezes on A, the rows scroll, a page's
words and rows slide in from the side they come from, the step's pill widens, the shape morphs, the whole thing fades
in from black. Frames are asked for only while one of them moves, or a row shows the loading indicator. `onDraw`
allocates nothing: text is cut and wrapped when the model changes. The activity's worker thread ends with it; after
the first run nothing of it stays in memory but the classes.

## The guide

The last page links to the button guide (R5): the Thor menu's HypnOS settings answers it with its Help page
(`HubActivity`, an intent filter for the action below). The contract:

- The launcher sends `startActivity(new Intent("org.hypnos.action.BUTTON_GUIDE").putExtra("org.hypnos.extra.FROM",
  "firstrun").addFlags(FLAG_ACTIVITY_NEW_TASK))` (`FirstRunActivity.ACTION_GUIDE`, `EXTRA_FROM`), implicit, right
  after the first run has ended.
- Whoever shows the guide declares an **exported** activity with `<action
  android:name="org.hypnos.action.BUTTON_GUIDE"/>` and `<category android:name="android.intent.category.DEFAULT"/>`.
  ThorMenu's activities are not exported today; this one must be.
- Until something answers (`PackageManager.resolveActivity`), the row "Show the button guide" is not shown and the
  last page has "Start playing" only. Nothing else changes when the guide arrives.

## Tests and pictures

`sh android/launcher/tests/firstrun-test.sh` (found by the validator's host tests): the state machine (112 checks);
the view driven with the pad and by touch (32 checks); `onDraw` 0 bytes per frame over 566 frames of every page and
motion, with a control run; 14 text and surface pairs at 4.5:1 or more in two palettes; with `ANDROID_JAR`, the whole
app compiled against the SDK. `PREVIEW_OUT=<dir>` renders each page and state (`firstrun-r3-*.png`), `PREVIEW_FILM=<dir>`
the pages walked through at 60 fps. Host renders of the real `onDraw` with made-up networks and a made-up card; not
device screenshots.

## Not checked on a device

Everything here was compiled against the public SDK and run on a PC; none of it has run on a Thor.

- `HypnosFirstRun`'s hidden-API calls (`LocalePicker`, `StorageManager.getDisks`/`partitionPublic`,
  `WifiManager.connect`) are as read in lineage-24.0, compiled against stand-ins, never executed.
- That the launcher's platform signature is granted `org.hypnos.permission.FIRSTRUN` (declared by the helper,
  `signature|privileged`), and that `ContentResolver.call` reaches it at first boot before the user's storage unlocks
  (both are on /system_ext; the helper's preferences are device-protected).
- `Settings.Panel.ACTION_WIFI` opening over an activity on the top screen, and where its keyboard appears on two
  screens.
- The 1.5 s after Home's first resume against the boot animation's end: if the pages start under the last frames of
  the animation, only their fade-in is missed.
- A card's `description` and `size` as vold reports them for the Thor's slot.
