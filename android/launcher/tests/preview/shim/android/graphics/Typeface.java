// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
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
    public static final Typeface DEFAULT_BOLD = MEDIUM;
    final Font font;
    private Font sized;
    Typeface(Font f) { font = f; }
    /** the font at a size (the last one is kept: a render asks for few sizes in a row) */
    Font at(float size) {
        if (sized == null || sized.getSize2D() != size) sized = font.deriveFont(size);
        return sized;
    }
    public static Typeface create(String family, int style) { return "sans-serif-medium".equals(family) ? MEDIUM : DEFAULT; }
}
