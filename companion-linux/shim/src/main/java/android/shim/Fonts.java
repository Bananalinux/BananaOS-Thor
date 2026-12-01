package android.shim;

import org.jetbrains.skia.FontMgr;
import org.jetbrains.skia.FontStyle;
import org.jetbrains.skia.Typeface;

import java.io.File;
import java.util.HashMap;
import java.util.Map;

/**
 * The system fonts Android would use: Roboto for sans-serif (Android's default), Noto Serif for serif, Droid Sans Mono for
 * monospace. They are read from the font directory (-Ddsf.fonts, $DSF_FONTS, else ./fonts or companion-linux/fonts, filled by
 * fetch-fonts.sh); a missing file falls back to whatever the OS's font manager has for the family.
 */
public final class Fonts {
    private Fonts() {}

    public static final class Face {
        public final Typeface typeface;
        public final int weight;
        public final boolean italic;
        Face(Typeface t, int weight, boolean italic) { this.typeface = t; this.weight = weight; this.italic = italic; }
    }

    private static final Map<String, Face> cache = new HashMap<>();

    public static File dir() {
        String d = System.getProperty("dsf.fonts");
        if (d == null) d = System.getenv("DSF_FONTS");
        if (d != null) return new File(d);
        for (String c : new String[]{"fonts", "companion-linux/fonts", "../fonts", "../../fonts"}) {
            File f = new File(c);
            if (new File(f, "Roboto-Regular.ttf").isFile()) return f;
        }
        return new File("fonts");
    }

    /** Android's fonts.xml, reduced to what the companion asks for: weight -> file */
    private static String file(String family, int weight, boolean italic) {
        switch (family) {
            case "serif": return weight >= 600 ? (italic ? "NotoSerif-BoldItalic.ttf" : "NotoSerif-Bold.ttf") : (italic ? "NotoSerif-Italic.ttf" : "NotoSerif-Regular.ttf");
            case "monospace": return "DroidSansMono.ttf";
            default: {
                String w = weight >= 850 ? "Black" : weight >= 650 ? "Bold" : weight >= 550 ? "Medium" : weight >= 350 ? "Regular" : weight >= 250 ? "Light" : "Thin";
                if (family.equals("sans-serif-condensed")) return "RobotoCondensed-" + (weight >= 600 ? "Bold" : "Regular") + (italic ? "Italic" : "") + ".ttf";
                return "Roboto-" + (italic ? (w.equals("Regular") ? "Italic" : w + "Italic") : w) + ".ttf";
            }
        }
    }

    public static synchronized Face match(String family, int weight, boolean italic) {
        String key = family + "/" + weight + "/" + italic;
        Face f = cache.get(key);
        if (f != null) return f;
        // the file for this exact style, else the regular file (Minikin then fakes the style)
        String exact = file(family, weight, italic);
        f = load(new File(dir(), exact), weight, italic);
        if (f == null && italic) f = load(new File(dir(), file(family, weight, false)), weight, false);
        if (f == null && weight != 400) f = load(new File(dir(), file(family, 400, false)), 400, false);
        if (f == null) {
            String sys = family.equals("serif") ? "serif" : family.equals("monospace") ? "monospace" : "Roboto";
            Typeface t = FontMgr.Companion.getDefault().matchFamilyStyle(sys, new FontStyle(weight, 5, italic ? org.jetbrains.skia.FontSlant.ITALIC : org.jetbrains.skia.FontSlant.UPRIGHT));
            if (t == null) t = FontMgr.Companion.getDefault().matchFamilyStyle(null, FontStyle.Companion.getNORMAL());
            if (t == null) t = Typeface.Companion.makeEmpty();
            f = new Face(t, t.getFontStyle().getWeight(), t.getFontStyle().getSlant() != org.jetbrains.skia.FontSlant.UPRIGHT);
        }
        cache.put(key, f);
        return f;
    }

    private static Face load(File file, int weight, boolean italic) {
        if (!file.isFile()) return null;
        Typeface t = FontMgr.Companion.getDefault().makeFromFile(file.getPath(), 0);
        if (t == null) return null;
        String n = file.getName();
        int w = n.contains("Black") ? 900 : n.contains("Bold") ? 700 : n.contains("Medium") ? 500 : n.contains("Light") ? 300 : n.contains("Thin") ? 100 : 400;
        return new Face(t, w, n.contains("Italic"));
    }

    public static synchronized Face fromFile(File file) {
        String key = "file:" + file.getAbsolutePath();
        Face f = cache.get(key);
        if (f != null) return f;
        Typeface t = FontMgr.Companion.getDefault().makeFromFile(file.getPath(), 0);
        if (t == null) throw new RuntimeException("Font asset not found " + file.getPath());
        f = new Face(t, t.getFontStyle().getWeight(), t.getFontStyle().getSlant() != org.jetbrains.skia.FontSlant.UPRIGHT);
        cache.put(key, f);
        return f;
    }
}
