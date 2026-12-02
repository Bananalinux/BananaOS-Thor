package android.graphics;

import android.shim.Fonts;

import java.io.File;

/**
 * android.graphics.Typeface: a Skia typeface plus the style Android asked for. A style the font has no face for is faked as
 * Minikin does (bold: emboldened outlines, italic: a -0.25 skew).
 */
public class Typeface {
    public static final int NORMAL = 0, BOLD = 1, ITALIC = 2, BOLD_ITALIC = 3;

    public static final Typeface DEFAULT;
    public static final Typeface DEFAULT_BOLD;
    public static final Typeface SANS_SERIF;
    public static final Typeface SERIF;
    public static final Typeface MONOSPACE;

    /** the family this face belongs to ("sans-serif", "serif", "monospace", or a file) */
    final String family;
    final File file;
    final int style;
    final int weight;
    final org.jetbrains.skia.Typeface skia;
    final boolean fakeBold, fakeItalic;

    private Typeface(String family, File file, int weight, boolean italic) {
        this.family = family; this.file = file; this.weight = weight;
        this.style = (weight >= 600 ? BOLD : 0) | (italic ? ITALIC : 0);
        Fonts.Face face = file != null ? Fonts.fromFile(file) : Fonts.match(family, weight, italic);
        this.skia = face.typeface;
        this.fakeBold = weight >= 600 && face.weight < 600;
        this.fakeItalic = italic && !face.italic;
    }

    static {
        DEFAULT = new Typeface("sans-serif", null, 400, false);
        DEFAULT_BOLD = new Typeface("sans-serif", null, 700, false);
        SANS_SERIF = new Typeface("sans-serif", null, 400, false);
        SERIF = new Typeface("serif", null, 400, false);
        MONOSPACE = new Typeface("monospace", null, 400, false);
    }

    public int getStyle() { return style; }
    public final boolean isBold() { return (style & BOLD) != 0; }
    public final boolean isItalic() { return (style & ITALIC) != 0; }
    public int getWeight() { return weight; }

    /** the Skia face drawn with, and whether Minikin would fake bold / italic */
    public org.jetbrains.skia.Typeface skia() { return skia; }
    boolean fakeBold() { return fakeBold; }
    boolean fakeItalic() { return fakeItalic; }

    public static Typeface create(String familyName, int style) {
        String fam = familyName == null ? "sans-serif" : familyName;
        int w = 400;
        switch (fam) {
            case "sans-serif-thin": fam = "sans-serif"; w = 100; break;
            case "sans-serif-light": fam = "sans-serif"; w = 300; break;
            case "sans-serif-medium": fam = "sans-serif"; w = 500; break;
            case "sans-serif-black": fam = "sans-serif"; w = 900; break;
            case "sans-serif-condensed": fam = "sans-serif-condensed"; break;
            default: break;
        }
        if ((style & BOLD) != 0) w = Math.min(1000, w + 300);
        return new Typeface(fam, null, w, (style & ITALIC) != 0);
    }

    public static Typeface create(Typeface family, int style) {
        if (family == null) family = DEFAULT;
        if (family.style == style) return family;
        if (family.file != null) return new Typeface(family.family, family.file, (style & BOLD) != 0 ? 700 : 400, (style & ITALIC) != 0);
        int base = family.weight >= 600 && family.weight - 300 >= 100 ? family.weight - 300 : family.weight;
        int w = (style & BOLD) != 0 ? Math.min(1000, base + 300) : base;
        return new Typeface(family.family, null, w, (style & ITALIC) != 0);
    }

    public static Typeface create(Typeface family, int weight, boolean italic) {
        if (family == null) family = DEFAULT;
        return new Typeface(family.family, family.file, weight, italic);
    }

    public static Typeface defaultFromStyle(int style) { return create(DEFAULT, style); }

    public static Typeface createFromFile(File file) {
        if (!file.canRead()) throw new RuntimeException("Font asset not found " + file.getPath());
        return new Typeface("file:" + file.getPath(), file, 400, false);
    }
    public static Typeface createFromFile(String path) { return createFromFile(new File(path)); }
}
