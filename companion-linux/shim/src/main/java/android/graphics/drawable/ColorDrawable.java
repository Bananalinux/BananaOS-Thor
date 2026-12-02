package android.graphics.drawable;

import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.PixelFormat;

/** ColorDrawable: the colour with the drawable's alpha multiplied in (AOSP's mUseColor). */
public class ColorDrawable extends Drawable {
    private int baseColor, useColor;
    private ColorFilter filter;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

    public ColorDrawable() { this(0); }
    public ColorDrawable(int color) { baseColor = useColor = color; }

    @Override public void draw(Canvas canvas) {
        if ((useColor >>> 24) != 0 || filter != null) {
            paint.setColor(useColor);
            paint.setColorFilter(filter);
            canvas.drawRect(getBounds(), paint);
        }
    }
    public int getColor() { return useColor; }
    public void setColor(int color) { if (baseColor != color || useColor != color) { baseColor = useColor = color; invalidateSelf(); } }
    @Override public int getAlpha() { return useColor >>> 24; }
    @Override public void setAlpha(int alpha) {
        alpha += alpha >> 7;
        int baseAlpha = baseColor >>> 24;
        int useAlpha = baseAlpha * alpha >> 8;
        int useColor = (baseColor << 8 >>> 8) | (useAlpha << 24);
        if (this.useColor != useColor) { this.useColor = useColor; invalidateSelf(); }
    }
    @Override public void setColorFilter(ColorFilter colorFilter) { filter = colorFilter; invalidateSelf(); }
    @Override public ColorFilter getColorFilter() { return filter; }
    @Override public int getOpacity() {
        if (filter != null) return PixelFormat.TRANSLUCENT;
        switch (useColor >>> 24) { case 255: return PixelFormat.OPAQUE; case 0: return PixelFormat.TRANSPARENT; default: return PixelFormat.TRANSLUCENT; }
    }
    @Override public void getOutline(android.graphics.Outline outline) { outline.setRect(getBounds()); outline.setAlpha(getAlpha() / 255.0f); }
}
