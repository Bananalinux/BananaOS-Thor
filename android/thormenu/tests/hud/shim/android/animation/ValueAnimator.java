// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with
// Java2D, so its onDraw runs unchanged on the host (the films, the renders and the allocation check).
package android.animation;
public class ValueAnimator {
    public static float scale = 1f;
    public static float getDurationScale() { return scale; }
}
