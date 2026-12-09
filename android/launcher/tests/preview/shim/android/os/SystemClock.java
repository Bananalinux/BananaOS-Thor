// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.os;
public final class SystemClock {
    /** the host's clock, in nanoseconds: the driver moves it */
    public static long now;
    public static long elapsedRealtimeNanos() { return now; }
}
