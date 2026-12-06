// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android;
public final class R {
    /** the dynamic palette's roles: the ids are indexes into Context.palette */
    public static final class color {
        public static final int system_primary_dark = 0, system_on_primary_dark = 1, system_primary_container_dark = 2,
            system_on_primary_container_dark = 3, system_secondary_dark = 4, system_secondary_container_dark = 5,
            system_on_secondary_container_dark = 6, system_tertiary_dark = 7, system_tertiary_container_dark = 8,
            system_on_tertiary_container_dark = 9, system_surface_dark = 10, system_surface_dim_dark = 11,
            system_surface_container_lowest_dark = 12, system_surface_container_low_dark = 13,
            system_surface_container_dark = 14, system_surface_container_high_dark = 15,
            system_surface_container_highest_dark = 16, system_on_surface_dark = 17, system_on_surface_variant_dark = 18,
            system_outline_dark = 19, system_outline_variant_dark = 20, system_error_dark = 21, system_scrim_dark = 22;
    }
}
