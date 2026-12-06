// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.geom.Path2D;
public class Path {
    public enum Direction { CW, CCW }
    final Path2D.Float p = new Path2D.Float();
    public void reset() { p.reset(); }
    /** radii: x/y pairs for top-left, top-right, bottom-right, bottom-left (circular corners here) */
    public void addRoundRect(RectF r, float[] radii, Direction d) {
        float tl = radii[0], tr = radii[2], br = radii[4], bl = radii[6];
        p.moveTo(r.left + tl, r.top);
        p.lineTo(r.right - tr, r.top);
        p.quadTo(r.right, r.top, r.right, r.top + tr);
        p.lineTo(r.right, r.bottom - br);
        p.quadTo(r.right, r.bottom, r.right - br, r.bottom);
        p.lineTo(r.left + bl, r.bottom);
        p.quadTo(r.left, r.bottom, r.left, r.bottom - bl);
        p.lineTo(r.left, r.top + tl);
        p.quadTo(r.left, r.top, r.left + tl, r.top);
        p.closePath();
    }
}
