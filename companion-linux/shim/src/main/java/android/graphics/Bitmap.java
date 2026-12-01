package android.graphics;

import org.jetbrains.skia.ColorAlphaType;
import org.jetbrains.skia.ColorType;
import org.jetbrains.skia.EncodedImageFormat;
import org.jetbrains.skia.ImageInfo;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * android.graphics.Bitmap on a Skia raster bitmap of the same colour type (ARGB_8888 = N32 premultiplied, RGB_565, ALPHA_8...),
 * so drawing, getPixel and compress behave as Android's.
 */
public final class Bitmap implements android.os.Parcelable {
    public static final int DENSITY_NONE = 0;

    public enum Config {
        ALPHA_8(ColorType.ALPHA_8), RGB_565(ColorType.RGB_565), ARGB_4444(ColorType.ARGB_4444), ARGB_8888(ColorType.Companion.getN32()),
        RGBA_F16(ColorType.RGBA_F16), HARDWARE(ColorType.Companion.getN32()), RGBA_1010102(ColorType.RGBA_1010102);
        final ColorType skia;
        Config(ColorType t) { skia = t; }
    }

    public enum CompressFormat { JPEG, PNG, WEBP, WEBP_LOSSY, WEBP_LOSSLESS }

    org.jetbrains.skia.Bitmap skia;
    private Config config;
    private boolean mutable;
    private boolean recycled;
    private boolean hasAlpha;
    private int density = 160;
    /** bumped at every change of the pixels: the cached Skia image is remade after one */
    int generation;
    private org.jetbrains.skia.Image image;
    private int imageGeneration = -1;

    private Bitmap(int w, int h, Config config, boolean hasAlpha) {
        if (w <= 0 || h <= 0) throw new IllegalArgumentException("width and height must be > 0");
        this.config = config;
        this.hasAlpha = hasAlpha;
        this.mutable = config != Config.HARDWARE;
        skia = new org.jetbrains.skia.Bitmap();
        skia.allocPixels(info(w, h, config, hasAlpha));
        skia.erase(0);
    }

    Bitmap(org.jetbrains.skia.Bitmap skia, Config config, boolean mutable) {
        this.skia = skia; this.config = config; this.mutable = mutable;
        this.hasAlpha = skia.getAlphaType() != ColorAlphaType.OPAQUE;
    }

    private static ImageInfo info(int w, int h, Config c, boolean hasAlpha) {
        ColorAlphaType at = c == Config.RGB_565 ? ColorAlphaType.OPAQUE : ColorAlphaType.PREMUL;
        return new ImageInfo(w, h, c.skia, at, org.jetbrains.skia.ColorSpace.Companion.getSRGB());
    }

    void changed() { generation++; }
    void setImmutable() { mutable = false; }

    /** a Skia image of the current pixels (cached until they change) */
    public org.jetbrains.skia.Image image() {
        checkRecycled();
        if (image == null || imageGeneration != generation) {
            if (image != null) image.close();
            image = org.jetbrains.skia.Image.Companion.makeFromBitmap(skia);
            imageGeneration = generation;
        }
        return image;
    }

    /** the Skia bitmap (drawn into by Canvas) */
    public org.jetbrains.skia.Bitmap skia() { checkRecycled(); return skia; }

    private void checkRecycled() { if (recycled) throw new IllegalStateException("Can't call on a recycled bitmap"); }
    private void checkMutable() { if (!mutable) throw new IllegalStateException("Can't modify an immutable bitmap"); }

    // ---- creation
    public static Bitmap createBitmap(int width, int height, Config config) { return createBitmap(width, height, config, true); }
    public static Bitmap createBitmap(int width, int height, Config config, boolean hasAlpha) {
        if (config == Config.HARDWARE) throw new IllegalArgumentException("can't create mutable bitmap with Config.HARDWARE");
        return new Bitmap(width, height, config, hasAlpha);
    }
    public static Bitmap createBitmap(android.util.DisplayMetrics display, int width, int height, Config config) { return createBitmap(width, height, config); }

    public static Bitmap createBitmap(int[] colors, int width, int height, Config config) { return createBitmap(colors, 0, width, width, height, config); }
    public static Bitmap createBitmap(int[] colors, int offset, int stride, int width, int height, Config config) {
        Bitmap b = new Bitmap(width, height, config == Config.HARDWARE ? Config.ARGB_8888 : config, true);
        b.setPixels(colors, offset, stride, 0, 0, width, height);
        b.mutable = false;
        return b;
    }

    public static Bitmap createBitmap(Bitmap src) { return createBitmap(src, 0, 0, src.getWidth(), src.getHeight()); }
    public static Bitmap createBitmap(Bitmap source, int x, int y, int width, int height) { return createBitmap(source, x, y, width, height, null, false); }
    public static Bitmap createBitmap(Bitmap source, int x, int y, int width, int height, Matrix m, boolean filter) {
        if (x + width > source.getWidth()) throw new IllegalArgumentException("x + width must be <= bitmap.width()");
        if (y + height > source.getHeight()) throw new IllegalArgumentException("y + height must be <= bitmap.height()");
        if (!source.isMutable() && x == 0 && y == 0 && width == source.getWidth() && height == source.getHeight() && (m == null || m.isIdentity()))
            return source;
        Config c = source.config == Config.HARDWARE ? Config.ARGB_8888 : source.config;
        Bitmap b;
        Paint paint = null;
        Canvas canvas;
        RectF dst = new RectF(0, 0, width, height);
        if (m == null || m.isIdentity()) {
            b = new Bitmap(width, height, c, source.hasAlpha);
            canvas = new Canvas(b);
            canvas.translate(-x, -y);
        } else {
            RectF devr = new RectF();
            m.mapRect(devr, dst);
            int nw = Math.round(devr.width()), nh = Math.round(devr.height());
            boolean transformed = !m.rectStaysRect();
            if (transformed && c != Config.ARGB_8888 && c != Config.RGBA_F16) c = Config.ARGB_8888;
            b = new Bitmap(nw, nh, c, transformed || source.hasAlpha);
            paint = new Paint();
            paint.setFilterBitmap(filter);
            if (transformed) paint.setAntiAlias(true);
            canvas = new Canvas(b);
            canvas.translate(-devr.left, -devr.top);
            canvas.concat(m);
            canvas.translate(-x, -y);
        }
        b.density = source.density;
        Paint p = paint == null ? new Paint() : paint;
        p.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.SRC));
        canvas.drawBitmap(source, 0, 0, p);
        b.mutable = false;
        return b;
    }

    public static Bitmap createScaledBitmap(Bitmap src, int dstWidth, int dstHeight, boolean filter) {
        Matrix m = new Matrix();
        m.setScale(dstWidth / (float) src.getWidth(), dstHeight / (float) src.getHeight());
        return createBitmap(src, 0, 0, src.getWidth(), src.getHeight(), m, filter);
    }

    public Bitmap copy(Config config, boolean isMutable) {
        checkRecycled();
        if (config == Config.HARDWARE && isMutable) throw new IllegalArgumentException("Hardware bitmaps are always immutable");
        Config c = config == Config.HARDWARE ? Config.ARGB_8888 : config;
        Bitmap b = new Bitmap(getWidth(), getHeight(), c, hasAlpha);
        Canvas cv = new Canvas(b);
        Paint p = new Paint();
        p.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.SRC));
        cv.drawBitmap(this, 0, 0, p);
        b.config = config;
        b.mutable = isMutable && config != Config.HARDWARE;
        b.density = density;
        return b;
    }

    // ---- attributes
    public int getWidth() { return skia.getWidth(); }
    public int getHeight() { return skia.getHeight(); }
    public Config getConfig() { return config; }
    public final boolean isMutable() { return mutable; }
    public final boolean isRecycled() { return recycled; }
    public final boolean hasAlpha() { return hasAlpha; }
    public void setHasAlpha(boolean hasAlpha) { this.hasAlpha = hasAlpha; }
    public int getDensity() { return density; }
    public void setDensity(int density) { this.density = density; }
    public final int getRowBytes() { return skia.getRowBytes(); }
    public final int getByteCount() { return getRowBytes() * getHeight(); }
    public final int getAllocationByteCount() { return getByteCount(); }
    public int getGenerationId() { return generation; }
    public boolean isPremultiplied() { return config != Config.RGB_565 && config != Config.ALPHA_8; }
    public void prepareToDraw() {}
    public int getScaledWidth(int targetDensity) { return getWidth(); }
    public int getScaledHeight(int targetDensity) { return getHeight(); }

    public void recycle() {
        if (recycled) return;
        recycled = true;
        if (image != null) { image.close(); image = null; }
        skia.close();
    }

    /** reconfigure keeps the pixels' memory; here a new allocation (the companion only grows/shrinks scratch bitmaps) */
    public void reconfigure(int width, int height, Config config) {
        checkMutable();
        org.jetbrains.skia.Bitmap nb = new org.jetbrains.skia.Bitmap();
        nb.allocPixels(info(width, height, config, hasAlpha));
        nb.erase(0);
        skia.close();
        skia = nb;
        this.config = config;
        changed();
    }
    public void setWidth(int width) { reconfigure(width, getHeight(), config); }
    public void setHeight(int height) { reconfigure(getWidth(), height, config); }
    public void setConfig(Config config) { reconfigure(getWidth(), getHeight(), config); }

    // ---- pixels
    public void eraseColor(int c) { checkRecycled(); checkMutable(); skia.erase(config == Config.RGB_565 ? c | 0xFF000000 : c); changed(); }
    public void eraseColor(long color) { eraseColor(Color.toArgb(color)); }

    public int getPixel(int x, int y) {
        checkRecycled();
        if (x < 0 || y < 0 || x >= getWidth() || y >= getHeight()) throw new IllegalArgumentException("x and y must be inside the bitmap");
        if (config == Config.ALPHA_8) return Math.round(skia.getAlphaf(x, y) * 255f) << 24;
        return skia.getColor(x, y);
    }

    private static final ImageInfo unpremul(int w, int h) {
        return new ImageInfo(w, h, ColorType.BGRA_8888, ColorAlphaType.UNPREMUL, org.jetbrains.skia.ColorSpace.Companion.getSRGB());
    }

    public void getPixels(int[] pixels, int offset, int stride, int x, int y, int width, int height) {
        checkRecycled();
        if (width == 0 || height == 0) return;
        if (x < 0 || y < 0 || x + width > getWidth() || y + height > getHeight()) throw new IllegalArgumentException("x + width must be <= bitmap.width()");
        if (config == Config.ALPHA_8) {
            for (int r = 0; r < height; r++) for (int c = 0; c < width; c++) pixels[offset + r * stride + c] = getPixel(x + c, y + r);
            return;
        }
        byte[] bytes = skia.readPixels(unpremul(width, height), width * 4L == 0 ? 0 : width * 4, x, y);
        if (bytes == null) throw new IllegalStateException("readPixels failed");
        ByteBuffer bb = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
        for (int r = 0; r < height; r++) {
            int base = offset + r * stride;
            for (int c = 0; c < width; c++) pixels[base + c] = bb.getInt((r * width + c) * 4);
        }
    }

    public void setPixel(int x, int y, int color) {
        checkRecycled(); checkMutable();
        if (x < 0 || y < 0 || x >= getWidth() || y >= getHeight()) throw new IllegalArgumentException("x and y must be inside the bitmap");
        setPixels(new int[]{color}, 0, 1, x, y, 1, 1);
    }

    public void setPixels(int[] pixels, int offset, int stride, int x, int y, int width, int height) {
        checkRecycled();
        if (width == 0 || height == 0) return;
        byte[] bytes = new byte[width * height * 4];
        ByteBuffer bb = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
        for (int r = 0; r < height; r++) for (int c = 0; c < width; c++) {
            int px = pixels[offset + r * stride + c];
            if (config == Config.RGB_565) px |= 0xFF000000;
            bb.putInt((r * width + c) * 4, px);
        }
        org.jetbrains.skia.Bitmap src = new org.jetbrains.skia.Bitmap();
        src.installPixels(unpremul(width, height), bytes, width * 4);
        try (org.jetbrains.skia.Canvas c = new org.jetbrains.skia.Canvas(skia, new org.jetbrains.skia.SurfaceProps())) {
            c.writePixels(src, x, y);
        }
        src.close();
        changed();
    }

    public void copyPixelsToBuffer(java.nio.Buffer dst) {
        int[] px = new int[getWidth() * getHeight()];
        getPixels(px, 0, getWidth(), 0, 0, getWidth(), getHeight());
        ByteBuffer out = (ByteBuffer) dst;
        // Android's ARGB_8888 memory order is R, G, B, A (premultiplied)
        for (int c : px) {
            int a = c >>> 24;
            int r = ((c >> 16) & 0xFF) * a / 255, g = ((c >> 8) & 0xFF) * a / 255, b = (c & 0xFF) * a / 255;
            out.put((byte) r).put((byte) g).put((byte) b).put((byte) a);
        }
    }

    public boolean sameAs(Bitmap other) {
        if (this == other) return true;
        if (other == null || getWidth() != other.getWidth() || getHeight() != other.getHeight() || config != other.config) return false;
        int[] a = new int[getWidth() * getHeight()], b = new int[a.length];
        getPixels(a, 0, getWidth(), 0, 0, getWidth(), getHeight());
        other.getPixels(b, 0, getWidth(), 0, 0, getWidth(), getHeight());
        return java.util.Arrays.equals(a, b);
    }

    public Bitmap extractAlpha() {
        Bitmap b = new Bitmap(getWidth(), getHeight(), Config.ALPHA_8, true);
        Canvas c = new Canvas(b);
        c.drawBitmap(this, 0, 0, null);
        return b;
    }

    public boolean compress(CompressFormat format, int quality, OutputStream stream) {
        checkRecycled();
        if (quality < 0 || quality > 100) throw new IllegalArgumentException("quality must be 0..100");
        EncodedImageFormat f = switch (format) { case JPEG -> EncodedImageFormat.JPEG; case PNG -> EncodedImageFormat.PNG; default -> EncodedImageFormat.WEBP; };
        org.jetbrains.skia.Data d = image().encodeToData(f, quality);
        if (d == null) return false;
        try {
            stream.write(d.getBytes());
            return true;
        } catch (IOException e) {
            return false;
        } finally { d.close(); }
    }
}
