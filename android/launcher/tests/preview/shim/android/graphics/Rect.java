// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
public class Rect {
    public int left, top, right, bottom;
    public void set(int l, int t, int r, int b) { left = l; top = t; right = r; bottom = b; }
}
