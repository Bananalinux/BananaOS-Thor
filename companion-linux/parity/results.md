# Parity results (upstream 2b52b0eaa9c6, 2026-12-02)

Both sides run every test class in a JVM of its own: upstream's tests share static state (art roots, caches, settings) and,
in a shared JVM, a class sees what an earlier one left behind. Which classes share a JVM is the build's choice, so in shared
runs the two sides differed in ways that had nothing to do with the port: one class's made-up map art behind another
class's loading screen, for example. Port: `gradle :companion:appTest -PforkEvery=1`. Reference: upstream's
`:app:testModernDebugUnitTest` with `forkEvery = 1` (`README.md` has the command).

## Outcomes (logic)

| suite | tests | pass | fail | skipped | same outcome as Android's run |
|---|---|---|---|---|---|
| `gradle :companion:test` (upstream's plain-JVM suite, dsforever/src/test) | 3973 | 3970 | 0 | 3 | (plain JVM: no Android run) |
| `gradle :companion:appTest` (upstream's Robolectric suite, app/src/test) | 889 | 873 | 13 | 3 | 889 of 889 |

`shim-outcomes.txt` and `ref-outcomes-isolated.txt` hold every test's outcome: they are equal for all 889 (the 13 fail on
Robolectric itself: shots that need the add-on's documents or game art the run doesn't have). The reference has 31 more:
the five classes left out here (`companion/excluded-tests.txt`, Android's launcher park/return lifecycle).
One plain-JVM test measures CPU time (`LoadingMathTest.aFrameStaysCheap`, a few ms a frame): it can fail on a loaded
machine and passes alone.

## Pixels

`report.md` lists every shot both runs write (2871). The guide's bar is no more than 0.5 % of a shot's pixels off by more than
8/255. 532 shots meet it; 991 are within 1 %, 2263 within 2 %; the median shot differs in 1.39 % of its pixels; 10 differ by more
than 4 %.

What is left is text. Glyphs are placed as Android places them (hinted advances measured against Android 14: 99.4-99.9 %
equal per glyph, string widths and font metrics equal) and are the same shapes, but Android's FreeType and Skiko's Skia
smooth glyph edges differently, so the anti-aliased edge pixels of most glyphs differ by more than 8/255. Shots that are
mostly drawing pass; text-heavy ones sit at 1-3 %. Closing that needs Android's own text rasterizer (its FreeType build
and gamma) on Linux.

Known differences that are not text (open):
- `SINGLE_SHOTS_DIR/npc_14b_settings_set_by_one_screen` (16 %) and `npc_14_rooms_sheet` (6 %): Android's Settings page
  ends up scrolled about 70 px further down after the test's `scrollTo`; the shim's ScrollView clamping is Android's, the
  cause is not found yet.
- `SINGLE_SHOTS_DIR/npc_loot_1533_dim` (11 %): not yet looked at.

Fixed on the way (each was a real difference): Robolectric's vsync and animator rules, invalidate as on a hardware
window, Android's own org.json, the Material Button's minimum size and font (the pairing keypad, 25 % -> 2 %), a detached
view's location (the bags tooltips, 16 % -> 2 %), hinted text placement (every text shot).

| shot folder | pass | median differing | worst |
|---|---|---|---|
| MMTURNIN_SHOTS_DIR | 2/2 | 0.12 % | 0.16 % |
| SLIDES_SHOTS_DIR | 19/19 | 0.25 % | 0.36 % |
| RA_SHOTS_DIR | 4/4 | 0.36 % | 0.46 % |
| FORM636_SHOTS_DIR | 8/8 | 0.40 % | 0.46 % |
| PETAUTO_SHOTS_DIR | 15/16 | 0.32 % | 0.63 % |
| LOOT_SHOTS_DIR | 9/10 | 0.13 % | 1.28 % |
| PET_SHOTS_DIR | 8/9 | 0.41 % | 0.51 % |
| IA_SEAM_SHOTS | 7/8 | 0.17 % | 2.76 % |
| ITEMCAST_SHOTS_DIR | 6/7 | 0.30 % | 1.66 % |
| SINGLE_TABS_SHOTS_DIR | 12/14 | 0.34 % | 0.51 % |
| CASTGUARD_SHOTS_DIR | 6/7 | 0.41 % | 0.56 % |
| HOLDTALK_SHOTS_DIR | 16/20 | 0.31 % | 2.26 % |
| TRIGCD_SHOTS_DIR | 4/5 | 0.38 % | 0.61 % |
| MAIL_SHOTS_DIR | 15/19 | 0.32 % | 0.80 % |
| PARTY_SHOTS_DIR | 26/33 | 0.32 % | 0.92 % |
| SWING_SHOTS_DIR | 6/8 | 0.29 % | 0.78 % |
| CASTBAR_SHOTS_DIR | 36/49 | 0.20 % | 1.38 % |
| TRADE_SHOTS_DIR | 31/46 | 0.41 % | 3.16 % |
| CASTBAR_MACRO_SHOTS_DIR | 2/3 | 0.19 % | 0.74 % |
| REGION_SHOTS_DIR | 4/6 | 0.43 % | 0.67 % |
| MAKER_SHOTS_DIR | 21/32 | 0.14 % | 1.13 % |
| VOICE_SHOTS_DIR | 21/32 | 0.42 % | 2.18 % |
| CHAR_POPOUT_SHOTS_DIR | 7/11 | 0.46 % | 0.66 % |
| GROUNDS_SHOTS_DIR | 32/52 | 0.40 % | 1.45 % |
| SINGLE_SHOTS_DIR | 13/22 | 0.45 % | 16.42 % |
| THEME_SHOTS_DIR | 38/65 | 0.36 % | 2.37 % |
| SKY_SHOTS_DIR | 4/7 | 0.34 % | 0.67 % |
| DE_SHOTS_DIR | 5/9 | 0.39 % | 1.37 % |
| DS_MENU_SHOTS | 8/15 | 0.47 % | 2.33 % |
| BADGES_CAST_SHOTS | 18/34 | 0.41 % | 2.72 % |
| ELITE_SHOTS_DIR | 1/2 | 0.64 % | 0.86 % |
| SINGLE_TIDY_SHOTS | 2/4 | 0.94 % | 2.75 % |
| CLOCK_SHOTS_DIR | 12/26 | 0.74 % | 1.38 % |
| ADDONS_SHOTS_DIR | 7/18 | 0.59 % | 0.80 % |
| HOME_GOLDEN_SHOTS | 6/16 | 0.57 % | 0.88 % |
| ROOMTABS_SHOTS_DIR | 6/16 | 0.58 % | 1.31 % |
| EXTRAS_SHOTS_DIR | 15/42 | 1.98 % | 2.60 % |
| RADIAL_CASTBAR_SHOTS | 12/34 | 0.61 % | 1.70 % |
| HOLD_SHOTS_DIR | 21/61 | 0.52 % | 1.17 % |
| RANK_SHOTS_DIR | 3/10 | 0.68 % | 1.37 % |
| MK_SHOTS_DIR | 12/46 | 0.54 % | 3.27 % |
| HMC_SHOTS_DIR | 1/4 | 0.83 % | 0.93 % |
| SINGLE_FADE_SHOTS | 1/4 | 1.54 % | 1.72 % |
| BAGS_SHOTS_DIR | 3/14 | 1.15 % | 2.07 % |
| PARTY_DROP_SHOTS | 4/19 | 0.92 % | 1.48 % |
| SIGNIN_SHOTS_DIR | 6/29 | 0.81 % | 2.08 % |
| AH_SHOTS_DIR | 2/10 | 0.65 % | 0.70 % |
| EQUIP_SHOTS_DIR | 5/28 | 0.92 % | 1.12 % |
| LOADING_SHOTS_DIR | 4/27 | 0.77 % | 1.07 % |
| MACRO_SHOTS_DIR | 3/23 | 0.98 % | 1.61 % |
| PSTAB_SHOTS_DIR | 1/19 | 1.70 % | 2.28 % |
| FIGHT_CASTBAR_SHOTS | 1/26 | 1.36 % | 2.50 % |
| HOME_EDIT_SHOTS | 1/172 | 2.40 % | 3.96 % |
| POWER_SHOTS_DIR | 0/7 | 0.66 % | 0.82 % |
| PAUSE_SHOTS_DIR | 0/10 | 0.67 % | 0.67 % |
| PATCH_SHOTS_DIR | 0/15 | 0.72 % | 0.94 % |
| CHOOSER_SHOTS_DIR | 0/24 | 0.76 % | 1.40 % |
| EMPTY_SLOTS_SHOTS | 0/15 | 0.83 % | 1.11 % |
| MAPS_SHOTS_DIR | 0/6 | 0.84 % | 0.91 % |
| CASTBAR_TAB_SHOTS_DIR | 0/10 | 0.88 % | 1.12 % |
| VSCREEN_SHOTS_DIR | 0/3 | 0.90 % | 0.94 % |
| INDOOR_ROW_SHOTS_DIR | 0/6 | 0.93 % | 0.95 % |
| TALKROWS_SHOTS_DIR | 0/6 | 1.00 % | 1.30 % |
| ADDON_ROW_SHOTS_DIR | 0/10 | 1.03 % | 1.16 % |
| LAYOUT_SHOTS_DIR | 0/19 | 1.08 % | 1.27 % |
| SINGLE_PLAY_SHOTS | 0/10 | 1.08 % | 1.64 % |
| GATHER_SHOTS_DIR | 0/6 | 1.19 % | 1.40 % |
| MAPRARE_SHOTS_DIR | 0/1 | 1.27 % | 1.27 % |
| NOTICE_SHOTS_DIR | 0/21 | 1.30 % | 3.38 % |
| HQC_SHOTS_DIR | 0/7 | 1.36 % | 4.94 % |
| VENDOR_SHOTS_DIR | 0/16 | 1.37 % | 1.60 % |
| ADDON_TILES_SHOTS_DIR | 0/34 | 1.37 % | 3.68 % |
| INDOOR_BUILD_SHOTS_DIR | 0/24 | 1.42 % | 1.69 % |
| SETTINGS_SHOTS_DIR | 0/10 | 1.44 % | 2.04 % |
| ADDONS_IMPORT_SHOTS_DIR | 0/13 | 1.46 % | 1.73 % |
| RESET_SHOTS_DIR | 0/22 | 1.49 % | 1.92 % |
| PERF_SHOTS_DIR | 0/43 | 1.52 % | 2.20 % |
| CHAT_SHOTS_DIR | 0/14 | 1.56 % | 4.08 % |
| MENUS_FIT_SHOTS | 0/906 | 1.64 % | 4.11 % |
| PSMAP_SHOTS_DIR | 0/21 | 1.65 % | 2.37 % |
| SMARTY_FIRE_SHOTS_DIR | 0/5 | 1.67 % | 2.14 % |
| QLIST_SHOTS_DIR | 0/14 | 1.68 % | 1.80 % |
| UIMENUS_SHOTS_DIR | 0/39 | 1.71 % | 2.38 % |
| SWAP_SHOTS_DIR | 0/7 | 1.74 % | 2.19 % |
| BOTTOM_DEBUG_DIR | 0/2 | 1.75 % | 1.77 % |
| PARTY_SIZING_SHOTS | 0/34 | 1.81 % | 2.10 % |
| STREAM_SET_SHOTS | 0/9 | 1.83 % | 2.57 % |
| BREATH_SHOTS | 0/3 | 1.85 % | 1.87 % |
| BOTTOM_SHOTS_DIR | 0/15 | 1.86 % | 2.34 % |
| GENERAL_SHOTS_DIR | 0/33 | 1.93 % | 3.43 % |
| QRW_SHOTS_DIR | 0/5 | 1.94 % | 2.40 % |
| HOME_LAYOUT_SHOTS | 0/46 | 1.95 % | 2.24 % |
| CTL_SHOTS_DIR | 0/43 | 1.96 % | 2.52 % |
| EDIT_TABS_SHOTS | 0/27 | 2.00 % | 2.99 % |
| NOTICE_FLASH_DIR | 0/7 | 2.01 % | 2.56 % |
| WINID_SHOTS_DIR | 0/5 | 2.01 % | 2.06 % |
| PAIRING_SHOTS_DIR | 0/10 | 2.14 % | 2.50 % |
| HOME_TOP_BAR_SHOTS | 0/22 | 2.17 % | 2.65 % |
| QF_SHOTS_DIR | 0/7 | 2.24 % | 2.76 % |
| SPLIT_HUD_SHOTS_DIR | 0/9 | 2.34 % | 3.04 % |
| EDIT_PREVIEW_SHOTS | 0/5 | 2.65 % | 2.84 % |
