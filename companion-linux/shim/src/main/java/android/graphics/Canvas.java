package android.graphics;

import android.shim.TextShaper;
import org.jetbrains.skia.ClipMode;
import org.jetbrains.skia.FilterMipmap;
import org.jetbrains.skia.FilterMode;
import org.jetbrains.skia.MipmapMode;
import org.jetbrains.skia.RRect;
import org.jetbrains.skia.SamplingMode;

/**
 * android.graphics.Canvas on an SkCanvas, as Android's SkiaCanvas: rect clips aliased, path clips anti-aliased, bitmaps sampled
 * linearly only when the paint filters (a null paint samples nearest), setMatrix/getMatrix relative to where the canvas started
 * (a View's canvas starts translated to the view).
 */
public class Canvas {
    public static final int ALL_SAVE_FLAG = 0x1F;

    public enum EdgeType { BW, AA }
    public enum VertexMode { TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN }

    private org.jetbrains.skia.Canvas c;
    private Bitmap target;
    private int width, height;
    /** the device matrix when the canvas was handed out: getMatrix / setMatrix are relative to it */
    private final Matrix base = new Matrix();
    private int baseSaveCount = 1;
    private int density = 160;

    public Canvas() {}

    public Canvas(Bitmap bitmap) {
        if (!bitmap.isMutable()) throw new IllegalStateException("Immutable bitmap passed to Canvas constructor");
        setBitmap(bitmap);
    }

    /** a canvas drawing into an existing Skia canvas (a window surface, a recording, a View's draw) */
    public Canvas(org.jetbrains.skia.Canvas skia, int width, int height) {
        this.c = skia; this.width = width; this.height = height;
        base.setFromSkia(skia.getLocalToDeviceAsMatrix33());
        baseSaveCount = skia.getSaveCount();
    }

    public void setBitmap(Bitmap bitmap) {
        if (c != null && target != null) c.close();
        target = bitmap;
        if (bitmap == null) { c = null; width = height = 0; return; }
        if (!bitmap.isMutable()) throw new IllegalStateException();
        c = new org.jetbrains.skia.Canvas(bitmap.skia(), new org.jetbrains.skia.SurfaceProps());
        width = bitmap.getWidth(); height = bitmap.getHeight();
        base.reset();
        baseSaveCount = c.getSaveCount();
    }

    /** the Skia canvas drawn into */
    public org.jetbrains.skia.Canvas skia() { return c; }

    private void drew() { if (target != null) target.changed(); }

    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public boolean isOpaque() { return target != null && !target.hasAlpha(); }
    public boolean isHardwareAccelerated() { return false; }
    public int getDensity() { return density; }
    public void setDensity(int density) { this.density = density; }
    public int getMaximumBitmapWidth() { return 32766; }
    public int getMaximumBitmapHeight() { return 32766; }

    static SamplingMode sampling(boolean filter) {
        return new FilterMipmap(filter ? FilterMode.LINEAR : FilterMode.NEAREST, MipmapMode.NONE);
    }
    private static boolean filters(Paint p) { return p != null && p.isFilterBitmap(); }

    private static org.jetbrains.skia.Rect r(float l, float t, float rr, float b) { return org.jetbrains.skia.Rect.Companion.makeLTRB(l, t, rr, b); }
    private static org.jetbrains.skia.Rect r(RectF x) { return r(x.left, x.top, x.right, x.bottom); }
    private static org.jetbrains.skia.Rect r(Rect x) { return r(x.left, x.top, x.right, x.bottom); }

    /** draws with a Skia paint made from p, closed after */
    private interface Op { void run(org.jetbrains.skia.Paint sp); }
    private void with(Paint p, Op op) {
        org.jetbrains.skia.Paint sp = p == null ? new org.jetbrains.skia.Paint() : p.toSkia();
        try { op.run(sp); } finally { sp.close(); drew(); }
    }

    // ---- state
    public int save() { return c.save(); }
    public int save(int saveFlags) { return save(); }
    public int saveLayer(RectF bounds, Paint paint, int saveFlags) { return saveLayer(bounds, paint); }
    public int saveLayer(RectF bounds, Paint paint) {
        org.jetbrains.skia.Paint sp = paint == null ? null : paint.toSkia();
        int n = bounds == null ? c.saveLayer(null, sp) : c.saveLayer(r(bounds), sp);
        if (sp != null) sp.close();
        return n;
    }
    public int saveLayer(float left, float top, float right, float bottom, Paint paint, int saveFlags) { return saveLayer(new RectF(left, top, right, bottom), paint); }
    public int saveLayer(float left, float top, float right, float bottom, Paint paint) { return saveLayer(new RectF(left, top, right, bottom), paint); }
    public int saveLayerAlpha(RectF bounds, int alpha, int saveFlags) { return saveLayerAlpha(bounds, alpha); }
    public int saveLayerAlpha(RectF bounds, int alpha) {
        org.jetbrains.skia.Paint sp = new org.jetbrains.skia.Paint();
        sp.setAlpha(Math.min(255, Math.max(0, alpha)));
        int n = bounds == null ? c.saveLayer(null, sp) : c.saveLayer(r(bounds), sp);
        sp.close();
        return n;
    }
    public int saveLayerAlpha(float left, float top, float right, float bottom, int alpha, int saveFlags) { return saveLayerAlpha(new RectF(left, top, right, bottom), alpha); }
    public int saveLayerAlpha(float left, float top, float right, float bottom, int alpha) { return saveLayerAlpha(new RectF(left, top, right, bottom), alpha); }
    public void restore() {
        if (c.getSaveCount() <= baseSaveCount) throw new IllegalStateException("Underflow in restore - more restores than saves");
        c.restore();
        drew();
    }
    public int getSaveCount() { return c.getSaveCount() - baseSaveCount + 1; }
    public void restoreToCount(int saveCount) {
        if (saveCount < 1) throw new IllegalArgumentException("Underflow in restoreToCount - more restores than saves");
        c.restoreToCount(saveCount + baseSaveCount - 1);
        drew();
    }

    // ---- matrix
    public void translate(float dx, float dy) { if (dx != 0 || dy != 0) c.translate(dx, dy); }
    public void scale(float sx, float sy) { if (sx != 1 || sy != 1) c.scale(sx, sy); }
    public final void scale(float sx, float sy, float px, float py) { if (sx == 1 && sy == 1) return; translate(px, py); scale(sx, sy); translate(-px, -py); }
    public void rotate(float degrees) { if (degrees != 0) c.rotate(degrees); }
    public final void rotate(float degrees, float px, float py) { if (degrees == 0) return; translate(px, py); rotate(degrees); translate(-px, -py); }
    public void skew(float sx, float sy) { if (sx != 0 || sy != 0) { Matrix m = new Matrix(); m.setSkew(sx, sy); concat(m); } }
    public void concat(Matrix matrix) { if (matrix != null) c.concat(matrix.toSkia()); }
    public void setMatrix(Matrix matrix) {
        Matrix m = new Matrix(base);
        if (matrix != null) m.preConcat(matrix);
        c.setMatrix(m.toSkia());
    }
    public void getMatrix(Matrix ctm) {
        Matrix dev = new Matrix();
        dev.setFromSkia(c.getLocalToDeviceAsMatrix33());
        Matrix inv = new Matrix();
        if (base.invert(inv)) { inv.postConcat(dev); ctm.set(inv); } else ctm.set(dev);
        // getMatrix's result: inverse(base) * device, written as pre-concat of device
        Matrix r = new Matrix(inv);
        r.setConcat(inv, dev);
        ctm.set(r);
    }
    public final Matrix getMatrix() { Matrix m = new Matrix(); getMatrix(m); return m; }

    // ---- clip
    public boolean clipRect(RectF rect) { c.clipRect(r(rect), ClipMode.INTERSECT, false); return true; }
    public boolean clipRect(Rect rect) { c.clipRect(r(rect), ClipMode.INTERSECT, false); return true; }
    public boolean clipRect(float left, float top, float right, float bottom) { c.clipRect(r(left, top, right, bottom), ClipMode.INTERSECT, false); return true; }
    public boolean clipRect(int left, int top, int right, int bottom) { c.clipRect(r(left, top, right, bottom), ClipMode.INTERSECT, false); return true; }
    public boolean clipOutRect(RectF rect) { c.clipRect(r(rect), ClipMode.DIFFERENCE, false); return true; }
    public boolean clipOutRect(Rect rect) { c.clipRect(r(rect), ClipMode.DIFFERENCE, false); return true; }
    public boolean clipOutRect(float left, float top, float right, float bottom) { c.clipRect(r(left, top, right, bottom), ClipMode.DIFFERENCE, false); return true; }
    public boolean clipOutRect(int left, int top, int right, int bottom) { c.clipRect(r(left, top, right, bottom), ClipMode.DIFFERENCE, false); return true; }
    public boolean clipPath(Path path) { c.clipPath(path.skia, ClipMode.INTERSECT, true); return true; }
    public boolean clipOutPath(Path path) { c.clipPath(path.skia, ClipMode.DIFFERENCE, true); return true; }

    // ---- draw
    public void drawColor(int color) { drawColor(color, PorterDuff.Mode.SRC_OVER); }
    public void drawColor(long color) { drawColor(Color.toArgb(color)); }
    public void drawColor(int color, PorterDuff.Mode mode) {
        org.jetbrains.skia.Paint sp = new org.jetbrains.skia.Paint();
        sp.setColor(color);
        sp.setBlendMode(mode.skia);
        c.drawPaint(sp);
        sp.close();
        drew();
    }
    public void drawARGB(int a, int r, int g, int b) { drawColor(Color.argb(a, r, g, b)); }
    public void drawRGB(int r, int g, int b) { drawColor(Color.rgb(r, g, b)); }
    public void drawPaint(Paint paint) { with(paint, sp -> c.drawPaint(sp)); }

    public void drawPoint(float x, float y, Paint paint) { with(paint, sp -> c.drawPoint(x, y, sp)); }
    public void drawPoints(float[] pts, int offset, int count, Paint paint) {
        float[] p = java.util.Arrays.copyOfRange(pts, offset, offset + (count & ~1));
        with(paint, sp -> c.drawPoints(p, sp));
    }
    public void drawPoints(float[] pts, Paint paint) { drawPoints(pts, 0, pts.length, paint); }
    public void drawLine(float startX, float startY, float stopX, float stopY, Paint paint) { with(paint, sp -> c.drawLine(startX, startY, stopX, stopY, sp)); }
    public void drawLines(float[] pts, int offset, int count, Paint paint) {
        float[] p = java.util.Arrays.copyOfRange(pts, offset, offset + (count & ~3));
        with(paint, sp -> c.drawLines(p, sp));
    }
    public void drawLines(float[] pts, Paint paint) { drawLines(pts, 0, pts.length, paint); }

    public void drawRect(RectF rect, Paint paint) { drawRect(rect.left, rect.top, rect.right, rect.bottom, paint); }
    public void drawRect(Rect rect, Paint paint) { drawRect(rect.left, rect.top, rect.right, rect.bottom, paint); }
    public void drawRect(float left, float top, float right, float bottom, Paint paint) { with(paint, sp -> c.drawRect(r(left, top, right, bottom), sp)); }
    public void drawOval(RectF oval, Paint paint) { drawOval(oval.left, oval.top, oval.right, oval.bottom, paint); }
    public void drawOval(float left, float top, float right, float bottom, Paint paint) { with(paint, sp -> c.drawOval(r(left, top, right, bottom), sp)); }
    public void drawCircle(float cx, float cy, float radius, Paint paint) { with(paint, sp -> c.drawCircle(cx, cy, radius, sp)); }
    public void drawArc(RectF oval, float startAngle, float sweepAngle, boolean useCenter, Paint paint) {
        drawArc(oval.left, oval.top, oval.right, oval.bottom, startAngle, sweepAngle, useCenter, paint);
    }
    public void drawArc(float left, float top, float right, float bottom, float startAngle, float sweepAngle, boolean useCenter, Paint paint) {
        with(paint, sp -> c.drawArc(left, top, right, bottom, startAngle, sweepAngle, useCenter, sp));
    }
    public void drawRoundRect(RectF rect, float rx, float ry, Paint paint) { drawRoundRect(rect.left, rect.top, rect.right, rect.bottom, rx, ry, paint); }
    public void drawRoundRect(float left, float top, float right, float bottom, float rx, float ry, Paint paint) {
        if (rx <= 0 || ry <= 0) { drawRect(left, top, right, bottom, paint); return; }
        with(paint, sp -> c.drawRRect(RRect.Companion.makeLTRB(Math.min(left, right), Math.min(top, bottom), Math.max(left, right), Math.max(top, bottom), rx, ry), sp));
    }
    public void drawDoubleRoundRect(RectF outer, float outerRx, float outerRy, RectF inner, float innerRx, float innerRy, Paint paint) {
        with(paint, sp -> c.drawDRRect(RRect.Companion.makeLTRB(outer.left, outer.top, outer.right, outer.bottom, outerRx, outerRy),
            RRect.Companion.makeLTRB(inner.left, inner.top, inner.right, inner.bottom, innerRx, innerRy), sp));
    }
    public void drawPath(Path path, Paint paint) { with(paint, sp -> c.drawPath(path.skia, sp)); }

    // ---- bitmaps
    public void drawBitmap(Bitmap bitmap, float left, float top, Paint paint) {
        org.jetbrains.skia.Image img = bitmap.image();
        with(paint, sp -> c.drawImageRect(img, r(0, 0, img.getWidth(), img.getHeight()), r(left, top, left + img.getWidth(), top + img.getHeight()), sampling(filters(paint)), sp, false));
    }
    public void drawBitmap(Bitmap bitmap, Rect src, RectF dst, Paint paint) {
        org.jetbrains.skia.Image img = bitmap.image();
        org.jetbrains.skia.Rect s = src == null ? r(0, 0, img.getWidth(), img.getHeight()) : r(src);
        with(paint, sp -> c.drawImageRect(img, s, r(dst), sampling(filters(paint)), sp, false));
    }
    public void drawBitmap(Bitmap bitmap, Rect src, Rect dst, Paint paint) { drawBitmap(bitmap, src, new RectF(dst), paint); }
    public void drawBitmap(Bitmap bitmap, Matrix matrix, Paint paint) {
        c.save();
        c.concat(matrix.toSkia());
        drawBitmap(bitmap, 0, 0, paint);
        c.restore();
    }
    public void drawBitmap(int[] colors, int offset, int stride, float x, float y, int width, int height, boolean hasAlpha, Paint paint) {
        Bitmap b = Bitmap.createBitmap(colors, offset, stride, width, height, Bitmap.Config.ARGB_8888);
        drawBitmap(b, x, y, paint);
        b.recycle();
    }

    // ---- pictures
    public void drawPicture(Picture picture) { picture.draw(this); }
    public void drawPicture(Picture picture, RectF dst) {
        save();
        translate(dst.left, dst.top);
        if (picture.getWidth() > 0 && picture.getHeight() > 0) scale(dst.width() / picture.getWidth(), dst.height() / picture.getHeight());
        drawPicture(picture);
        restore();
    }
    public void drawPicture(Picture picture, Rect dst) { drawPicture(picture, new RectF(dst)); }

    // ---- text
    public void drawText(String text, float x, float y, Paint paint) { drawText(text, 0, text.length(), x, y, paint); }
    public void drawText(String text, int start, int end, float x, float y, Paint paint) {
        if ((start | end | (end - start) | (text.length() - end)) < 0) throw new IndexOutOfBoundsException();
        String s = text.substring(start, end);
        float dx = 0;
        if (paint.getTextAlign() != Paint.Align.LEFT) {
            float w = TextShaper.advance(paint, s, 0, s.length());
            dx = paint.getTextAlign() == Paint.Align.CENTER ? -w / 2f : -w;
        }
        float fx = x + dx;
        with(paint, sp -> TextShaper.draw(c, s, fx, y, paint, sp));
    }
    public void drawText(CharSequence text, int start, int end, float x, float y, Paint paint) { drawText(text.toString(), start, end, x, y, paint); }
    public void drawText(char[] text, int index, int count, float x, float y, Paint paint) { drawText(new String(text, index, count), x, y, paint); }
    public void drawTextRun(CharSequence text, int start, int end, int contextStart, int contextEnd, float x, float y, boolean isRtl, Paint paint) {
        drawText(text.toString(), start, end, x, y, paint);
    }
    public void drawTextOnPath(String text, Path path, float hOffset, float vOffset, Paint paint) {
        PathMeasure pm = new PathMeasure(path, false);
        float[] pos = new float[2], tan = new float[2];
        float[] w = new float[text.length()];
        paint.getTextWidths(text, w);
        float d = hOffset;
        for (int i = 0; i < text.length(); i++) {
            if (w[i] == 0) continue;
            if (!pm.getPosTan(d + w[i] / 2f, pos, tan)) break;
            save();
            translate(pos[0], pos[1]);
            rotate((float) Math.toDegrees(Math.atan2(tan[1], tan[0])));
            Paint p = new Paint(paint); p.setTextAlign(Paint.Align.CENTER);
            drawText(String.valueOf(text.charAt(i)), 0, vOffset, p);
            restore();
            d += w[i];
        }
    }
}
