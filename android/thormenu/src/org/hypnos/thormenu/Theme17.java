package org.hypnos.thormenu;

/**
 * ThorMenu's design tokens, the same values as the launcher's (agent 6:
 * android/launcher/src/main/java/org/hypnos/launcher/Tokens.java). The look is Material 3 (Expressive) as AOSP
 * Android 17 ships it, always in the dark scheme. Nothing here comes from Pixel assets or fonts.
 *
 * Self-contained and pure Java (no android.* types), so the host tests and the preview renderer use the same values
 * as the device. Palette.java reads the colors on the device; FALLBACK is the launcher's host fallback.
 */
public final class Theme17 {
    // ---- color roles: the Material 3 dark roles, android.R.color.system_<ROLES[i]>_dark (API 34+) ---------------
    public static final int PRIMARY = 0, ON_PRIMARY = 1, PRIMARY_CONTAINER = 2, ON_PRIMARY_CONTAINER = 3,
        SECONDARY = 4, SECONDARY_CONTAINER = 5, ON_SECONDARY_CONTAINER = 6,
        TERTIARY = 7, TERTIARY_CONTAINER = 8, ON_TERTIARY_CONTAINER = 9,
        SURFACE = 10, SURFACE_DIM = 11, SURFACE_CONTAINER_LOWEST = 12, SURFACE_CONTAINER_LOW = 13,
        SURFACE_CONTAINER = 14, SURFACE_CONTAINER_HIGH = 15, SURFACE_CONTAINER_HIGHEST = 16,
        ON_SURFACE = 17, ON_SURFACE_VARIANT = 18, OUTLINE = 19, OUTLINE_VARIANT = 20, ERROR = 21, SCRIM = 22;

    public static final String[] ROLES = {
        "primary", "on_primary", "primary_container", "on_primary_container",
        "secondary", "secondary_container", "on_secondary_container",
        "tertiary", "tertiary_container", "on_tertiary_container",
        "surface", "surface_dim", "surface_container_lowest", "surface_container_low",
        "surface_container", "surface_container_high", "surface_container_highest",
        "on_surface", "on_surface_variant", "outline", "outline_variant", "error", "scrim",
    };

    /**
     * The host fallback: the HypnOS violet (seed #8A58EA, Material 3 SchemeTonalSpot dark), the launcher's values
     * (Tokens.fallback()). branding/hypnos/make-palette.py generates both and --check compares them.
     */
    public static final int[] FALLBACK = {
        0xFFD2BCFD, 0xFF38265C, 0xFF4F3D74, 0xFFEADDFF,
        0xFFCDC2DB, 0xFF4B4358, 0xFFE9DEF8,
        0xFFF0B7C5, 0xFF643B46, 0xFFFFD9E1,
        0xFF151218, 0xFF151218, 0xFF0F0D13, 0xFF1D1B20,
        0xFF211F24, 0xFF2B292F, 0xFF36343A,
        0xFFE7E0E8, 0xFFCBC4CF, 0xFF948F99, 0xFF49454E, 0xFFFFB4AB, 0xFF000000,
    };

    // ---- shape (dp) -------------------------------------------------------------------------------------------------
    public static final float CORNER_XS = 4, CORNER_S = 8, CORNER_M = 12, CORNER_L = 16, CORNER_LI = 20,
        CORNER_XL = 28, CORNER_XXL = 32;
    /** surface containers */
    public static final float CONTAINER = CORNER_XL;
    /** cards and list rows: 16 at rest, morphed to 28 when focused */
    public static final float CARD_REST = CORNER_L, CARD_FOCUSED = CORNER_XL;
    /** buttons, chips, the search bar: a full pill (half the height) */
    public static final float PILL = -1;

    // ---- focus (gamepad) -------------------------------------------------------------------------------------------
    /** the focused item: scaled by FOCUS_SCALE, fill secondaryContainer, text onSecondaryContainer, and a
     *  FOCUS_OUTLINE dp primary outline drawn FOCUS_GAP dp outside it */
    public static final float FOCUS_SCALE = 1.06f, FOCUS_OUTLINE = 3, FOCUS_GAP = 3;

    // ---- type scale (sp); weight 500 is "sans-serif-medium", 400 is Typeface.DEFAULT ----------------------------
    public static final float DISPLAY_MEDIUM = 45, DISPLAY_SMALL = 36, HEADLINE_LARGE = 32, HEADLINE_MEDIUM = 28, HEADLINE_SMALL = 24,
        TITLE_LARGE = 22, TITLE_MEDIUM = 16, TITLE_SMALL = 14, BODY_LARGE = 16, BODY_MEDIUM = 14,
        LABEL_LARGE = 14, LABEL_MEDIUM = 12, LABEL_SMALL = 11;
    /** medium weight (500): titleMedium, titleSmall, labelLarge/Medium/Small */
    public static final String FAMILY_MEDIUM = "sans-serif-medium";

    // ---- motion: springs {damping ratio, stiffness} ----------------------------------------------------------------
    // Material 3 Expressive's motion scheme: everything that moves is a spring, never a duration and a curve. Spatial
    // springs (position, size, rotation, shape) may overshoot a little; effects springs (opacity, color) are
    // critically damped and never do. Text and content fade (effects) and rise (standard spatial): they never bounce.
    /** focus moves, a press's squeeze, a switch's thumb */
    public static final Spring SPATIAL_FAST = new Spring(0.6f, 800);
    /** the panel opening, the tab selection */
    public static final Spring SPATIAL_DEFAULT = new Spring(0.8f, 380);
    public static final Spring SPATIAL_SLOW = new Spring(0.8f, 200);
    /** the calmer spatial set (no visible overshoot): content rising in, pages, a slider's handle, the panel leaving */
    public static final Spring STANDARD_SPATIAL_FAST = new Spring(0.9f, 1400);
    public static final Spring STANDARD_SPATIAL_DEFAULT = new Spring(0.9f, 700);
    public static final Spring STANDARD_SPATIAL_SLOW = new Spring(0.9f, 300);
    public static final Spring EFFECTS_FAST = new Spring(1f, 3800);
    /** color fades, the scrim, content appearing; the exit (about 215 ms to rest) */
    public static final Spring EFFECTS_DEFAULT = new Spring(1f, 1600);
    public static final Spring EFFECTS_SLOW = new Spring(1f, 800);
    /** shape morphs (the loading indicator's spring; its progress overshoots past 1 and comes back) */
    public static final Spring MORPH = new Spring(0.6f, 200);
    /** the loading indicator: a morph (and a quarter turn) every MORPH_MS, the whole turning once in TURN_MS */
    public static final long MORPH_MS = 650, TURN_MS = 4666;
    /** a pressed item squeezes to this on SPATIAL_FAST, then back */
    public static final float PRESS_SCALE = 0.94f;
    /** staggered entrances: one item after another, this far apart (ms) */
    public static final long STAGGER_MS = 35;
    /** a wait shorter than this shows no loading indicator (no flash for a quick reply) */
    public static final long WAIT_SHOWN_AFTER_MS = 150;

    /** the colors by role (index: the constants above) */
    public final int[] c;

    public Theme17(int[] colors) {
        if (colors.length != ROLES.length) throw new IllegalArgumentException("roles: " + colors.length);
        c = colors.clone();
    }

    public static Theme17 fallback() { return new Theme17(FALLBACK); }

    /** a with b over it at f (0..1), alpha too; no allocation */
    public static int blend(int a, int b, float f) {
        if (f <= 0) return a;
        if (f >= 1) return b;
        int r = 0;
        for (int s = 0; s < 32; s += 8) {
            int x = (a >>> s) & 0xFF, y = (b >>> s) & 0xFF;
            r |= (Math.round(x + (y - x) * f) & 0xFF) << s;
        }
        return r;
    }

    /** a color at an alpha (0..1) of its own */
    public static int alpha(int color, float a) {
        int al = Math.round(((color >>> 24) & 0xFF) * Math.max(0f, Math.min(1f, a)));
        return (color & 0x00FFFFFF) | (al << 24);
    }

    /**
     * A spring from 0 to 1 at rest (mass 1), evaluated in closed form: no state and no allocation per frame. Its
     * settle time (within 0.2% of the end, for good) is worked out once, here. Time is scaled by the animator
     * duration scale by the caller (value(ms / scale); a scale of 0 means the end at once).
     */
    public static final class Spring {
        public final float damping, stiffness;
        private final double w0, wd;
        /** ms until the spring stays within 0.2% of its end */
        public final long settleMs;

        public Spring(float damping, float stiffness) {
            this.damping = damping;
            this.stiffness = stiffness;
            w0 = Math.sqrt(stiffness);
            wd = damping < 1 ? w0 * Math.sqrt(1 - damping * damping) : 0;
            long last = 0;
            for (long t = 0; t <= 5000; t++) if (Math.abs(1 - raw(t)) > 0.002) last = t;
            settleMs = last + 1;
        }

        private double raw(double ms) {
            double t = ms / 1000.0;
            if (damping < 1) {
                double e = Math.exp(-damping * w0 * t);
                return 1 - e * (Math.cos(wd * t) + damping * w0 / wd * Math.sin(wd * t));
            }
            return 1 - Math.exp(-w0 * t) * (1 + w0 * t);
        }

        /** the position at ms after the start: 0 at 0, then to 1 (an under-damped spring passes 1 first) */
        public float value(float ms) {
            if (ms <= 0) return 0;
            if (ms >= settleMs) return 1;
            return (float) raw(ms);
        }

        public boolean settled(float ms) { return ms >= settleMs; }

        /**
         * Carrying a speed into a new target (a key that interrupts a move): a value springing from p0 to p1 that
         * starts with speed v0 (units per second) is at p1 + (p0 - p1) * (1 - value(ms)) + v0 * kick(ms). kick is the
         * spring's answer to a unit speed at rest (seconds): 0 at 0, rising at 1 per second, then back to 0 on the
         * same envelope as value (gone by settleMs, to well under a pixel for the speeds of a focus move).
         */
        public float kick(float ms) {
            if (ms <= 0 || ms >= settleMs) return 0;
            final double t = ms / 1000.0;
            if (damping < 1) return (float) (Math.exp(-damping * w0 * t) * Math.sin(wd * t) / wd);
            return (float) (t * Math.exp(-w0 * t));
        }

        /** the speed (units per second) at ms of a value springing from p0 to p1 with v0 at the start (see kick) */
        public float speed(float ms, float p0, float p1, float v0) {
            if (ms < 0) return v0;
            if (ms >= settleMs) return 0;
            final double t = ms / 1000.0, e = Math.exp(-damping * w0 * t);
            // value' = w0^2 * kick; kick' = e * (cos - zeta*w0/wd * sin) (critical: e * (1 - w0 t))
            final double k, dk;
            if (damping < 1) { k = e * Math.sin(wd * t) / wd; dk = e * (Math.cos(wd * t) - damping * w0 / wd * Math.sin(wd * t)); }
            else { k = t * e; dk = e * (1 - w0 * t); }
            return (float) ((p1 - p0) * w0 * w0 * k + v0 * dk);
        }
    }
}
