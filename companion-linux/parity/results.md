# Parity results (upstream 2b52b0eaa9c6, 2026-12-02)

## Outcomes (logic)

| suite | tests | pass | fail | skipped |
|---|---|---|---|---|
| `gradle :companion:test` (upstream's plain-JVM suite, dsforever/src/test) | 3973 | 3970 | 0 | 3 |
| `gradle :companion:appTest` (upstream's Robolectric suite, app/src/test, on robolectric-compat) | 889 | 866 | 20 | 3 |

Of the 20 appTest failures, 12 fail in upstream's own Robolectric run too (`ref-outcomes.txt`: tests needing the add-on's
documents or game art the run doesn't have). The other 8 are HomeMapControlsShotsTest's, and they depend on the test order:
alone, HomeMapControlsShotsTest passes; after HomeIndoorMapsTest in one JVM it fails on real Robolectric as well (checked: the
reference build with forkEvery = 0 and the two classes fails theModuleClosingLetsTheSticksAndTheArtGo the same way). Which
of them fail depends on which classes share a test JVM (forkEvery = 10). Every test outcome per test: `shim-outcomes.txt`.
Five Robolectric classes are left out (`companion/excluded-tests.txt`: Android's launcher park/return lifecycle).

## Pixels

`report.md`: every shot both runs write (2801). The guide's bar (no more than 0.5 % of pixels off by more than 8/255) is met
by 484; the median shot differs in 1.44 % of its pixels. What is left is text: glyphs sit where Android puts them (advances
measured against Android, 99.4-99.9 % equal) and are the same shapes, but Android's FreeType and Skiko's Skia smooth glyph
edges differently, so the anti-aliased edge pixels of almost every glyph differ by more than 8/255. The folders whose
shots are mostly drawing pass (the table's top); the text-heavy ones fail by 1-3 %. Not every remaining difference has been
traced to text: the sheets (tools/parity.py writes reference | shim | difference) are where to look next. Closing the text
part needs Android's own text rasterizer (its FreeType build and gamma) on Linux.

| shot folder | pass | median differing |
|---|---|---|
| FORM636_SHOTS_DIR | 8/8 | 0.40 % |
| RA_SHOTS_DIR | 4/4 | 0.36 % |
| SLIDES_SHOTS_DIR | 19/19 | 0.25 % |
| PETAUTO_SHOTS_DIR | 15/16 | 0.32 % |
| IA_SEAM_SHOTS | 7/8 | 0.17 % |
| CASTGUARD_SHOTS_DIR | 6/7 | 0.41 % |
| ITEMCAST_SHOTS_DIR | 6/7 | 0.30 % |
| SINGLE_TABS_SHOTS_DIR | 12/14 | 0.34 % |
| HOLDTALK_SHOTS_DIR | 16/20 | 0.31 % |
| TRIGCD_SHOTS_DIR | 4/5 | 0.38 % |
| PARTY_SHOTS_DIR | 26/33 | 0.32 % |
| SWING_SHOTS_DIR | 6/8 | 0.29 % |
| CASTBAR_SHOTS_DIR | 36/49 | 0.20 % |
| TRADE_SHOTS_DIR | 31/46 | 0.41 % |
| CASTBAR_MACRO_SHOTS_DIR | 2/3 | 0.19 % |
| PET_SHOTS_DIR | 6/9 | 0.41 % |
| REGION_SHOTS_DIR | 4/6 | 0.43 % |
| MAKER_SHOTS_DIR | 21/32 | 0.14 % |
| VOICE_SHOTS_DIR | 21/32 | 0.42 % |
| CHAR_POPOUT_SHOTS_DIR | 7/11 | 0.46 % |
| GROUNDS_SHOTS_DIR | 32/52 | 0.40 % |
| SINGLE_SHOTS_DIR | 13/22 | 0.45 % |
| THEME_SHOTS_DIR | 38/65 | 0.36 % |
| SKY_SHOTS_DIR | 4/7 | 0.34 % |
| DS_MENU_SHOTS | 8/15 | 0.47 % |
| BADGES_CAST_SHOTS | 18/34 | 0.41 % |
| ELITE_SHOTS_DIR | 1/2 | 0.64 % |
| LOOT_SHOTS_DIR | 5/10 | 0.54 % |
| SINGLE_TIDY_SHOTS | 2/4 | 0.94 % |
| CLOCK_SHOTS_DIR | 8/18 | 0.85 % |
| ADDONS_SHOTS_DIR | 7/18 | 0.59 % |
| HOME_GOLDEN_SHOTS | 6/16 | 0.57 % |
| ROOMTABS_SHOTS_DIR | 6/16 | 0.58 % |
| RADIAL_CASTBAR_SHOTS | 12/34 | 0.61 % |
| HOLD_SHOTS_DIR | 21/61 | 0.52 % |
| DE_SHOTS_DIR | 3/9 | 1.31 % |
| RANK_SHOTS_DIR | 3/10 | 0.68 % |
| MK_SHOTS_DIR | 12/46 | 0.55 % |
| SINGLE_FADE_SHOTS | 1/4 | 1.54 % |
| PARTY_DROP_SHOTS | 4/19 | 0.92 % |
| SIGNIN_SHOTS_DIR | 6/29 | 0.81 % |
| AH_SHOTS_DIR | 2/10 | 0.65 % |
| EQUIP_SHOTS_DIR | 5/28 | 0.92 % |
| MAIL_SHOTS_DIR | 3/19 | 4.06 % |
| LOADING_SHOTS_DIR | 3/27 | 63.58 % |
| BAGS_SHOTS_DIR | 1/14 | 13.42 % |
| PSTAB_SHOTS_DIR | 1/19 | 1.70 % |
| FIGHT_CASTBAR_SHOTS | 1/26 | 1.36 % |
| HOME_EDIT_SHOTS | 1/172 | 2.40 % |
| ADDONS_IMPORT_SHOTS_DIR | 0/13 | 1.46 % |
| ADDON_ROW_SHOTS_DIR | 0/10 | 1.03 % |
| ADDON_TILES_SHOTS_DIR | 0/34 | 1.37 % |
| BOTTOM_DEBUG_DIR | 0/2 | 1.75 % |
| BOTTOM_SHOTS_DIR | 0/15 | 1.86 % |
| BREATH_SHOTS | 0/3 | 1.85 % |
| CASTBAR_TAB_SHOTS_DIR | 0/10 | 0.88 % |
| CHAT_SHOTS_DIR | 0/14 | 1.60 % |
| CHOOSER_SHOTS_DIR | 0/24 | 1.00 % |
| CTL_SHOTS_DIR | 0/43 | 2.17 % |
| EDIT_PREVIEW_SHOTS | 0/5 | 2.65 % |
| EDIT_TABS_SHOTS | 0/27 | 2.00 % |
| EMPTY_SLOTS_SHOTS | 0/15 | 0.83 % |
| GATHER_SHOTS_DIR | 0/6 | 1.19 % |
| GENERAL_SHOTS_DIR | 0/33 | 2.12 % |
| HMC_SHOTS_DIR | 0/2 | 0.92 % |
| HOME_LAYOUT_SHOTS | 0/46 | 1.95 % |
| HOME_TOP_BAR_SHOTS | 0/22 | 2.17 % |
| HQC_SHOTS_DIR | 0/7 | 1.36 % |
| INDOOR_BUILD_SHOTS_DIR | 0/24 | 1.42 % |
| INDOOR_ROW_SHOTS_DIR | 0/6 | 0.93 % |
| LAYOUT_SHOTS_DIR | 0/19 | 1.08 % |
| MACRO_SHOTS_DIR | 0/23 | 1.12 % |
| MAPRARE_SHOTS_DIR | 0/1 | 1.27 % |
| MAPS_SHOTS_DIR | 0/6 | 0.84 % |
| MENUS_FIT_SHOTS | 0/906 | 1.64 % |
| NOTICE_FLASH_DIR | 0/7 | 2.01 % |
| NOTICE_SHOTS_DIR | 0/21 | 1.30 % |
| PAIRING_SHOTS_DIR | 0/10 | 24.14 % |
| PARTY_SIZING_SHOTS | 0/34 | 1.82 % |
| PATCH_SHOTS_DIR | 0/15 | 0.72 % |
| PAUSE_SHOTS_DIR | 0/10 | 0.67 % |
| PERF_SHOTS_DIR | 0/43 | 1.52 % |
| POWER_SHOTS_DIR | 0/7 | 0.66 % |
| PSMAP_SHOTS_DIR | 0/21 | 1.53 % |
| QF_SHOTS_DIR | 0/7 | 2.24 % |
| QLIST_SHOTS_DIR | 0/14 | 1.68 % |
| QRW_SHOTS_DIR | 0/5 | 1.94 % |
| RESET_SHOTS_DIR | 0/22 | 1.49 % |
| SETTINGS_SHOTS_DIR | 0/10 | 1.44 % |
| SINGLE_PLAY_SHOTS | 0/10 | 1.08 % |
| SMARTY_FIRE_SHOTS_DIR | 0/5 | 1.67 % |
| SPLIT_HUD_SHOTS_DIR | 0/9 | 2.34 % |
| STREAM_SET_SHOTS | 0/9 | 1.83 % |
| SWAP_SHOTS_DIR | 0/7 | 1.74 % |
| TALKROWS_SHOTS_DIR | 0/6 | 7.63 % |
| UIMENUS_SHOTS_DIR | 0/39 | 1.71 % |
| VSCREEN_SHOTS_DIR | 0/3 | 0.90 % |
| WINID_SHOTS_DIR | 0/5 | 2.01 % |
