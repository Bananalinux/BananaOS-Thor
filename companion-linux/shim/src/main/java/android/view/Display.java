package android.view;

import android.graphics.Point;
import android.graphics.Rect;
import android.util.DisplayMetrics;

/** One display: the bottom screen the companion fills (or a test's configured one). */
public final class Display {
    public static final int DEFAULT_DISPLAY = 0, INVALID_DISPLAY = -1;
    public static final int FLAG_SECURE = 2, FLAG_PRESENTATION = 8, FLAG_PRIVATE = 4;
    public static final int STATE_UNKNOWN = 0, STATE_OFF = 1, STATE_ON = 2, STATE_DOZE = 3, STATE_DOZE_SUSPEND = 4, STATE_VR = 5, STATE_ON_SUSPEND = 6;

    public static final class Mode implements android.os.Parcelable {
        private final int id, w, h; private final float hz;
        public Mode(int id, int w, int h, float hz) { this.id = id; this.w = w; this.h = h; this.hz = hz; }
        public int getModeId() { return id; }
        public int getPhysicalWidth() { return w; }
        public int getPhysicalHeight() { return h; }
        public float getRefreshRate() { return hz; }
        public float[] getAlternativeRefreshRates() { return new float[0]; }
    }

    private final int id;
    private final String name;
    private int width, height;
    private float refresh;
    private final DisplayMetrics metrics;
    private int state = STATE_ON;
    private int flags;

    public Display(int id, String name, int width, int height, float refresh, DisplayMetrics metrics) {
        this.id = id; this.name = name; this.width = width; this.height = height; this.refresh = refresh; this.metrics = metrics;
    }

    public int getDisplayId() { return id; }
    public String getName() { return name; }
    public boolean isValid() { return true; }
    public int getFlags() { return flags; }
    public void setFlags(int f) { flags = f; }
    public int getState() { return state; }
    public void setState(int s) { state = s; }
    public float getRefreshRate() { return refresh; }
    public Mode getMode() { return new Mode(1, width, height, refresh); }
    public Mode[] getSupportedModes() { return new Mode[]{getMode()}; }
    public int getRotation() { return 0; }
    public void getSize(Point outSize) { outSize.set(width, height); }
    public void getRealSize(Point outSize) { outSize.set(width, height); }
    public void getRectSize(Rect outSize) { outSize.set(0, 0, width, height); }
    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public void getMetrics(DisplayMetrics out) { out.setTo(metrics); }
    public void getRealMetrics(DisplayMetrics out) { out.setTo(metrics); }
    /** the host resizes the display (the window changed size) */
    public void resize(int w, int h) { width = w; height = h; metrics.widthPixels = w; metrics.heightPixels = h; }
    @Override public String toString() { return "Display id " + id + ": " + name + " " + width + "x" + height + " " + refresh + "Hz"; }
}
