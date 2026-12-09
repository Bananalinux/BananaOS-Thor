// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.content.res;
public class Resources {
    private final android.util.DisplayMetrics dm = new android.util.DisplayMetrics();
    private final Configuration cfg = new Configuration();
    public Resources(float density) { dm.density = density; }
    public android.util.DisplayMetrics getDisplayMetrics() { return dm; }
    public Configuration getConfiguration() { return cfg; }
}
