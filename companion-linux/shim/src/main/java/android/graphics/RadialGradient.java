package android.graphics;

import org.jetbrains.skia.GradientStyle;

public class RadialGradient extends Shader {
    private final float x, y, radius;
    private final int[] colors;
    private final float[] stops;
    private final TileMode tile;

    public RadialGradient(float centerX, float centerY, float radius, int[] colors, float[] stops, TileMode tileMode) {
        if (radius <= 0) throw new IllegalArgumentException("radius must be > 0");
        if (colors.length < 2) throw new IllegalArgumentException("needs >= 2 number of colors");
        if (stops != null && colors.length != stops.length) throw new IllegalArgumentException("color and position arrays must be of equal length");
        this.x = centerX; this.y = centerY; this.radius = radius;
        this.colors = colors.clone(); this.stops = stops == null ? null : stops.clone(); this.tile = tileMode;
    }

    public RadialGradient(float centerX, float centerY, float radius, int centerColor, int edgeColor, TileMode tileMode) {
        this(centerX, centerY, radius, new int[]{centerColor, edgeColor}, null, tileMode);
    }

    @Override org.jetbrains.skia.Shader make(boolean filter) {
        return org.jetbrains.skia.Shader.Companion.makeRadialGradient(x, y, radius, colors, stops, new GradientStyle(tile.skia, false, localSkia()));
    }
}
