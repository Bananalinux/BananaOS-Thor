// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with
// Java2D, so its onDraw runs unchanged on the host (the films, the renders and the allocation check).
package android.os;
public final class SystemClock {
    /** the host's clock: set by the caller (a frame time), so a render is the same every time */
    public static long now = 1_000_000;
    public static long uptimeMillis() { return now; }
}
