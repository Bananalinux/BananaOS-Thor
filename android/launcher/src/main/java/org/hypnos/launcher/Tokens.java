package org.hypnos.launcher;

import android.content.Context;
import android.os.Build;

/**
 * The launcher's design tokens: Material 3 (Expressive) color roles, shapes, type scale and spring motion, in the
 * style of AOSP Android 17. The same values are used by the Thor menu (android/thormenu), so the two look like one
 * system. Values are our own reading of the published Material 3 token tables; no Google asset is used.
 *
 * Colors come from the system's dynamic palette (android.R.color.system_*_dark, API 34+), so they follow the
 * wallpaper or the theme colors the user picked, as Android 17's own UI does. The launcher is dark by default (a
 * gaming handheld, OLED-like panels). FALLBACK is used only where the system palette is missing (the host renders).
 */
public final class Tokens {
    private Tokens() {}

    // ---- color roles (ARGB) --------------------------------------------------------------------------------------
    public int primary, onPrimary, primaryContainer, onPrimaryContainer;
    public int secondary, secondaryContainer, onSecondaryContainer;
    public int tertiary, tertiaryContainer, onTertiaryContainer;
    public int surface, surfaceDim, surfaceContainerLowest, surfaceContainerLow, surfaceContainer,
            surfaceContainerHigh, surfaceContainerHighest, onSurface, onSurfaceVariant, outline, outlineVariant;
    public int error, scrim;

    /** the roles from the device's dynamic palette (dark scheme) */
    public static Tokens from(Context c) {
        Tokens t = fallback();
        if (Build.VERSION.SDK_INT < 34) return t;
        try {
            t.primary = c.getColor(android.R.color.system_primary_dark);
            t.onPrimary = c.getColor(android.R.color.system_on_primary_dark);
            t.primaryContainer = c.getColor(android.R.color.system_primary_container_dark);
            t.onPrimaryContainer = c.getColor(android.R.color.system_on_primary_container_dark);
            t.secondary = c.getColor(android.R.color.system_secondary_dark);
            t.secondaryContainer = c.getColor(android.R.color.system_secondary_container_dark);
            t.onSecondaryContainer = c.getColor(android.R.color.system_on_secondary_container_dark);
            t.tertiary = c.getColor(android.R.color.system_tertiary_dark);
            t.tertiaryContainer = c.getColor(android.R.color.system_tertiary_container_dark);
            t.onTertiaryContainer = c.getColor(android.R.color.system_on_tertiary_container_dark);
            t.surface = c.getColor(android.R.color.system_surface_dark);
            t.surfaceDim = c.getColor(android.R.color.system_surface_dim_dark);
            t.surfaceContainerLowest = c.getColor(android.R.color.system_surface_container_lowest_dark);
            t.surfaceContainerLow = c.getColor(android.R.color.system_surface_container_low_dark);
            t.surfaceContainer = c.getColor(android.R.color.system_surface_container_dark);
            t.surfaceContainerHigh = c.getColor(android.R.color.system_surface_container_high_dark);
            t.surfaceContainerHighest = c.getColor(android.R.color.system_surface_container_highest_dark);
            t.onSurface = c.getColor(android.R.color.system_on_surface_dark);
            t.onSurfaceVariant = c.getColor(android.R.color.system_on_surface_variant_dark);
            t.outline = c.getColor(android.R.color.system_outline_dark);
            t.outlineVariant = c.getColor(android.R.color.system_outline_variant_dark);
            t.error = c.getColor(android.R.color.system_error_dark);
            t.scrim = c.getColor(android.R.color.system_scrim_dark);
        } catch (RuntimeException e) {
            return fallback();
        }
        return t;
    }

    /**
     * A fixed dark scheme, for where there is no system palette (the host renders): the HypnOS violet, seed #8A58EA,
     * Material 3 SchemeTonalSpot dark at standard contrast. branding/hypnos/make-palette.py generates it and
     * --check compares; the Thor menu's Theme17.FALLBACK holds the same values.
     */
    public static Tokens fallback() {
        Tokens t = new Tokens();
        t.primary = 0xFFD2BCFD; t.onPrimary = 0xFF38265C; t.primaryContainer = 0xFF4F3D74; t.onPrimaryContainer = 0xFFEADDFF;
        t.secondary = 0xFFCDC2DB; t.secondaryContainer = 0xFF4B4358; t.onSecondaryContainer = 0xFFE9DEF8;
        t.tertiary = 0xFFF0B7C5; t.tertiaryContainer = 0xFF643B46; t.onTertiaryContainer = 0xFFFFD9E1;
        t.surface = 0xFF151218; t.surfaceDim = 0xFF151218; t.surfaceContainerLowest = 0xFF0F0D13;
        t.surfaceContainerLow = 0xFF1D1B20; t.surfaceContainer = 0xFF211F24; t.surfaceContainerHigh = 0xFF2B292F;
        t.surfaceContainerHighest = 0xFF36343A; t.onSurface = 0xFFE7E0E8; t.onSurfaceVariant = 0xFFCBC4CF;
        t.outline = 0xFF948F99; t.outlineVariant = 0xFF49454E; t.error = 0xFFFFB4AB; t.scrim = 0xFF000000;
        return t;
    }

    // ---- shapes (dp): the Material 3 corner scale ------------------------------------------------------------------
    public static final float CORNER_EXTRA_SMALL = 4, CORNER_SMALL = 8, CORNER_MEDIUM = 12, CORNER_LARGE = 16,
            CORNER_LARGE_INCREASED = 20, CORNER_EXTRA_LARGE = 28, CORNER_EXTRA_LARGE_INCREASED = 32;
    /** containers (panels, sheets, the switcher's cards) */
    public static final float CONTAINER = CORNER_EXTRA_LARGE;
    /** buttons, chips, the search bar: half their height */
    public static final float PILL = -1;
    /** a game card's corners, at rest and focused (the expressive shape change on focus) */
    public static final float CARD = CORNER_LARGE, CARD_FOCUSED = CORNER_EXTRA_LARGE;
    /** focus: the item's scale, its outline (primary) and the outline's gap from the item */
    public static final float FOCUS_SCALE = 1.06f, FOCUS_OUTLINE = 3, FOCUS_GAP = 3;

    // ---- layout (dp): everything sits on an 8dp grid (4dp for the gaps inside a component) -------------------------
    public static final float GRID = 8;
    /**
     * The scene's colour: how much of the focused picture's colour is mixed into the surface behind everything, and
     * the most relative luminance that mix may have, so on-surface text over it keeps a contrast of 4.5:1 or more
     * (Draw.tint lowers the mix for bright pictures).
     */
    public static final float HERO_TINT = 0.5f, HERO_TINT_MAX_LUMINANCE = 0.085f;
    /**
     * The scene (the top screen's whole background): the focused game's screenshot at SCENE_ALPHA over that colour,
     * or, for a game without one, its cover stretched over the screen at SCENE_SOFT_ALPHA (so far past its size that
     * the filter leaves only soft colour). Scrims of the surface keep the text over it readable whatever the
     * picture: at the left, under the hero's words, SCENE_SCRIM opaque as far as SCENE_SCRIM_HOLD of the width and
     * gone by SCENE_SCRIM_END (the hero's text never goes past SCENE_TEXT of the width); SCENE_TOP opaque at the top
     * edge, under the bar; and rising to the solid surface at the foot, under the row of tiles and the hint bar.
     * A tile that is not focused is dimmed by TILE_DIM of the surface.
     */
    public static final float SCENE_ALPHA = 0.55f, SCENE_SOFT_ALPHA = 0.4f, SCENE_SCRIM = 0.84f, SCENE_SCRIM_HOLD = 0.36f,
            SCENE_SCRIM_END = 0.86f, SCENE_TEXT = 0.5f, SCENE_TOP = 0.72f, SCENE_FOOT = 0.88f, TILE_DIM = 0.3f;
    /** the row of tiles (dp): a tile's height at rest and focused; an app's icon in the dock's tab, the same two */
    public static final float TILE = 112, TILE_FOCUSED = 184, APP_TILE = 80, APP_TILE_FOCUSED = 112;
    /**
     * The systems' accents: six pastels of our own at about tone 80, one per system by its name (a system's glyph in
     * the tab strip, its short code's badge), and the ink of text on them.
     */
    public static final int[] ACCENTS = { 0xFFFFB68A, 0xFF8FD6B4, 0xFFB9C3FF, 0xFFF0B7C5, 0xFFE6C56C, 0xFF8CD2E8 };
    public static final int INK = 0xFF1D1B20;
    /** how long the focus must rest before a backdrop is decoded (ms): fast D-pad scrolling decodes nothing */
    public static final int BACKDROP_DELAY_MS = 140;
    /** the scrim at the foot of a picture with white text on it (black, this opaque where the text is) */
    public static final float ART_SCRIM = 0.80f;

    // ---- type scale (sp: size, line height; weight 400 unless named) -----------------------------------------------
    public static final float DISPLAY_LARGE = 57, DISPLAY_MEDIUM = 45, DISPLAY_SMALL = 36, HEADLINE_LARGE = 32, HEADLINE_MEDIUM = 28, HEADLINE_SMALL = 24,
            TITLE_LARGE = 22, TITLE_MEDIUM = 16 /* 500 */, TITLE_SMALL = 14 /* 500 */, BODY_LARGE = 16,
            BODY_MEDIUM = 14, LABEL_LARGE = 14 /* 500 */, LABEL_MEDIUM = 12 /* 500 */, LABEL_SMALL = 11 /* 500 */;

    // ---- motion: the Material 3 Expressive spring scheme (damping ratio, stiffness) --------------------------------
    /** spatial: position, size, scale, corner (may overshoot a little) */
    public static final float[] SPATIAL_FAST = {0.6f, 800f}, SPATIAL_DEFAULT = {0.8f, 380f}, SPATIAL_SLOW = {0.8f, 200f};
    /** standard spatial: calmer movement that barely overshoots (content rising into place, the entrance) */
    public static final float[] STANDARD_FAST = {0.9f, 1400f}, STANDARD_DEFAULT = {0.9f, 700f}, STANDARD_SLOW = {0.9f, 300f};
    /** effects: color, opacity (no overshoot) */
    public static final float[] EFFECTS_FAST = {1f, 3800f}, EFFECTS_DEFAULT = {1f, 1600f}, EFFECTS_SLOW = {1f, 800f};
    /**
     * Shape morphing: the loading indicator's morph spring (bouncy: a morph's progress overshoots past 1, so the shape
     * goes a little beyond the next one and comes back), its rhythm (a new shape every MORPH_MS, a quarter turn with
     * each) and its slow global turn (one turn every TURN_MS). The values of Material 3's loading indicator.
     */
    public static final float[] MORPH = {0.6f, 200f};
    public static final int MORPH_MS = 650, TURN_MS = 4666;
    /** a pressed card or icon squeezes to this scale on SPATIAL_FAST and springs back */
    public static final float PRESS_SCALE = 0.94f;
}
