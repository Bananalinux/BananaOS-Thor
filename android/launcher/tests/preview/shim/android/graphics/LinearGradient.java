// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.Color;
public class LinearGradient extends Shader {
    public LinearGradient(float x0, float y0, float x1, float y1, int[] colors, float[] stops, TileMode mode) {
        Color[] c = new Color[colors.length];
        for (int i = 0; i < c.length; i++) c[i] = new Color(colors[i], true);
        paint = new java.awt.LinearGradientPaint(x0, y0, x1, y1, stops, c);
    }
}
