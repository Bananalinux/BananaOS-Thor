package android.graphics.drawable;

import android.content.res.Resources;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.PixelFormat;

public class BitmapDrawable extends Drawable {
    private Bitmap bitmap;
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.DITHER_FLAG);

    public BitmapDrawable() {}
    public BitmapDrawable(Bitmap bitmap) { this.bitmap = bitmap; }
    public BitmapDrawable(Resources res, Bitmap bitmap) { this.bitmap = bitmap; }

    public final Bitmap getBitmap() { return bitmap; }
    public final Paint getPaint() { return paint; }
    @Override public void draw(Canvas canvas) {
        if (bitmap == null || bitmap.isRecycled()) return;
        canvas.drawBitmap(bitmap, null, getBounds(), paint);
    }
    @Override public int getAlpha() { return paint.getAlpha(); }
    @Override public void setAlpha(int alpha) { if (alpha != paint.getAlpha()) { paint.setAlpha(alpha); invalidateSelf(); } }
    @Override public void setColorFilter(ColorFilter cf) { paint.setColorFilter(cf); invalidateSelf(); }
    @Override public ColorFilter getColorFilter() { return paint.getColorFilter(); }
    @Override public void setFilterBitmap(boolean filter) { paint.setFilterBitmap(filter); invalidateSelf(); }
    @Override public int getIntrinsicWidth() { return bitmap == null ? -1 : bitmap.getWidth(); }
    @Override public int getIntrinsicHeight() { return bitmap == null ? -1 : bitmap.getHeight(); }
    @Override public int getOpacity() { return bitmap == null || bitmap.hasAlpha() || paint.getAlpha() < 255 ? PixelFormat.TRANSLUCENT : PixelFormat.OPAQUE; }
}
