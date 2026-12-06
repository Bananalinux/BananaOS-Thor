// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.animation;
public class ValueAnimator {
    public static float scale = 1f;
    public static float getDurationScale() { return scale; }
}
