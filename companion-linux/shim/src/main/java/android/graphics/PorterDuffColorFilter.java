package android.graphics;

public class PorterDuffColorFilter extends ColorFilter {
    private final int color;
    private final PorterDuff.Mode mode;
    public PorterDuffColorFilter(int color, PorterDuff.Mode mode) {
        this.color = color; this.mode = mode;
        skia = org.jetbrains.skia.ColorFilter.Companion.makeBlend(color, mode.skia);
    }
    public int getColor() { return color; }
    public PorterDuff.Mode getMode() { return mode; }
}
