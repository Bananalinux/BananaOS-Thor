package org.bananaos.thormenu;

import android.content.Context;
import android.util.Log;

/**
 * Theme17's colors on the device: the system's Material 3 dark roles (android.R.color.system_*_dark, API 34+),
 * which follow the wallpaper or the chosen theme colors. Read when the menu opens and on a configuration change (a
 * theme change is one), never while drawing. A role that can't be read keeps its host fallback.
 */
final class Palette {
    private static final int[] IDS = {
        android.R.color.system_primary_dark, android.R.color.system_on_primary_dark,
        android.R.color.system_primary_container_dark, android.R.color.system_on_primary_container_dark,
        android.R.color.system_secondary_dark, android.R.color.system_secondary_container_dark,
        android.R.color.system_on_secondary_container_dark,
        android.R.color.system_tertiary_dark, android.R.color.system_tertiary_container_dark,
        android.R.color.system_on_tertiary_container_dark,
        android.R.color.system_surface_dark, android.R.color.system_surface_dim_dark,
        android.R.color.system_surface_container_lowest_dark, android.R.color.system_surface_container_low_dark,
        android.R.color.system_surface_container_dark, android.R.color.system_surface_container_high_dark,
        android.R.color.system_surface_container_highest_dark,
        android.R.color.system_on_surface_dark, android.R.color.system_on_surface_variant_dark,
        android.R.color.system_outline_dark, android.R.color.system_outline_variant_dark,
        android.R.color.system_error_dark, android.R.color.system_scrim_dark,
    };

    static Theme17 read(Context c) {
        int[] colors = Theme17.FALLBACK.clone();
        for (int i = 0; i < IDS.length; i++) {
            try { colors[i] = c.getColor(IDS[i]); } catch (RuntimeException e) { Log.w(Menu.TAG, "color " + Theme17.ROLES[i], e); }
        }
        return new Theme17(colors);
    }

    private Palette() { }
}
