// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.os;
public final class Build {
    public static final class VERSION { public static int SDK_INT = 37; }
}
