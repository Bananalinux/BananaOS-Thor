package android.graphics;

public class ColorMatrixColorFilter extends ColorFilter {
    private final ColorMatrix matrix;
    public ColorMatrixColorFilter(ColorMatrix matrix) { this.matrix = new ColorMatrix(matrix); skia = org.jetbrains.skia.ColorFilter.Companion.makeMatrix(this.matrix.toSkia()); }
    public ColorMatrixColorFilter(float[] array) { this(new ColorMatrix(array)); }
    public void getColorMatrix(ColorMatrix out) { out.set(matrix); }
}
