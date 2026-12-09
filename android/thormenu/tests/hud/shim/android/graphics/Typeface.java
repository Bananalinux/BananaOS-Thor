// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with Java2D,
// so its onDraw runs unchanged on the host (the renders and the allocation check). g == null: nothing is drawn.
package android.graphics;
import java.awt.Font;
public class Typeface {
    public static final int NORMAL = 0;
    static Font load(String f) {
        if (f == null || f.isEmpty()) return new Font(Font.SANS_SERIF, Font.PLAIN, 1);
        try { return Font.createFont(Font.TRUETYPE_FONT, new java.io.File(f)); } catch (Exception e) { throw new RuntimeException(e); }
    }
    public static final Typeface DEFAULT = new Typeface(load(System.getProperty("font.regular")));
    static final Typeface MEDIUM = new Typeface(load(System.getProperty("font.medium")));
    final Font font;
    Typeface(Font f) { font = f; }
    public static Typeface create(String family, int style) { return "sans-serif-medium".equals(family) ? MEDIUM : DEFAULT; }
}
