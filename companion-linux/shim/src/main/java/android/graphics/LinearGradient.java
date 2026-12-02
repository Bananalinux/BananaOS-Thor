package android.graphics;

import org.jetbrains.skia.GradientStyle;

public class LinearGradient extends Shader {
    private final float x0, y0, x1, y1;
    private final int[] colors;
    private final float[] positions;
    private final TileMode tile;

    public LinearGradient(float x0, float y0, float x1, float y1, int[] colors, float[] positions, TileMode tile) {
        if (colors.length < 2) throw new IllegalArgumentException("needs >= 2 number of colors");
        if (positions != null && colors.length != positions.length) throw new IllegalArgumentException("color and position arrays must be of equal length");
        this.x0 = x0; this.y0 = y0; this.x1 = x1; this.y1 = y1;
        this.colors = colors.clone(); this.positions = positions == null ? null : positions.clone(); this.tile = tile;
    }

    public LinearGradient(float x0, float y0, float x1, float y1, int color0, int color1, TileMode tile) {
        this(x0, y0, x1, y1, new int[]{color0, color1}, null, tile);
    }

    @Override org.jetbrains.skia.Shader make(boolean filter) {
        return org.jetbrains.skia.Shader.Companion.makeLinearGradient(x0, y0, x1, y1, colors, positions, new GradientStyle(tile.skia, false, localSkia()));
    }
}
