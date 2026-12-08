// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with Java2D,
// so its onDraw runs unchanged on the host (the renders and the allocation check). g == null: nothing is drawn.
package android.graphics;
import java.awt.Font;
import java.awt.font.FontRenderContext;
public class Paint {
    public static final int ANTI_ALIAS_FLAG = 1;
    public enum Style { FILL, STROKE }
    /** false: widths estimated without Java2D (the allocation check: Java2D's own measuring allocates) */
    public static boolean realMetrics = true;
    static final FontRenderContext FRC = new FontRenderContext(null, true, true);
    int color = 0xFF000000; float size = 12, strokeWidth; Typeface tf = Typeface.DEFAULT; Style style = Style.FILL;
    private Font cached; private float cachedSize;
    public Paint(int flags) { }
    public void setColor(int c) { color = c; }
    public void setStyle(Style s) { style = s; }
    public void setStrokeWidth(float w) { strokeWidth = w; }
    public void setTextSize(float s) { size = s; }
    public void setTypeface(Typeface t) { tf = t; cached = null; }
    Font font() { if (cached == null || cachedSize != size) { cached = tf.font.deriveFont(size); cachedSize = size; } return cached; }
    public float measureText(char[] s, int start, int count) {
        if (!realMetrics) return count * size * 0.55f;
        return (float) font().getStringBounds(s, start, start + count, FRC).getWidth();
    }
}
