// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with Java2D,
// so its onDraw runs unchanged on the host (the renders and the allocation check). g == null: nothing is drawn.
package android.graphics;
import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.geom.Rectangle2D;
import java.awt.geom.RoundRectangle2D;
public class Canvas {
    public final Graphics2D g;
    public int calls;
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
    public void drawRect(float l, float t, float r, float b, Paint p) {
        if (!paint(p)) return;
        Rectangle2D.Float s = new Rectangle2D.Float(l, t, r - l, b - t);
        if (p.style == Paint.Style.STROKE) g.draw(s); else g.fill(s);
    }
    public void drawRoundRect(RectF r, float rx, float ry, Paint p) {
        if (!paint(p)) return;
        RoundRectangle2D.Float s = new RoundRectangle2D.Float(r.left, r.top, r.right - r.left, r.bottom - r.top, 2 * rx, 2 * ry);
        if (p.style == Paint.Style.STROKE) g.draw(s); else g.fill(s);
    }
    public void drawText(char[] s, int start, int count, float x, float y, Paint p) {
        if (paint(p)) { g.setFont(p.font()); g.drawString(new String(s, start, count), x, y); }
    }
}
