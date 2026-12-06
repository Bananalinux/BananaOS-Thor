// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
public class Shader {
    public enum TileMode { CLAMP }
    java.awt.Paint paint;
}
