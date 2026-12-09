// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.geom.Path2D;
public class Path {
    public enum Direction { CW, CCW }
    final Path2D.Float p = new Path2D.Float();
    public void reset() { p.reset(); }
    public void moveTo(float x, float y) { p.moveTo(x, y); }
    public void lineTo(float x, float y) { p.lineTo(x, y); }
    public void close() { p.closePath(); }
    public void addRoundRect(RectF r, float rx, float ry, Direction d) { round(r, rx, rx, rx, rx); }
    /** radii: x/y pairs for top-left, top-right, bottom-right, bottom-left (circular corners here) */
    public void addRoundRect(RectF r, float[] radii, Direction d) { round(r, radii[0], radii[2], radii[4], radii[6]); }
    // (cubic corners with the circle's constant, as Skia draws them)
    private void round(RectF r, float tl, float tr, float br, float bl) {
        float m = Math.min(r.right - r.left, r.bottom - r.top) / 2f, k = 0.44771525f;
        tl = Math.min(tl, m); tr = Math.min(tr, m); br = Math.min(br, m); bl = Math.min(bl, m);
        p.moveTo(r.left + tl, r.top);
        p.lineTo(r.right - tr, r.top);
        p.curveTo(r.right - tr * k, r.top, r.right, r.top + tr * k, r.right, r.top + tr);
        p.lineTo(r.right, r.bottom - br);
        p.curveTo(r.right, r.bottom - br * k, r.right - br * k, r.bottom, r.right - br, r.bottom);
        p.lineTo(r.left + bl, r.bottom);
        p.curveTo(r.left + bl * k, r.bottom, r.left, r.bottom - bl * k, r.left, r.bottom - bl);
        p.lineTo(r.left, r.top + tl);
        p.curveTo(r.left, r.top + tl * k, r.left + tl * k, r.top, r.left + tl, r.top);
        p.closePath();
    }
}
