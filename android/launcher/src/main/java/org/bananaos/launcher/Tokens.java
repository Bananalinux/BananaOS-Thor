package org.bananaos.launcher;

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

    /** a fixed dark scheme (warm yellow seed), for where there is no system palette: host renders only */
    public static Tokens fallback() {
        Tokens t = new Tokens();
        t.primary = 0xFFF0C048; t.onPrimary = 0xFF3F2E00; t.primaryContainer = 0xFF5B4300; t.onPrimaryContainer = 0xFFFFDF9B;
        t.secondary = 0xFFD7C5A0; t.secondaryContainer = 0xFF50462F; t.onSecondaryContainer = 0xFFF4E1BB;
        t.tertiary = 0xFFAFCFA9; t.tertiaryContainer = 0xFF314D2F; t.onTertiaryContainer = 0xFFCBEBC4;
        t.surface = 0xFF16130B; t.surfaceDim = 0xFF16130B; t.surfaceContainerLowest = 0xFF110E07;
        t.surfaceContainerLow = 0xFF1F1B13; t.surfaceContainer = 0xFF231F17; t.surfaceContainerHigh = 0xFF2E2921;
        t.surfaceContainerHighest = 0xFF39342B; t.onSurface = 0xFFEAE1D4; t.onSurfaceVariant = 0xFFCFC5B4;
        t.outline = 0xFF989080; t.outlineVariant = 0xFF4D4639; t.error = 0xFFFFB4AB; t.scrim = 0xFF000000;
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
     * The hero's backdrop: how much of the focused picture's colour is mixed into the surface behind the hero, and
     * the most relative luminance that mix may have, so onSurface text over it keeps a contrast of 4.5:1 or more
     * (Draw.tint lowers the mix for bright pictures).
     */
    public static final float HERO_TINT = 0.5f, HERO_TINT_MAX_LUMINANCE = 0.085f;
    /**
     * The hero's picture backdrop (the focused game's screenshot, when it has one): the most opaque it is drawn
     * (a white screenshot at this over the surface still leaves on-surface text 4.5:1), where its left edge is as
     * a part of the width, and how much of its own width it takes to rise from nothing to that.
     */
    public static final float BACKDROP_ALPHA = 0.32f, BACKDROP_LEFT = 0.3f, BACKDROP_RAMP = 0.5f;
    /** how long the focus must rest before a backdrop is decoded (ms): fast D-pad scrolling decodes nothing */
    public static final int BACKDROP_DELAY_MS = 140;
    /** the scrim at the foot of a picture with white text on it (black, this opaque where the text is) */
    public static final float ART_SCRIM = 0.80f;

    // ---- type scale (sp: size, line height; weight 400 unless named) -----------------------------------------------
    public static final float DISPLAY_MEDIUM = 45, DISPLAY_SMALL = 36, HEADLINE_LARGE = 32, HEADLINE_MEDIUM = 28, HEADLINE_SMALL = 24,
            TITLE_LARGE = 22, TITLE_MEDIUM = 16 /* 500 */, TITLE_SMALL = 14 /* 500 */, BODY_LARGE = 16,
            BODY_MEDIUM = 14, LABEL_LARGE = 14 /* 500 */, LABEL_MEDIUM = 12 /* 500 */, LABEL_SMALL = 11 /* 500 */;

    // ---- motion: the Material 3 Expressive spring scheme (damping ratio, stiffness) --------------------------------
    /** spatial: position, size, scale, corner (may overshoot a little) */
    public static final float[] SPATIAL_FAST = {0.6f, 800f}, SPATIAL_DEFAULT = {0.8f, 380f}, SPATIAL_SLOW = {0.8f, 200f};
    /** effects: color, opacity (no overshoot) */
    public static final float[] EFFECTS_FAST = {1f, 3800f}, EFFECTS_DEFAULT = {1f, 1600f}, EFFECTS_SLOW = {1f, 800f};
}
