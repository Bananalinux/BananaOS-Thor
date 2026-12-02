package android.util;

public class DisplayMetrics {
    public static final int DENSITY_LOW = 120, DENSITY_MEDIUM = 160, DENSITY_DEFAULT = 160, DENSITY_TV = 213, DENSITY_HIGH = 240,
        DENSITY_XHIGH = 320, DENSITY_XXHIGH = 480, DENSITY_XXXHIGH = 640;
    public int widthPixels, heightPixels;
    public float density, scaledDensity, xdpi, ydpi;
    public int densityDpi;

    public DisplayMetrics() {}

    public void setTo(DisplayMetrics o) {
        widthPixels = o.widthPixels; heightPixels = o.heightPixels; density = o.density; scaledDensity = o.scaledDensity;
        xdpi = o.xdpi; ydpi = o.ydpi; densityDpi = o.densityDpi;
    }

    public void setToDefaults() {
        widthPixels = 0; heightPixels = 0; density = 1f; densityDpi = 160; scaledDensity = 1f; xdpi = 160; ydpi = 160;
    }

    @Override public String toString() {
        return "DisplayMetrics{density=" + density + ", width=" + widthPixels + ", height=" + heightPixels + ", scaledDensity=" + scaledDensity + ", xdpi=" + xdpi + ", ydpi=" + ydpi + "}";
    }
}
