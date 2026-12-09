# HypnosLauncher: the gaming ROM's own launcher

`android/launcher`, package `org.hypnos.launcher`. HOME on the top screen (`.HomeActivity`, display 0, 1920x1080),
SECONDARY_HOME on the bottom screen (`.BottomActivity`, display 1, 1240x1080) and on a TV when one is plugged in.
Plain Java views drawn in the style of Android 17 (Material 3 Expressive). There is no native code and there are no
libraries. It is built from source by Soong (`android/launcher/Android.bp`), and the same sources build with Gradle
for a sideloaded copy.

**State: compiled and tested on a PC, never built in a LineageOS tree, never run on a Thor or any Android device.**
The checks that were made are listed under "Verified" below.

## Switch

`HYPNOS_LAUNCHER` in `lineage_hypnos_thor.mk` (`?= hypnos`, the default) picks it. `android/product/gaming/launcher.mk`
installs `HypnosLauncher`, its privapp xml and `HypnosLauncherFrameworksOverlay`, and compiles it with `speed`.
`HYPNOS_LAUNCHER=cocoon` installs Cocoon instead (`cocoon.md`); then nothing of HypnosLauncher is built.
`perf.mk`'s speed-compiled app list follows the same switch. The product needs nothing more than that one line.

## Look

Both screens are dark by default and take their colors from the system's dynamic palettes
(`android.R.color.system_*_dark`, API 34 and later: the wallpaper's or the theme's seed). `Tokens.java` maps them to the
Material 3 roles: primary, on-primary, primary/secondary/tertiary containers, surface and the five surface-container
levels, on-surface, on-surface-variant, outline. On a PC, or with no palette, a fixed fallback is used: the HypnOS
violet scheme (`branding/hypnos/make-palette.py`). On the device the default wallpaper gives the same violet
(`android/product/gaming/branding.mk`).

- Shapes: 28dp containers and sheets, full pills for buttons, tabs, chips of the bar and the search field, 8dp
  chips and system badges. Tiles are 16dp and grow to 24dp when focused.
- Type: one scale (display, headline, title, label, body) in the system font. See "Visual design" below.
- Motion: Material 3 Expressive, as Compose Material 3 implements it, the same as the boot animation and the Thor
  menu. See "Motion" below.
- Focus: the focused thing is much bigger than its neighbours, with a 3dp primary ring, a 3dp gap and a soft glow
  in the primary color. It is the same for gamepad and touch (a tap moves it, then opens). A touch (a tap or a
  swipe) hides the ring until the next key, on both screens; a reload of the lists under it (a game's play time
  recorded, a task list polled) does not bring it back.
- System glyphs and colors (`Systems.java`): each system has a short code ("GBA"), one of twelve small glyphs drawn
  as paths (handheld, disc, cube, dual screen, console, arcade, computer and the tabs' own) and one of six pastel
  accents (`Tokens.ACCENTS`). They mark its tab, its badge in the hero and its tiles without art.

### Top screen (HomeActivity, `TopView`): the spotlight carousel

The focused game's picture is the whole scene. Over it, from the top:

- The bar: the HypnOS mark, then a strip of tabs between L1 and R1 badges, and at the right the short date
  ("Sun, Dec 6", in the locale's order, quieter than the clock), the clock, Wi-Fi, the battery and the player's
  avatar: the first letter of the player's name in a ring (`player = <name>` in the card's `settings.conf`, else
  the device user's name from Android's Multiple users, read once on a thread, unless it is still the system's
  stand-in "Owner"); with no name, the HypnOS 9-sided cookie as an outline instead of a letter. The tabs are "Jump back in" (the ten games played last),
  "Favourites" (only when there are some), "Recently added" (the ten newest files, for a week after something new
  came: see "Recently added" below), one tab per system that has games, and "Dock" (the pinned apps). The
  shown tab is an open pill with its glyph and name; the others are round, with their glyph alone. L1 and R1 move
  to the tab before and after, and go round at the ends. A long strip scrolls to keep the shown tab in view; a tab
  part past its end fades out. When a tab comes or goes on screen (the first games, a first favourite, an app
  pinned), the strip before fades out and the new one fades in.
- The hero: the system's badge and name, the game's name in the display size (57sp, smaller when long, then two
  lines), a filled pill that says what A does ("Resume" in Jump back in, "Play" in a system's tab, "Open" for an
  app; a tap on it does the same), then chips: the focus's place in the row ("3 / 12"; in a system's row of more
  than two screens its letter too, "M · 140 / 412"), the play time, and a star when it is a favourite.
- The row: the shown tab's games as one row of box art, 112dp tall, the focused one 184dp with the ring and glow. A
  cover keeps its proportion. A game without art is a plate in its system's tone with the system's glyph and the
  game's name on up to two lines. A favourite has a small star on its tile.
- The foot: what the buttons do where the focus is: A Resume / Play / Open, X Details, Y Favourite (or
  Unfavourite), START Options; at the right, SELECT Apps and L1 R1 System, and on a row longer than the screen
  L2 R2 Page, then (a system's row of more than two screens) a D-pad disc with "Letter", each only when the foot
  has room for it between the two sides (`TopView.hints` measures).
- The scene behind: the focused game's screenshot (`media/snap/<name>.png|jpg` beside its file, where `media/box`
  has its cover, else its title screen in `media/title`) over the whole screen, once the focus has rested on it;
  a game without one gets its cover stretched over the scene instead, softer. Scrims at the left, top and foot
  keep the words readable (see "Visual design").
- X on a game opens its page (`TopView.drawPage`, the facts from `GamePage`): the home screen dims under the
  game's screenshot, a panel rises along the foot, and the game's cover flies out of the row to stand out of the
  panel's top at the left. In the panel: the system's badge and name, the game's name (one line of 36sp, or two
  of 24sp), its play time and when it was played last ("Last played 3 days ago", "Never played"), then a row of
  pills: **Play** (or Resume), **Favourite** / Unfavourite (with a star), **Performance · <value>** (Default,
  Power saving, Balanced, High, Max: the per-game profile in hypnos-hwd, below), **Emulator · <name>** (only when
  its system has more than one installed way to start), **Hide**. Left and right move between the pills (the
  chosen one's primary plate glides), A acts, Y marks the favourite from anywhere on the page, B (or X) goes back
  to the row with the focus where it was. A tap on a pill acts; a tap on the picture above the panel goes back.
  Favourites are kept in the preference `favourites` (`<system>/<file>` each).
  - Performance: hypnos-hwd keys a profile by package (`PROFILE GET` / `PROFILE SET <package> perf=<value>
    gpuboost=...`, `docs/gaming-lineage/gaming.md`), so the value belongs to the game's emulator (its launch.conf
    package, with this game's emulator choice) and holds for the other games it starts too; it is the same
    profile the Thor menu's performance row edits while that game plays. "Max" also sets `gpuboost=on`, as the
    menu does; "Default" removes the key (the owner's setting). Asked on a thread when the page opens; without
    an answer from hwd (no daemon) the pill is left out.
  - Emulator: the system's launch.conf entry and its `[<system>.<variant>]` variants whose package is installed
    (`LaunchTable.variants`, named by the app's label); A takes the next one, for this game alone (the preference
    `emu.<system>/<file>`, which `Games.launch` reads before `settings.conf`'s `launch.<system>`).
  - Hide: the game leaves every tab and the bottom screen's search (the preference `hidden`, `<system>/<file>`
    each); the page closes with the cover fading where it was, and the focus is on the next game. The options
    sheet then has "Show hidden games (n)", which shows them all again.
- START opens the options as a sheet at the right: the long date, then "Rescan games" (reads the library again),
  "Game backdrops: On / Off" (the preference `backdrop`), "Show hidden games (n)" while some are hidden, and
  "Android settings". A row is acted on by its words, not its place (`HomeActivity.options`), so a row added to
  the sheet changes no other. B or a tap beside the sheet closes it.
- A start that fails: the hero's chips give way for 5 s to one chip in the error color saying why in a few words
  ("No emulator for Dreamcast", "The game's file is gone", "The emulator can't open it", "Closed as it
  started"), with an alert glyph; where there is a way to set it up (the emulator's page in an installed app
  store, `market://details`), the action pill reads "A Set up" meanwhile and A opens it. Moving the focus takes
  the chip away. The long reason is logged. A game started from the bottom screen's search says it here too.
- The dock's tab: the pinned apps as round icons, the focused one bigger and morphed into the 9-sided cookie. Its
  hero: an APP badge and "Pinned to the dock", the app's name, A Open and its place; at the right, where a game's
  screenshot shows, the focused app's icon on a large expressive shape (soft burst, 4-sided cookie, sunny,
  pentagon by its place) in a quiet tone of the icon's colour. A move morphs the shape into the next app's and
  turns it a little the way the focus went, the icon before going out before the new one grows in.
  Defaults: Settings, Files, the camera (Aperture or Camera2), music, the store and RetroArch, whichever are
  installed, at most six. X or a long press on an app in the bottom screen's Apps grid pins or unpins it.
- With no games at all, a panel says where games go, then the games folder really used ("Games folder: SD
  card/roms" or "Internal storage/roms", from `Core.pickStorage`) and a filled pill "A Rescan" (A or a tap reads
  the library again; the foot says A Rescan); START Options is still there, and the dock's tab if apps are pinned.
- Recently added: the ten newest files (by their time on the card, `Library.newest`), shown as a tab after
  Favourites for a week after something new came: the library read with more games than the last read, or a file
  newer than any before (`GamePage.arrived`; the preferences `addedCount`, `addedTop`, `addedAt`). The first read
  of a library counts as new. Files copied with their old times kept (some copy tools do) and no more games than
  before (one swapped for another) are not seen as new.
- Keys: left and right move along the row (the left stick too, through the framework's joystick-to-D-pad
  translation); held, they go faster: one tile per repeat, two after 8 repeats (about 0.4 s of repeats), four after
  24. While a key is held the row glides flat: every tile at its rest size and none dimmed, the ring at a rest
  tile's size held still at the focus's place as the tiles stream under it; let go, the row glides on to the
  focused tile, which then grows with the ring. L2 and R2 move a screen of tiles (as many as fit at rest) back or on, stopping at the ends. Up and down, in
  a system's row of more than two screens (A to Z, as `Library` sorts it), jump to the first game of the next
  letter, or of this letter and then the one before ("#" groups the names that start with a digit or a sign);
  elsewhere they do nothing (there is one row). L1 and R1 change the tab, A opens, X details, Y favourite, START
  (or Menu) options, SELECT goes to the bottom screen. B closes a sheet; at the root it is not taken, so the
  activity decides. Touch: tap a tile, a tab or the action pill; swipe along the row to move, and above the row to
  change the tab. L2 and R2 come as keys only while the triggers send key events (the pad's trigger mode digital
  or both, `parity.md`); in analog-only mode they send axes alone and do nothing here.

### Bottom screen (BottomActivity, `BottomView`)

- A status row with the HypnOS mark, the time, Wi-Fi and the battery; under it two tab pills with glyphs, Apps and
  Running (with a badge for how many), between L1 and R1 badges. The selected tab is filled.
- Apps: a search pill on top (Y, or a tap, opens the keyboard) and an alphabetical grid of round icons, five per row,
  labels on up to two lines. The focused icon morphs into the 9-sided cookie on a plate, with the ring and glow.
  L2 and R2 move the focus a screenful (the rows the screen holds, two on the Thor) down or up the grid, in the
  same column, stopping at the ends; the foot says "L2 R2 Page" when the grid is longer than the screen and the
  foot has room.
- Touch: a drag moves the grid (or the Running cards) with the finger, past an end only with resistance; let go,
  it goes on at the finger's speed on a critically damped spring to where that speed carries it, stopping at the
  ends without passing them. The ring hides until a key.
- The search is one search for the whole device: "Search games and apps". A query shows the games it matches
  first (at most ten, `BottomView.GAMES_MAX`, as small covers with rounded corners, or their system's plate),
  then the apps; the hidden games are left out. A (or a tap) on a game starts it on the top screen (its loading
  and any error are shown there); the foot says A Play. Only the covers of the games a search shows are decoded.
- Running: the newest task as one large card, "NOW PLAYING" when it is the game started from the launcher (then
  with the game's name, its system's badge and its play time), "LAST OPENED" for anything else: its snapshot
  under a scrim, the title, and a filled "A Resume" pill. Under it "Also running": the other tasks as small cards
  with their snapshot, label and a close X, and a "Close all" pill beside the header. A brings a task back on the
  display it was on; X closes the focused one; START closes all. The list is polled every 3 s, but only while the
  tab is visible. With nothing running, a glyph and two lines say so. A card closed (X, its close button, or gone
  by the next poll) shrinks and fades where it was while the cards after it slide into its place; a task new to
  the list fades and grows in.
- The foot names the buttons: A Open, X Pin to dock, Y Search on Apps (A Play on a game the search found), L2 R2
  Page where the grid is longer than the screen; A Resume, X Close, START Close all on Running; SELECT Games at
  the right; a button is never named twice (on the search pill only A Search, on Close all only A Close all).
  L1/R1 switch the tabs (the focus goes into the tab); left and right on the tabs switch them and stay there.
- On a TV (display aspect above 1.5) BottomActivity shows the top screen's layout instead, with the same options
  sheet (START) and avatar, and the pad's Home pressed again there takes the player back to the game, as on the
  top screen (`BottomActivity.onNewIntent`).

## Visual design

The rules the two views follow. The values are in `Tokens.java`; the drawing is in `Draw.java`.

- Grid: everything sits on 8dp, with 4dp steps inside a component. Side margins are 48dp on the top screen and 24dp
  on the bottom one. Cards in a row are 16dp apart.
- Type ramp (the system font; medium weight where marked): display large 57sp medium for the hero's name (display
  medium 45sp, then display small 36sp when it is too long, then two lines of the headline size); headline small
  24sp medium for the bottom screen's large card; title large 22sp for sheets and empty states; title medium 16sp
  medium for the system's name, the action and the clock; label large 14sp for tabs, chips, hints and names under
  icons; label medium 12sp medium for badges and button names.
- Titles are never cut in the middle of the screen's main line: names on tiles without art and under icons break between words
  onto two lines and only the second line may end in an ellipsis; the hero shows the whole name.
- Color: only the Material 3 roles from the system's dynamic palette. Text is on-surface or on-surface-variant on a
  surface level, or the "on" role of the container it is on. Every pair the views draw is 4.5:1 or more; the
  preview's `contrast` mode checks them in two palettes.
- The scene (top screen): the surface, tinted with `HERO_TINT` of the focused picture's average color (a bright
  picture gets less), then the picture over the whole screen at `SCENE_ALPHA` (55%; a cover standing in for a
  missing screenshot at `SCENE_SOFT_ALPHA`, 40%), then three scrims in the surface color: from the left
  (`SCENE_SCRIM` 84% held over the first 36% of the width, falling to nothing at 86%), from the top (72%, behind
  the bar) and from the foot (88%, behind the row's base and the hints). Text is drawn only where the scrims
  leave it 4.5:1 or more over an all-white picture; `contrast` checks the hero's words, the chips, the bar and the
  foot against that worst case. The tint is worked out once when the focus moves. Nothing reads a bitmap while
  drawing, and there is no blur.
- The screenshot is asked for 140 ms after the focus stops (`BACKDROP_DELAY_MS`; scrolling through a row decodes
  nothing), decoded on the art thread to at most the view's width by 270dp, and crossfaded by an effects spring.
  Off with the preference `backdrop` = false (the options sheet's switch), or `backdrop = off` in the card's
  `settings.conf`; the cover then stands in.
- Tiles that are not focused are dimmed by `TILE_DIM` (30% of the surface over them), so the focused one is the
  brightest thing in the row.
- Focus, visible without color: the focused tile is 1.64 times its neighbours (184dp against 112dp), with a 3dp
  primary ring, a 3dp gap, a glow, corners going from 16dp to 24dp, and the hero and the scene changing to it. On
  the bottom screen's grid a plate also sits behind the focused cell, and the Running cards take the same ring.
- Covers: box art comes in every proportion. A row's tiles take the proportion of its covers (between 0.72 and 1 wide for 1 tall; square in a tab that mixes
  systems). A cover within 15% of its tile's shape is cropped to it; any other is shown whole, centered, on a dark
  tone of its own color.
- Placeholders: a tile without a picture is a plate in a tonal container (primary, secondary or tertiary; a game's
  follows its system, so a row without covers is one color) with its system's glyph on a disc a tone lighter and
  the game's name under it on up to two lines.
- Scrims and edges: white text on a picture sits on a black gradient that reaches 80% at the foot. Content that
  scrolls under something fades into the background with a gradient instead of ending at a hard edge.
- Motion: spatial springs for position, size and corners; effects springs (no overshoot) for color and opacity.

## Motion

One philosophy for everything in the OS that moves (the boot animation, `android/homeboot/bootanimation`, is the
reference): Android 17's Material 3 Expressive motion as Compose Material 3 implements it.

- **Springs only.** Everything that moves is a spring {damping ratio, stiffness} (`Spring.java`), never a duration
  and a curve. Tokens (`Tokens.java`): spatial fast {0.6, 800}, default {0.8, 380}, slow {0.8, 200} for position,
  size, scale, corners and shape, which may overshoot a little; standard spatial {0.9, 1400 / 700 / 300} for calmer
  movement (content rising into place); effects {1.0, 3800 / 1600 / 800} for opacity and color, which never
  overshoot. Text and content fade (effects) and rise (standard spatial); they never hop or bounce. Groups of things
  that each need their own spring released at a different time (a row's tiles at the entrance, the loading
  indicator's morphs) use the closed form of the same spring (`Spring.at`): no object per item.
- **Shape morphing** (`Shapes.java`): Material 3's shapes as outline radii r(theta) on 180 angles, largest radius 1,
  computed once: the 9-sided cookie (the HypnOS mark, `branding/hypnos/make-logo.py`'s `cookie_radius`), soft burst,
  pentagon, pill, sunny, 4-sided cookie, oval, and a circle, with the boot animation's definitions (its `_shapes`).
  Two shapes morph radially, `r = a + (b - a) * p`, with p from a spring, so it may pass 1 and the outline goes a
  little beyond the target and back. A morph refills one Path the caller keeps: nothing is allocated per frame.
  - The loading indicator: from the moment a game or app is chosen until the launcher is hidden (`onStop`), its
    start fails, or 10 s pass, its tile (or dock icon) dims under a scrim and Material 3's loading indicator morphs
    on it in the primary color: soft burst, cookie, pentagon, pill, sunny, 4-sided cookie, oval, a new shape every
    650 ms on the {0.6, 200} spring, a quarter turn per morph, one slow turn every 4666 ms on top. It pops in on a
    spatial spring and fades on an effects one.
  - Focus on small round things: a dock icon and a drawer icon morph from a circle into the 9-sided cookie (turning a
    lobe's width as they do) on the focus's spatial spring, and back when the focus leaves; the focus ring
    follows the same outline.
- **Focus (top screen).** The row is laid out from one spatial spring, the focus's place along it: as it goes from
  one tile to the next, the tile left gives its size to the next one, so the row's length never changes and the
  row scrolls with the same value (the focused tile stays about a third of the way in). The focused tile's own
  size rides a second, bouncier spring (spatial fast), so it pops a little past its size and settles. The ring and
  glow travel with it.
- **Focus (bottom screen).** The ring glides on spatial fast springs; the focused cell or card grows and the one the
  focus left shrinks back on its own spring (no cut).
- **Press.** A (or a tap) squeezes the focused tile or icon to 0.94 on the spatial fast spring, which springs back
  as soon as it is nearly there: one short squeeze, not a bounce animation.
- **The hero and the scene.** A new name fades in (effects) and rises 12dp into place (standard spatial) while the
  one before fades out; the scene's tint and picture crossfade on slow effects springs.
- **Tabs (top screen).** The shown tab's pill opens to its name on a spatial fast spring as the one before closes
  to a circle; the strip scrolls on a spatial spring. The new tab's row fades in and slides in from the side it
  came from; the row before fades out where it was.
- **Sheets (top screen).** The options slide in from the right on a spatial spring over a scrim that fades in; the
  chosen row's highlight glides between rows.
- **The game page (top screen).** The cover flies from its tile in the row to its place on the page on a spatial
  spring (default, `TopView.pageIn`, run over 0 to 100 so it settles on pixels and keeps its small overshoot),
  its corners growing; the dimming, the screenshot and the panel fade in (effects) while the panel rises 24dp
  (standard spatial); the chosen pill's plate glides between pills (spatial fast). B runs it all back: the cover
  lands on the tile, which the row draws again only then. A hidden game's cover fades where it is instead.
- **The error chip.** Fades in and out on an effects spring; the hero's other chips fade back as it goes.
- **Tabs (bottom screen).** The new tab's content fades in and slides 32dp in from its side; the one before fades out
  at twice the rate.
- **Lists that change under the eye (bottom screen).** A search typed, or a Running card closed or new: what stays
  moves from where it was to its new place on one spatial spring (default; `Tile.was` holds where it was), what is
  new fades and grows in from 0.8, and what went is drawn where it was, fading and shrinking to 0.8, on an effects
  spring (no overshoot), at most 40 of them (those in view). A reload that changes nothing (the 3 s poll) moves
  nothing; a list changed while its tab is hidden is not animated.
- **Paging (top screen).** L2, R2 and the letter jump move the focus's place along the row on the same spring as a
  single step: the row sweeps to the new tile, only the tile left and the one reached growing or shrinking. A held
  D-pad glides the row flat (see Keys). A key that comes while the row moves carries its speed into the new target
  (`Spring.retarget`): the motion bends, it never stops for a frame.
- **The entrance** (`Entrance.java`): only at the launcher's first appearance after its process starts (after a
  boot, or a restart), never when coming back Home. At a boot the first window is drawn black under the boot
  animation, which then fades to black over 133 ms; the launcher waits for it to be gone (`service.bootanim.completed`,
  `init.svc.bootanim`, else `sys.boot_completed`, polled every 50 ms for 8 s at most, asking for no frame meanwhile),
  then, each group on its own springs: the scene out of black (slow effects), the hero at 60 ms (fading in,
  its text rising 16dp), the row's tiles from 140 ms one by one (40 ms apart, rising 32dp), the bar and the hints
  last at 420 ms. Settled at 870 ms. The bottom screen does the same: the search,
  the grid row by row and icon by icon, the tabs and status last. It costs only multiplied alphas and offsets (no
  layers): `Draw.fade` scales the opacity of everything drawn.
- **Animator duration scale** (Developer options) is read in `onResume` (`ValueAnimator.getDurationScale()`) and
  divides every spring's time: at 2x everything is twice as slow, at 0 nothing animates (the entrance is skipped and
  the loading indicator stands still).

## Performance

| Rule | How it is met |
|---|---|
| No allocation per frame | `onDraw` uses only fields: cached `Paint`, `Path` and `RectF`. Titles are cut to width once and cached on the `Tile` (`cut`/`cutFor`), as are the hero's lines, a tile's system code, glyph and accent (worked out in `setData`), the hints and a sheet's rows. The clock, battery percentage, place in the row and tab labels are strings built when they change, not when drawn. Springs are plain floats. |
| Nothing drawn at idle | `postInvalidateOnAnimation()` is called only while a spring moves (and while the loading indicator shows, at most 10 s). In the host render the springs settle in 7 to 42 frames, the entrance in 0.87 s, then no frame is asked for. While the entrance waits for the boot animation no frame is asked for either. The clock changes on `TIME_TICK`, once a minute. |
| No work at idle | There is no timer except the Running tab's 3 s poll, and that only while the tab is shown. Status comes from broadcasts and a network callback. |
| Bounded memory | Covers are decoded only for the cards near the view (`TopView.Listener.showing`: two screens' width of the shown row each side of the focus), with `inSampleSize` to the card size, at the focused tile's size (184dp), on one background-priority thread, into a 24 MB `LruCache`; at most 160 cards hold a cover (the least recently near the view lets go first; a cover decoded after its card let go is not given to it), whatever the library's size. A card asked for again while its cover is on the way waits on the same decode (`Art.cover`), so a fast scroll queues no duplicates. Icons are held by agent 3's `Apps` model. A Running card's snapshot is kept at most 320dp wide (`Switcher.Task.thumbnail(maxW)`: the low-resolution snapshot of a top-screen task is half of 1920 pixels, about 2 MB, for a 264dp card). The hero's screenshot is not in that cache: it is decoded in RGB_565 and sampled down to at most the view's width by 270dp (`TopView.BACKDROP_H`), so 1920 x 540 x 2 bytes = 2.1 MB at most on the Thor's top panel; the view holds the one shown and, while they crossfade, the one before (4.1 MB at worst), and recycles the rest. A cover standing in for a missing screenshot is the tile's own bitmap: no second copy. No WebView, no Compose, no AndroidX. |
| Few waits on the main thread | The library, covers, icons and snapshots are made on workers. Back to the game (B, Home, the Thor button), a Running card brought back or closed, the game's end check and the Running list read the task list and move tasks on threads of their own, and take the outcome on the main thread. Starting a game or an app from a card is on one thread of its own too (`Games.starts`: the launch table's entry, the game's file looked at on the card, its running task looked for and brought back, the URI grant, `startActivity`); the card's loading indicator shows from the press, a failure's toast and the indicator's fade come back on the main thread, and what the start decides (the game now played, its clock, GAME START) is set there. While a start is on its way another press is not taken (`Games.starting`). The player's name is read once on a thread. |
| Fast start | It is compiled with `speed` (`PRODUCT_DEXPREOPT_SPEED_APPS`) and not shrunk (a few dozen classes). |

Target: idle PSS at most 150 MB for both panels together. **Not measured** (no device). On a device:
`adb shell dumpsys meminfo org.hypnos.launcher` after a minute at the home screen. Check for idle frames with
`adb shell dumpsys gfxinfo org.hypnos.launcher reset`, wait 10 s, run it again: the frame count should not move.

## Why the native core was dropped

The first version of this launcher was BananaOS's Buildroot menu (`ui/`, C++) built with the NDK, driven over JNI,
and drawn by its own software renderer into two surfaces. It compiled, but it was dropped when the owner asked for a
launcher "heavily inspired by the look of Android 17":

- The look. That menu draws its own fixed theme. Android 17's look is the system's: dynamic color, its type, its
  shapes and motion. Drawing those natively would mean redoing what the platform already provides in Java.
- Cost. A software renderer copies whole screens into `ANativeWindow`s. Android's views draw with the GPU through
  hwui, and draw nothing when nothing changes.
- The build. Soong would have to build `ui/` with its dependencies (FreeType, image decoders) for Android, and a
  prebuilt `.so` would have to be updated by hand. Plain Java builds from source with nothing extra.
- Safety. A crash in native code takes down HOME on both screens with no Java stack.

What was kept of it: the launch table format (`android/system/launch.conf`, its expansion rules ported to
`LaunchTable.java` with the same tests), the systems list (`buildroot/board/thor/systems.conf`), the card layout
(`settings.conf`, `playstats.tsv`, `media/box`) and the hypnos-hwd protocol. `ui/` itself is untouched.

## How a game starts

`Library` reads the systems list and the card's roms folders (depth 2 unless a system is flat; `media`, `images`,
`videos` and `manuals` are skipped), on a worker thread, together with the card's `settings.conf`. Each folder's
`media/box` is listed once, not looked up per game and extension, and covers match whatever the case of their names,
as the card's FAT does (`Library.names`, host-tested). The storage is picked again (and everything read again) when a
volume is mounted or removed, since the persistent launcher often starts before the card is mounted, and when
all-files access is granted after the first start. Games copied while the launcher runs (over USB, with a file
manager) are found when Home comes to the front again, and every 5 s while it shows no games: `Core.rescan` compares
the times of the folders the last read listed and of their `media/box` (two stats a folder, `Library.stamp`,
host-tested) and reads the library again only if one changed (a game or a cover). After a game only the play stats are
read again (`Core.played`, `Library.withStats`: the same games with new counters), unless a folder changed.
`LaunchTable` finds the system's entry (with a variant, if `settings.conf` sets one) and expands `%ROM%`, `%CORE%`,
`%ROMTEXT%` and `%ROMKEY:k%` (these two read no more than the file's first 64 KB). `Games.launch` builds the intent (its URI grants and flags), on a thread of its own (`Games.starts`; the outcome is taken on the main thread), and starts it with
`ActivityOptions.setLaunchDisplayId` on the panel it was picked from. If the same game is still running it is resumed
instead. It then sends `GAME START <system> <perf>` (the system's `perf` from systems.conf, else `balanced`) to
hypnos-hwd and records the play in `playstats.tsv` (the play time, measured on the monotonic clock, is added when the
launcher comes back, and again for each stretch after the game is brought back with B, Home or its card, or past the
launcher from ThorMenu's switcher, seen as Home leaves the top screen with the game's task visible:
`Games.launcherLeft`; `PlayClock`, host-tested). The file is rewritten through a temporary that is synced to the card
before it replaces the old one, so a battery pulled mid-write never leaves it empty. When the launcher comes back and
the game's task is gone (closed from the Thor menu, quit from the emulator, killed), `Games.endCheck` sends `GAME
END`, so the clock profile returns to the menu's instead of staying at the game's (hwd keeps it across reboots).
The records and the GAME lines go out one at a time, in order, on one thread, so a game's `GAME END` never lands
after the next game's `GAME START`. Docked, the TV's games screen (`BottomActivity` on the TV) does all of this when
it comes back or goes out of view, since the top panel's Home stays hidden under the dark panel then; before, a game
played on the TV had no play time recorded and no `GAME END`. Unverified on device. The table is read from the APK's assets, then `/vendor/etc` and `/system_ext/etc` if present,
then `banana/launch.conf` on the card, with later entries winning.

A start that fails says why on the hero (the error chip above; a toast only where no screen says it, an app from
the bottom screen's drawer): no emulator set up for the system, the game's file gone (the library is read
again), the emulator not installed ("Set up": its store page), or installed without a screen that takes the
game (`Games.chip` and `Games.setup` carry the short words and the way). A game whose task is gone when the
launcher comes back within 5 s of the start (`Games.earlyExitCheck`: a refused ROM, a missing BIOS, a crash) is
reported as closed as it started, since the emulator may have said nothing. Unverified on device.

## Dock duties (`parity.md`)

- SECONDARY_HOME on the bottom screen and on an external display: `HypnosLauncherFrameworksOverlay` sets
  `config_secondaryHomePackage` to this package and `config_useSystemProvidedLauncherForSecondary` to true. It is
  installed only with HypnosLauncher (its `required`), so in Cocoon mode only Cocoon's overlay exists.
  `config_recentsComponentName` is not set: recents stay with the system.
- Games are launched on the display they were picked on.
- Stick lights: on focus change, `LEDS SCREEN <rrggbb>` with the focused card's average art color, at most every
  250 ms (a quicker move is sent when the 250 ms are up, so the lights end on the focused card; one thread
  sends them and keeps only the newest request). It follows the launcher's picture, not a game's. `LEDS FOLLOW` is
  ThorMenu's, since the launcher never changes brightness.
- The buttons: the pad's Home key is Android's HOME (the launcher comes forward; pressed again at Home, or docked at the TV's games screen, back to the
  game). B at Home's root goes back to the running game too, and does nothing without one (`Keys.back`, on the release
  of a press whose down no view took; on the bottom screen once its search is closed; the game comes back on the
  display it is on, so a TV's game stays on the TV). The Thor button (the AYN key, `KEY_F24`; hwd's `EVENT home`) is
  ThorMenu's: with ThorMenu installed the launcher neither takes the key nor subscribes to hwd, so one tap never both
  opens the menu and brings the launcher over the game. Only without ThorMenu does `ThorButton` act on it (a tap: the
  launcher, or back to the game); the pad's mode button does the same while the launcher has the focus. A press
  whose release hwd never sent (the daemon restarted mid-press) or that Android cancelled (the focus gone mid-press)
  is forgotten without a tap, so the next press still taps. A hold and
  APP_SWITCH are ThorMenu's. Unverified on device.
- `SUSPEND`/`RESUME` for the lights: **not done**. They are not sent by the launcher.

No SELinux change is needed: it runs as `platform_app` and talks to hypnos-hwd through the socket that
ThorMenu already uses (agent 5's policy).

## Permissions

The manifest asks for `MANAGE_EXTERNAL_STORAGE` (the card's roms; asked for at the first start),
`READ_EXTERNAL_STORAGE` (up to API 32), `QUERY_ALL_PACKAGES`, `REAL_GET_TASKS`, `START_TASKS_FROM_RECENTS`,
`REORDER_TASKS`, `REMOVE_TASKS`, `READ_FRAME_BUFFER` (task snapshots), `START_ACTIVITIES_FROM_BACKGROUND`,
`ACCESS_NETWORK_STATE` and `ACCESS_WIFI_STATE`. The platform certificate grants the signature ones. The privileged
ones are allowed in `privapp-permissions-org.hypnos.launcher.xml`. `NETWORK_SETTINGS` and
`CONTROL_DISPLAY_BRIGHTNESS` were removed, because the launcher changes neither.

The window gestures add `SYSTEM_ALERT_WINDOW`, `INTERNAL_SYSTEM_WINDOW`, `MONITOR_INPUT` and `MANAGE_ACTIVITY_TASKS`.
All four are signature-level, so they need no privapp entry. The first run adds `org.hypnos.permission.FIRSTRUN`
(declared by `HypnosFirstRun`, `signature|privileged`: the platform signature grants it). Why each one is needed, and its fallback, is in
gestures.md, "APIs and permissions".

## Not done or not checked

- Never built in a LineageOS 24 tree. The Soong module was checked by reading against Soong's sources (`assets` with
  a filegroup `path`, the manifest genrule, `runtime_resource_overlay`), not by running Soong.
- Never run. The hidden APIs reached by reflection (`ActivityTaskManager.startActivityFromRecents`, `removeTask`,
  task snapshots) may have moved in Android 17. They fail soft: the Running tab falls back to the label and icon.
- PSS, frame times and the start time have not been measured.
- Play time is followed from the launcher's side only: a stretch begins when the game starts or is brought back (by
  the launcher, or past it, seen when Home leaves the top screen) and ends when Home comes back (docked: the TV's
  games screen, for both). Time spent in another app opened over the game (Settings from the Thor menu) counts as
  play until Home comes back. Never checked against a device's own task events.
- The first run (`FirstRunActivity`, `firstrun.md`) is written and tested on a PC; it has not run on a device.
- The screenshots below are not from a device. See the next section.
- The spotlight look has not been seen on a Thor: the scrims' gradients on the real panels (banding), the sizes at
  arm's length and on a TV, and frame times with a full-screen picture and three full-width gradient passes are
  all unmeasured.
- The player's name comes from the device user (Android's Multiple users), whose name a fresh install leaves as
  "Owner", so most players see the HypnOS glyph until they name the user or set `player` in `settings.conf`;
  there is no place in the launcher to type it. `UserManager.getUserName` for the calling user needs no permission
  on recent Android; not checked on a device. A system's row is still one long row: L2/R2 page it and up and down
  jump a letter, but there is no game search on the top screen. The options sheet has three rows; HypnOS's other
  options are still elsewhere. Analog-only triggers send no L2/R2 keys.
- The motion has been seen only in the host film. On a device: whether the boot animation's system properties are
  readable from `platform_app` (if not, the entrance waits for `sys.boot_completed`, or 8 s), that the entrance
  follows the boot animation's fade without a gap or overlap, the cost of a 180-point Path per morphing shape, and
  whether `onStop` comes soon enough after a game starts to end the loading indicator.
- The scene's picture has not run on a device: how long a decode takes from the card, the memory figures above
  (they are arithmetic, not a measurement), and the cost of drawing it scaled over the whole screen each frame
  something moves.

## Screenshots

`launcher-design-*.png` are made on a PC by `android/launcher/tests/preview.sh` with `PREVIEW_OUT` set. The
launcher's real `TopView` and `BottomView` (their `onDraw`, key handling and springs) are compiled against small
Java2D stand-ins for `android.graphics`, `android.view` and a few more (`tests/preview/shim`, never packaged), and a
driver (`tests/preview/org/hypnos/launcher/Preview.java`) presses keys and saves frames at the panels' sizes,
density 2. The palettes are the fallback (no wallpaper colors) and one made-up blue "system palette" read through
`Tokens.from`. The games and apps are made up and their pictures are generated. The font is Roboto from the PC, for
the renders only. Android's own text rendering and antialiasing differ: these are previews, not device screenshots.

With `PREVIEW_MEDIA=<dir>` the script renders a second set (`-media`) whose games come from a folder of your own
(`<dir>/<System>/<Title>.png` covers, `<Title>.snap.png` screenshots for the scene and the running cards), to see the launcher with
a real collection. Such a folder, and anything rendered from it, stays outside the repository.

With `PREVIEW_FILM=<dir>` it renders the motion as a film: about 22 s at 60 fps as numbered PNGs of both screens
composed as the Thor is held (the top screen above the bottom one at their real sizes, a 24 px dark hinge between),
and a `screens.txt` with the sizes, positions, frame count and the entrance's first frame. The script: 12 frames of
black (the boot animation's end), the entrance, a rest, moves right and left along "Jump back in", R1 through the
tabs and along a system's row, a game's details opened and closed, another tab paged with R2 twice and L2 once,
L1 back; the bottom screen's grid, a search typed (the grid narrows, the apps that stay moving) and cleared, its
Running tab, a card closed (the next one sliding into its place) and the list back, then Apps again; then a game
chosen (the press and the loading indicator). Only frames the views ask
for are drawn, as on a device. It uses `PREVIEW_MEDIA`'s games when set. No video is made by the script, and the
frames stay outside the repository.

The same script runs four checks without rendering: the views driven with the pad (`checks`: the tab strip and
its order, L1 and R1 with their wrap, left and right with their ends, the focused tile's size against its
neighbours', the hint bar's words in each place, details, favourites, options, a 313-game row paged with L2 and R2,
a held D-pad's speed-up and the letter jump, the avatar's letter or glyph, a swipe hiding the ring through a
reload until a key, the bottom screen's tabs, large card and close actions, a search and a closed card moving and
settling, a poll that changes nothing moving nothing, and that everything settles); `onDraw` allocates 0 bytes per
frame while the springs move and asks for no frame once they settle; the contrast of every text and surface pair
is 4.5:1 or more; and the focus check: when the lists change under it (a reload reorders the games played last or
adds their row, a task comes forward or is closed, an app is uninstalled) the focus stays on its game, app or task,
every key and the dock's handle work with no games at all, and a tap opens an app while a long press pins it.
Each script builds into a folder of its own (`mktemp -d`), removed when it ends, so runs can go side by side.

## Verified

- `android/launcher/tests/preview.sh`: 221 checks of the views driven with the pad pass (among them the game page's
  pills, values, Hide and B back to the focus, the cover's flight from the tile's size past its place and back,
  the error chip's 5 s and Set up, the empty panel's Rescan by key and by tap, Recently added, the bottom screen's
  L2 and R2 and its search finding games first); both views allocate 0 bytes per frame
  (2200 frames of the top view, 880 more with the game page and the error chip, 200 of the empty panel, 1560 of
  the bottom one) with their springs moving (counted under `-Xint`; a control run with an
  allocating text measure shows the count is not blind), ask for no frame while the entrance waits or once
  settled, and pass the contrast check (the lowest pairs: a chip on the scene 4.73:1, the playing card's title 5.25:1). The measured frames include the
  entrance, scene pictures arriving and crossfading, focus moves along the row, tab changes, the details and
  options sheets, a favourite marked, the dock's and drawer's circle-to-cookie morph, the bottom screen's tab
  crossfade, presses (the squeeze), the loading indicator morphing and fading out, L2 and R2, a held D-pad and the
  letter jump sweeping the row, a search narrowing the grid and widening it again, and a Running card closed and
  coming back; the game page opening and closing, its pills and values changing, the error chip coming and going,
  the Rescan pill pressed, the Apps grid paged with L2 and R2, and a search showing games' covers. The new pairs
  (the page's panel, the error chip's ink on the error color, the folder line) are 8.33:1 or more.
- `android/launcher/tests/run.sh`: the launch-table checks ported from the C++ tests, library fixtures (the backdrop's `media/snap`, `media/title` and none among them), and the real
  `launch.conf` against the real `systems.conf` (55 systems). Then agent 3's model tests (`tests/java/run.sh`), then,
  if `ANDROID_JAR` is set, all sources compiled against `android.jar` (platform 37.2). All pass.
- The manifest was linked with aapt2 37. The overlay's names were checked against `android` with
  `tools/gaming-lineage/overlay-compile.sh`.
- `tools/gaming-lineage/validate/run.sh` (see `reports/launcher.md`).
