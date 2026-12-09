// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.*;
import java.awt.geom.*;
public class Canvas {
    /** null: count calls only, draw nothing (the allocation check) */
    public final Graphics2D g;
    public int calls;
    private final Shape[] clips = new Shape[16];
    private final AffineTransform[] xf = new AffineTransform[16];
    private int depth;
    public Canvas(Graphics2D g) {
        this.g = g;
        if (g == null) return;
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        g.setRenderingHint(RenderingHints.KEY_FRACTIONALMETRICS, RenderingHints.VALUE_FRACTIONALMETRICS_ON);
        g.setRenderingHint(RenderingHints.KEY_STROKE_CONTROL, RenderingHints.VALUE_STROKE_PURE);
    }
    private boolean paint(Paint p) {
        calls++;
        if (g == null) return false;
        g.setColor(new Color(p.color, true));
        if (p.style == Paint.Style.STROKE) g.setStroke(new BasicStroke(p.strokeWidth));
        return true;
    }
    private void draw(Shape s, Paint p) { if (p.style == Paint.Style.STROKE) g.draw(s); else g.fill(s); }
    public void drawRect(float l, float t, float r, float b, Paint p) { if (paint(p)) draw(new Rectangle2D.Float(l, t, r - l, b - t), p); }
    public void drawRoundRect(RectF r, float rx, float ry, Paint p) {
        if (paint(p)) draw(new RoundRectangle2D.Float(r.left, r.top, r.right - r.left, r.bottom - r.top, 2 * rx, 2 * ry), p);
    }
    public void drawCircle(float cx, float cy, float rad, Paint p) { if (paint(p)) draw(new Ellipse2D.Float(cx - rad, cy - rad, 2 * rad, 2 * rad), p); }
    public void drawLine(float x0, float y0, float x1, float y1, Paint p) { if (paint(p)) g.draw(new Line2D.Float(x0, y0, x1, y1)); }
    public void drawPath(Path path, Paint p) { if (paint(p)) draw(path.p, p); }
    public void drawText(String s, int start, int end, float x, float y, Paint p) { if (paint(p)) drawText(s.substring(start, end), x, y, p); }
    public void drawText(String s, float x, float y, Paint p) { if (paint(p)) { g.setFont(p.font()); g.drawString(s, x, y); } }
    public int save() {
        if (g != null) { clips[depth] = g.getClip(); xf[depth] = g.getTransform(); }
        return ++depth;
    }
    public void restore() {
        depth--;
        if (g != null) { g.setTransform(xf[depth]); g.setClip(clips[depth]); }
    }
    public void translate(float dx, float dy) { if (g != null) g.translate(dx, dy); }
    public void scale(float sx, float sy, float px, float py) {
        if (g == null) return;
        g.translate(px, py);
        g.scale(sx, sy);
        g.translate(-px, -py);
    }
    public boolean clipPath(Path path) { if (g != null) g.clip(path.p); return true; }
    public boolean clipRect(float l, float t, float r, float b) { if (g != null) g.clip(new Rectangle2D.Float(l, t, r - l, b - t)); return true; }
}
