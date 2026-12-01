package android.graphics;

import java.util.HashMap;
import java.util.Locale;

/** android.graphics.Color: the int-colour helpers (AOSP semantics, including parseColor's names and HSV conversion). */
public class Color {
    public static final int BLACK = 0xFF000000;
    public static final int DKGRAY = 0xFF444444;
    public static final int GRAY = 0xFF888888;
    public static final int LTGRAY = 0xFFCCCCCC;
    public static final int WHITE = 0xFFFFFFFF;
    public static final int RED = 0xFFFF0000;
    public static final int GREEN = 0xFF00FF00;
    public static final int BLUE = 0xFF0000FF;
    public static final int YELLOW = 0xFFFFFF00;
    public static final int CYAN = 0xFF00FFFF;
    public static final int MAGENTA = 0xFFFF00FF;
    public static final int TRANSPARENT = 0;

    public Color() {}

    public static int alpha(int color) { return color >>> 24; }
    public static int red(int color) { return (color >> 16) & 0xFF; }
    public static int green(int color) { return (color >> 8) & 0xFF; }
    public static int blue(int color) { return color & 0xFF; }
    public static int rgb(int red, int green, int blue) { return 0xff000000 | (red << 16) | (green << 8) | blue; }
    public static int argb(int alpha, int red, int green, int blue) { return (alpha << 24) | (red << 16) | (green << 8) | blue; }
    public static int rgb(float red, float green, float blue) {
        return 0xff000000 | ((int) (red * 255.0f + 0.5f) << 16) | ((int) (green * 255.0f + 0.5f) << 8) | (int) (blue * 255.0f + 0.5f);
    }
    public static int argb(float alpha, float red, float green, float blue) {
        return ((int) (alpha * 255.0f + 0.5f) << 24) | ((int) (red * 255.0f + 0.5f) << 16) | ((int) (green * 255.0f + 0.5f) << 8) | (int) (blue * 255.0f + 0.5f);
    }
    /** A packed long colour in sRGB (the form Paint.setColor(long) gets from Color.pack): its int ARGB. */
    public static int toArgb(long color) {
        if ((color & 0x3fL) == 0) return (int) (color >> 32);
        float r = half((short) ((color >> 48) & 0xffff)), g = half((short) ((color >> 32) & 0xffff)), b = half((short) ((color >> 16) & 0xffff));
        float a = ((color >> 6) & 0x3ff) / 1023.0f;
        return argb(a, clamp(r), clamp(g), clamp(b));
    }
    public static long pack(int color) { return (color & 0xffffffffL) << 32; }
    private static float clamp(float v) { return Math.max(0f, Math.min(1f, v)); }
    private static float half(short h) { return Float.float16ToFloat(h); }

    public static int parseColor(String colorString) {
        if (colorString.charAt(0) == '#') {
            long color = Long.parseLong(colorString.substring(1), 16);
            if (colorString.length() == 7) color |= 0x00000000ff000000L;
            else if (colorString.length() != 9) throw new IllegalArgumentException("Unknown color");
            return (int) color;
        } else {
            Integer color = NAMES.get(colorString.toLowerCase(Locale.ROOT));
            if (color != null) return color;
        }
        throw new IllegalArgumentException("Unknown color");
    }

    public static void RGBToHSV(int red, int green, int blue, float[] hsv) {
        // SkRGBToHSV
        int min = Math.min(red, Math.min(green, blue)), max = Math.max(red, Math.max(green, blue));
        int delta = max - min;
        float v = max / 255f;
        if (delta == 0) { hsv[0] = 0; hsv[1] = 0; hsv[2] = v; return; }
        float s = (float) delta / max;
        float h;
        if (red == max) h = (float) (green - blue) / delta;
        else if (green == max) h = 2.0f + (float) (blue - red) / delta;
        else h = 4.0f + (float) (red - green) / delta;
        h *= 60;
        if (h < 0) h += 360f;
        hsv[0] = h; hsv[1] = s; hsv[2] = v;
    }

    public static void colorToHSV(int color, float[] hsv) { RGBToHSV(red(color), green(color), blue(color), hsv); }

    public static int HSVToColor(float[] hsv) { return HSVToColor(0xFF, hsv); }

    public static int HSVToColor(int alpha, float[] hsv) {
        // SkHSVToColor
        float s = Math.max(0f, Math.min(1f, hsv[1])), v = Math.max(0f, Math.min(1f, hsv[2]));
        int vb = Math.round(v * 255);
        if (s <= 1f / 1024) return argb(alpha, vb, vb, vb);
        float hx = (hsv[0] < 0 || hsv[0] >= 360f) ? 0 : hsv[0] / 60f;
        float w = (float) Math.floor(hx);
        float f = hx - w;
        int p = Math.round((1f - s) * v * 255);
        int q = Math.round((1f - (s * f)) * v * 255);
        int t = Math.round((1f - (s * (1f - f))) * v * 255);
        int r, g, b;
        switch ((int) w) {
            case 0: r = vb; g = t; b = p; break;
            case 1: r = q; g = vb; b = p; break;
            case 2: r = p; g = vb; b = t; break;
            case 3: r = p; g = q; b = vb; break;
            case 4: r = t; g = p; b = vb; break;
            default: r = vb; g = p; b = q; break;
        }
        return argb(alpha, r, g, b);
    }

    private static final HashMap<String, Integer> NAMES = new HashMap<>();
    static {
        NAMES.put("black", BLACK); NAMES.put("darkgray", DKGRAY); NAMES.put("gray", GRAY); NAMES.put("lightgray", LTGRAY);
        NAMES.put("white", WHITE); NAMES.put("red", RED); NAMES.put("green", GREEN); NAMES.put("blue", BLUE);
        NAMES.put("yellow", YELLOW); NAMES.put("cyan", CYAN); NAMES.put("magenta", MAGENTA); NAMES.put("aqua", 0xFF00FFFF);
        NAMES.put("fuchsia", 0xFFFF00FF); NAMES.put("darkgrey", DKGRAY); NAMES.put("grey", GRAY); NAMES.put("lightgrey", LTGRAY);
        NAMES.put("lime", 0xFF00FF00); NAMES.put("maroon", 0xFF800000); NAMES.put("navy", 0xFF000080); NAMES.put("olive", 0xFF808000);
        NAMES.put("purple", 0xFF800080); NAMES.put("silver", 0xFFC0C0C0); NAMES.put("teal", 0xFF008080);
    }
}
