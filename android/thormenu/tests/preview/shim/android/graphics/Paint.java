// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.Font;
import java.awt.font.FontRenderContext;
public class Paint {
    public static final int ANTI_ALIAS_FLAG = 1;
    public enum Style { FILL, STROKE }
    /** false: text widths estimated without Java2D (the allocation check: Java2D's own measuring allocates) */
    public static boolean realMetrics = true;
    static final FontRenderContext FRC = new FontRenderContext(null, true, true);
    int color = 0xFF000000; float size = 12, strokeWidth; Typeface tf = Typeface.DEFAULT; Style style = Style.FILL;
    public Paint() { }
    public Paint(int flags) { }
    public void setColor(int c) { color = c; }
    public int getColor() { return color; }
    public Style getStyle() { return style; }
    public float getStrokeWidth() { return strokeWidth; }
    public void setStyle(Style s) { style = s; }
    public void setStrokeWidth(float w) { strokeWidth = w; }
    public void setTextSize(float s) { size = s; }
    public float getTextSize() { return size; }
    public void setTypeface(Typeface t) { tf = t; }
    Font font() { return tf.font.deriveFont(size); }
    public float measureText(String s, int start, int end) { return realMetrics ? measureText(s.substring(start, end)) : (end - start) * size * 0.5f; }
    public float measureText(String s) {
        if (!realMetrics) return s.length() * size * 0.5f;
        return (float) font().getStringBounds(s, FRC).getWidth();
    }
}
