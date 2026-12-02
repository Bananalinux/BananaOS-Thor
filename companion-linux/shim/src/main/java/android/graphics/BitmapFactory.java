package android.graphics;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileDescriptor;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;

/** android.graphics.BitmapFactory on Skia's codecs (PNG, JPEG, WebP, GIF, BMP: the ones Android's Skia decodes). */
public class BitmapFactory {
    public BitmapFactory() {}

    public static class Options {
        public boolean inJustDecodeBounds;
        public boolean inMutable;
        public Bitmap.Config inPreferredConfig = Bitmap.Config.ARGB_8888;
        public int inSampleSize;
        public boolean inScaled = true;
        public boolean inPremultiplied = true;
        public int inDensity, inTargetDensity, inScreenDensity;
        public Bitmap inBitmap;
        public int outWidth;
        public int outHeight;
        public String outMimeType;
        public Bitmap.Config outConfig;
        public Options() {}
    }

    public static Bitmap decodeByteArray(byte[] data, int offset, int length, Options opts) {
        if ((offset | length) < 0 || data.length < offset + length) throw new ArrayIndexOutOfBoundsException();
        byte[] bytes = (offset == 0 && length == data.length) ? data : java.util.Arrays.copyOfRange(data, offset, offset + length);
        return decode(bytes, opts);
    }
    public static Bitmap decodeByteArray(byte[] data, int offset, int length) { return decodeByteArray(data, offset, length, null); }

    public static Bitmap decodeFile(String pathName, Options opts) {
        try { return decode(Files.readAllBytes(new File(pathName).toPath()), opts); }
        catch (IOException | RuntimeException e) { return null; }
    }
    public static Bitmap decodeFile(String pathName) { return decodeFile(pathName, null); }

    public static Bitmap decodeStream(InputStream is, Rect outPadding, Options opts) {
        if (is == null) return null;
        try {
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            is.transferTo(bo);
            return decode(bo.toByteArray(), opts);
        } catch (IOException e) { return null; }
    }
    public static Bitmap decodeStream(InputStream is) { return decodeStream(is, null, null); }
    public static Bitmap decodeFileDescriptor(FileDescriptor fd) { return null; }

    private static Bitmap decode(byte[] bytes, Options opts) {
        org.jetbrains.skia.Image img;
        try { img = org.jetbrains.skia.Image.Companion.makeFromEncoded(bytes); }
        catch (RuntimeException e) {
            if (opts != null) { opts.outWidth = -1; opts.outHeight = -1; }
            return null;
        }
        try {
            int sample = opts == null || opts.inSampleSize <= 1 ? 1 : Integer.highestOneBit(opts.inSampleSize);
            int w = img.getWidth(), h = img.getHeight();
            int ow = sample > 1 ? (w + sample - 1) / sample : w, oh = sample > 1 ? (h + sample - 1) / sample : h;
            boolean opaque = img.getImageInfo().getColorAlphaType() == org.jetbrains.skia.ColorAlphaType.OPAQUE;
            Bitmap.Config want = opts == null || opts.inPreferredConfig == null ? Bitmap.Config.ARGB_8888 : opts.inPreferredConfig;
            // Android gives RGB_565 only to a picture without alpha; HARDWARE becomes an immutable ARGB_8888 here
            Bitmap.Config c = want == Bitmap.Config.RGB_565 && !opaque ? Bitmap.Config.ARGB_8888 : want == Bitmap.Config.HARDWARE ? Bitmap.Config.ARGB_8888 : want;
            if (c == Bitmap.Config.ALPHA_8 || c == Bitmap.Config.ARGB_4444) c = Bitmap.Config.ARGB_8888;
            if (opts != null) {
                opts.outWidth = ow; opts.outHeight = oh; opts.outConfig = c;
                opts.outMimeType = mime(bytes);
                if (opts.inJustDecodeBounds) return null;
            }
            Bitmap b = Bitmap.createBitmap(ow, oh, c, !opaque);
            Canvas cv = new Canvas(b);
            Paint p = new Paint();
            p.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.SRC));
            org.jetbrains.skia.Paint sp = p.toSkia();
            cv.skia().drawImageRect(img, org.jetbrains.skia.Rect.Companion.makeWH(w, h), org.jetbrains.skia.Rect.Companion.makeWH(ow, oh),
                sample > 1 ? Canvas.sampling(true) : Canvas.sampling(false), sp, true);
            sp.close();
            b.changed();
            if (opts == null || !opts.inMutable) b.setImmutable();
            if (want == Bitmap.Config.HARDWARE) b.setImmutable();
            return b;
        } finally { img.close(); }
    }

    private static String mime(byte[] b) {
        if (b.length > 4 && (b[0] & 0xFF) == 0x89 && b[1] == 'P') return "image/png";
        if (b.length > 3 && (b[0] & 0xFF) == 0xFF && (b[1] & 0xFF) == 0xD8) return "image/jpeg";
        if (b.length > 12 && b[0] == 'R' && b[8] == 'W') return "image/webp";
        if (b.length > 3 && b[0] == 'G' && b[1] == 'I') return "image/gif";
        if (b.length > 2 && b[0] == 'B' && b[1] == 'M') return "image/bmp";
        return null;
    }
}
