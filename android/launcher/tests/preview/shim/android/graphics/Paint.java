// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.Font;
import java.awt.font.FontRenderContext;
public class Paint {
    public static final int ANTI_ALIAS_FLAG = 1, FILTER_BITMAP_FLAG = 2;
    public enum Style { FILL, STROKE }
    public enum Cap { BUTT, ROUND }
    /** false: text widths estimated without Java2D (the allocation check: Java2D's own measuring allocates) */
    public static boolean realMetrics = true;
    static final FontRenderContext FRC = new FontRenderContext(null, true, true);
    int color = 0xFF000000; float size = 12, strokeWidth; Typeface tf = Typeface.DEFAULT; Style style = Style.FILL;
    Shader shader; Cap cap = Cap.BUTT;
    public Paint() { }
    public Paint(int flags) { }
    public void setColor(int c) { color = c; }
    public void setAlpha(int a) { color = (a << 24) | (color & 0xffffff); }
    public void setStyle(Style s) { style = s; }
    public void setStrokeWidth(float w) { strokeWidth = w; }
    public void setStrokeCap(Cap c) { cap = c; }
    public void setTextSize(float s) { size = s; }
    public float getTextSize() { return size; }
    public void setTypeface(Typeface t) { tf = t; }
    public Shader setShader(Shader s) { shader = s; return s; }
    Font font() { return tf.at(size); }
    public float measureText(String s) {
        if (!realMetrics) return s.length() * size * 0.5f;
        return (float) font().getStringBounds(s, FRC).getWidth();
    }
    public float measureText(String s, int start, int end) {
        if (!realMetrics) return (end - start) * size * 0.5f;
        return (float) font().getStringBounds(s, start, end, FRC).getWidth();
    }
    public int breakText(String s, boolean forwards, float max, float[] measured) {
        int n = 0;
        while (n < s.length() && measureText(s, 0, n + 1) <= max) n++;
        return n;
    }
}
