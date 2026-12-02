package android.graphics;

import android.shim.TextShaper;
import org.jetbrains.skia.Font;
import org.jetbrains.skia.FontEdging;
import org.jetbrains.skia.FontHinting;
import org.jetbrains.skia.PaintMode;
import org.jetbrains.skia.PaintStrokeCap;
import org.jetbrains.skia.PaintStrokeJoin;

/**
 * android.graphics.Paint: drawing state plus the text attributes Android keeps on the paint (size, typeface, align, letter
 * spacing, fake bold, underline). The Skia paint and font are built from it when drawn.
 */
public class Paint {
    public static final int ANTI_ALIAS_FLAG = 0x01;
    public static final int FILTER_BITMAP_FLAG = 0x02;
    public static final int DITHER_FLAG = 0x04;
    public static final int UNDERLINE_TEXT_FLAG = 0x08;
    public static final int STRIKE_THRU_TEXT_FLAG = 0x10;
    public static final int FAKE_BOLD_TEXT_FLAG = 0x20;
    public static final int LINEAR_TEXT_FLAG = 0x40;
    public static final int SUBPIXEL_TEXT_FLAG = 0x80;
    public static final int EMBEDDED_BITMAP_TEXT_FLAG = 0x400;
    /** Android 14's Paint(int) ORs these in (DEV_KERN_TEXT_FLAG | EMBEDDED_BITMAP_TEXT_FLAG | FILTER_BITMAP_FLAG) */
    static final int HIDDEN_DEFAULT_PAINT_FLAGS = 0x100 | 0x400 | 0x02;
    public static final int HINTING_OFF = 0x0;
    public static final int HINTING_ON = 0x1;
    public static final int START_HYPHEN_EDIT_NO_EDIT = 0;
    public static final int END_HYPHEN_EDIT_NO_EDIT = 0;

    public enum Style {
        FILL(PaintMode.FILL), STROKE(PaintMode.STROKE), FILL_AND_STROKE(PaintMode.STROKE_AND_FILL);
        final PaintMode skia;
        Style(PaintMode m) { skia = m; }
    }
    public enum Cap {
        BUTT(PaintStrokeCap.BUTT), ROUND(PaintStrokeCap.ROUND), SQUARE(PaintStrokeCap.SQUARE);
        final PaintStrokeCap skia;
        Cap(PaintStrokeCap c) { skia = c; }
    }
    public enum Join {
        MITER(PaintStrokeJoin.MITER), ROUND(PaintStrokeJoin.ROUND), BEVEL(PaintStrokeJoin.BEVEL);
        final PaintStrokeJoin skia;
        Join(PaintStrokeJoin j) { skia = j; }
    }
    public enum Align { LEFT, CENTER, RIGHT }

    public static class FontMetrics {
        public float top, ascent, descent, bottom, leading;
    }
    public static class FontMetricsInt {
        public int top, ascent, descent, bottom, leading;
        @Override public String toString() {
            return "FontMetricsInt: top=" + top + " ascent=" + ascent + " descent=" + descent + " bottom=" + bottom + " leading=" + leading;
        }
    }

    private int flags;
    private int color = 0xFF000000;
    private Style style = Style.FILL;
    private Cap cap = Cap.BUTT;
    private Join join = Join.MITER;
    private float strokeWidth = 0f;
    private float strokeMiter = 4f;
    private Shader shader;
    private ColorFilter colorFilter;
    private MaskFilter maskFilter;
    private PathEffect pathEffect;
    private Xfermode xfermode;
    private Typeface typeface;
    private float textSize = 12f;
    private float textScaleX = 1f;
    private float textSkewX = 0f;
    private float letterSpacing = 0f;
    private float wordSpacing = 0f;
    private Align align = Align.LEFT;
    private String fontFeatureSettings;
    private String fontVariationSettings;
    private int hinting = HINTING_ON;
    private float shadowRadius, shadowDx, shadowDy;
    private int shadowColor;

    public Paint() { this(ANTI_ALIAS_FLAG); }
    public Paint(int flags) { this.flags = flags | HIDDEN_DEFAULT_PAINT_FLAGS; }
    public Paint(Paint paint) { set(paint); }

    public void reset() {
        Paint d = new Paint();
        set(d);
    }

    public void set(Paint src) {
        if (src == this) return;
        flags = src.flags; color = src.color; style = src.style; cap = src.cap; join = src.join; strokeWidth = src.strokeWidth;
        strokeMiter = src.strokeMiter; shader = src.shader; colorFilter = src.colorFilter; maskFilter = src.maskFilter;
        pathEffect = src.pathEffect; xfermode = src.xfermode; typeface = src.typeface; textSize = src.textSize;
        textScaleX = src.textScaleX; textSkewX = src.textSkewX; letterSpacing = src.letterSpacing; wordSpacing = src.wordSpacing;
        align = src.align; fontFeatureSettings = src.fontFeatureSettings; fontVariationSettings = src.fontVariationSettings;
        hinting = src.hinting; shadowRadius = src.shadowRadius; shadowDx = src.shadowDx; shadowDy = src.shadowDy;
        shadowColor = src.shadowColor;
    }

    // ---- flags
    public int getFlags() { return flags; }
    public void setFlags(int flags) { this.flags = flags; }
    private void flag(int f, boolean on) { flags = on ? flags | f : flags & ~f; }
    public final boolean isAntiAlias() { return (flags & ANTI_ALIAS_FLAG) != 0; }
    public void setAntiAlias(boolean aa) { flag(ANTI_ALIAS_FLAG, aa); }
    public final boolean isDither() { return (flags & DITHER_FLAG) != 0; }
    public void setDither(boolean dither) { flag(DITHER_FLAG, dither); }
    public final boolean isFilterBitmap() { return (flags & FILTER_BITMAP_FLAG) != 0; }
    public void setFilterBitmap(boolean filter) { flag(FILTER_BITMAP_FLAG, filter); }
    public final boolean isUnderlineText() { return (flags & UNDERLINE_TEXT_FLAG) != 0; }
    public void setUnderlineText(boolean u) { flag(UNDERLINE_TEXT_FLAG, u); }
    public final boolean isStrikeThruText() { return (flags & STRIKE_THRU_TEXT_FLAG) != 0; }
    public void setStrikeThruText(boolean s) { flag(STRIKE_THRU_TEXT_FLAG, s); }
    public final boolean isFakeBoldText() { return (flags & FAKE_BOLD_TEXT_FLAG) != 0; }
    public void setFakeBoldText(boolean b) { flag(FAKE_BOLD_TEXT_FLAG, b); }
    public final boolean isLinearText() { return (flags & LINEAR_TEXT_FLAG) != 0; }
    public void setLinearText(boolean b) { flag(LINEAR_TEXT_FLAG, b); }
    public final boolean isSubpixelText() { return (flags & SUBPIXEL_TEXT_FLAG) != 0; }
    public void setSubpixelText(boolean b) { flag(SUBPIXEL_TEXT_FLAG, b); }
    public int getHinting() { return hinting; }
    public void setHinting(int mode) { hinting = mode; }

    // ---- colour
    public int getColor() { return color; }
    public void setColor(int color) { this.color = color; }
    public void setColor(long color) { this.color = Color.toArgb(color); }
    public long getColorLong() { return Color.pack(color); }
    public int getAlpha() { return color >>> 24; }
    public void setAlpha(int a) { color = (color & 0x00FFFFFF) | ((a & 0xFF) << 24); }
    public void setARGB(int a, int r, int g, int b) { setColor((a << 24) | (r << 16) | (g << 8) | b); }

    // ---- stroke
    public Style getStyle() { return style; }
    public void setStyle(Style style) { this.style = style; }
    public float getStrokeWidth() { return strokeWidth; }
    public void setStrokeWidth(float width) { if (width >= 0) strokeWidth = width; }
    public float getStrokeMiter() { return strokeMiter; }
    public void setStrokeMiter(float miter) { if (miter >= 0) strokeMiter = miter; }
    public Cap getStrokeCap() { return cap; }
    public void setStrokeCap(Cap cap) { this.cap = cap; }
    public Join getStrokeJoin() { return join; }
    public void setStrokeJoin(Join join) { this.join = join; }

    // ---- effects
    public Shader getShader() { return shader; }
    public Shader setShader(Shader shader) { this.shader = shader; return shader; }
    public ColorFilter getColorFilter() { return colorFilter; }
    public ColorFilter setColorFilter(ColorFilter filter) { colorFilter = filter; return filter; }
    public MaskFilter getMaskFilter() { return maskFilter; }
    public MaskFilter setMaskFilter(MaskFilter maskfilter) { maskFilter = maskfilter; return maskfilter; }
    public PathEffect getPathEffect() { return pathEffect; }
    public PathEffect setPathEffect(PathEffect effect) { pathEffect = effect; return effect; }
    public Xfermode getXfermode() { return xfermode; }
    public Xfermode setXfermode(Xfermode xfermode) { this.xfermode = xfermode; return xfermode; }

    public void setShadowLayer(float radius, float dx, float dy, int shadowColor) { shadowRadius = radius; shadowDx = dx; shadowDy = dy; this.shadowColor = shadowColor; }
    public void setShadowLayer(float radius, float dx, float dy, long shadowColor) { setShadowLayer(radius, dx, dy, Color.toArgb(shadowColor)); }
    public void clearShadowLayer() { setShadowLayer(0, 0, 0, 0); }
    public float getShadowLayerRadius() { return shadowRadius; }
    public float getShadowLayerDx() { return shadowDx; }
    public float getShadowLayerDy() { return shadowDy; }
    public int getShadowLayerColor() { return shadowColor; }
    boolean hasShadowLayer() { return shadowRadius > 0; }

    // ---- text attributes
    public Typeface getTypeface() { return typeface; }
    public Typeface setTypeface(Typeface typeface) { this.typeface = typeface; return typeface; }
    public float getTextSize() { return textSize; }
    public void setTextSize(float textSize) { if (textSize > 0) this.textSize = textSize; }
    public float getTextScaleX() { return textScaleX; }
    public void setTextScaleX(float scaleX) { textScaleX = scaleX; }
    public float getTextSkewX() { return textSkewX; }
    public void setTextSkewX(float skewX) { textSkewX = skewX; }
    public float getLetterSpacing() { return letterSpacing; }
    public void setLetterSpacing(float letterSpacing) { this.letterSpacing = letterSpacing; }
    public float getWordSpacing() { return wordSpacing; }
    public void setWordSpacing(float wordSpacing) { this.wordSpacing = wordSpacing; }
    public Align getTextAlign() { return align; }
    public void setTextAlign(Align align) { this.align = align; }
    public String getFontFeatureSettings() { return fontFeatureSettings; }
    public void setFontFeatureSettings(String settings) { fontFeatureSettings = (settings != null && settings.isEmpty()) ? null : settings; }
    public String getFontVariationSettings() { return fontVariationSettings; }
    public boolean setFontVariationSettings(String settings) { fontVariationSettings = settings; return true; }
    public void setElegantTextHeight(boolean elegant) {}
    public boolean isElegantTextHeight() { return false; }

    // ---- text measuring (Minikin's results, through the shim's shaper)
    public float ascent() { return TextShaper.metrics(this).getAscent(); }
    public float descent() { return TextShaper.metrics(this).getDescent(); }
    public float getFontSpacing() { return getFontMetrics(null); }
    public float getFontMetrics(FontMetrics metrics) {
        org.jetbrains.skia.FontMetrics m = TextShaper.metrics(this);
        if (metrics != null) { metrics.top = m.getTop(); metrics.ascent = m.getAscent(); metrics.descent = m.getDescent(); metrics.bottom = m.getBottom(); metrics.leading = m.getLeading(); }
        return m.getDescent() - m.getAscent() + m.getLeading();
    }
    public FontMetrics getFontMetrics() { FontMetrics fm = new FontMetrics(); getFontMetrics(fm); return fm; }
    public int getFontMetricsInt(FontMetricsInt fmi) {
        org.jetbrains.skia.FontMetrics m = TextShaper.metrics(this);
        if (fmi != null) {
            fmi.top = (int) Math.floor(m.getTop()); fmi.ascent = Math.round(m.getAscent()); fmi.descent = Math.round(m.getDescent());
            fmi.bottom = (int) Math.ceil(m.getBottom()); fmi.leading = Math.round(m.getLeading());
        }
        return Math.round(m.getDescent()) - Math.round(m.getAscent()) + Math.round(m.getLeading());
    }
    public FontMetricsInt getFontMetricsInt() { FontMetricsInt fm = new FontMetricsInt(); getFontMetricsInt(fm); return fm; }

    public float measureText(String text) { if (text == null) throw new IllegalArgumentException("text cannot be null"); return TextShaper.advance(this, text, 0, text.length()); }
    public float measureText(String text, int start, int end) { return TextShaper.advance(this, text, start, end); }
    public float measureText(CharSequence text, int start, int end) { return TextShaper.advance(this, text.toString(), start, end); }
    public float measureText(char[] text, int index, int count) { return TextShaper.advance(this, new String(text, index, count), 0, count); }

    public int getTextWidths(String text, int start, int end, float[] widths) { return TextShaper.widths(this, text, start, end, widths); }
    public int getTextWidths(String text, float[] widths) { return getTextWidths(text, 0, text.length(), widths); }
    public int getTextWidths(CharSequence text, int start, int end, float[] widths) { return getTextWidths(text.toString(), start, end, widths); }

    public float getRunAdvance(CharSequence text, int start, int end, int contextStart, int contextEnd, boolean isRtl, int offset) {
        return TextShaper.advance(this, text.toString(), start, offset);
    }

    /** Paint.breakText: how many chars of text fit in maxWidth (measured forwards or backwards), as Android's */
    public int breakText(String text, boolean measureForwards, float maxWidth, float[] measuredWidth) {
        return breakText((CharSequence) text, 0, text.length(), measureForwards, maxWidth, measuredWidth);
    }
    public int breakText(CharSequence text, int start, int end, boolean measureForwards, float maxWidth, float[] measuredWidth) {
        String s = text.subSequence(start, end).toString();
        float[] w = new float[s.length()];
        TextShaper.widths(this, s, 0, s.length(), w);
        float sum = 0;
        int count = 0;
        if (measureForwards) {
            for (int i = 0; i < w.length; i++) { if (sum + w[i] > maxWidth) break; sum += w[i]; count++; }
        } else {
            for (int i = w.length - 1; i >= 0; i--) { if (sum + w[i] > maxWidth) break; sum += w[i]; count++; }
        }
        if (measuredWidth != null) measuredWidth[0] = sum;
        return count;
    }

    public void getTextBounds(String text, int start, int end, Rect bounds) { TextShaper.bounds(this, text.substring(start, end), bounds); }
    public void getTextBounds(CharSequence text, int start, int end, Rect bounds) { getTextBounds(text.toString(), start, end, bounds); }
    public void getTextBounds(char[] text, int index, int count, Rect bounds) { getTextBounds(new String(text, index, count), 0, count, bounds); }
    public void getTextPath(String text, int start, int end, float x, float y, Path path) { TextShaper.path(this, text.substring(start, end), x, y, path); }

    public boolean hasGlyph(String string) { return TextShaper.hasGlyph(this, string); }

    // ---- Skia
    /** the Skia font for this paint's text attributes */
    public Font skiaFont() { return TextShaper.font(this); }

    Typeface typefaceOrDefault() { return typeface == null ? Typeface.DEFAULT : typeface; }

    /** the Skia paint drawn with */
    public org.jetbrains.skia.Paint toSkia() {
        org.jetbrains.skia.Paint p = new org.jetbrains.skia.Paint();
        p.setAntiAlias(isAntiAlias());
        p.setColor(color);
        p.setMode(style.skia);
        p.setStrokeWidth(strokeWidth);
        p.setStrokeMiter(strokeMiter);
        p.setStrokeCap(cap.skia);
        p.setStrokeJoin(join.skia);
        p.setDither(isDither());
        if (shader != null) p.setShader(shader.skia(isFilterBitmap()));
        if (colorFilter != null) p.setColorFilter(colorFilter.skia);
        if (maskFilter != null) p.setMaskFilter(maskFilter.skia);
        if (pathEffect != null) p.setPathEffect(pathEffect.skia);
        if (xfermode != null) p.setBlendMode(xfermode.blend);
        if (shadowRadius > 0) {
            // Android's shadow layer: a blurred copy under the drawing, in the shadow colour (alpha times the paint's when opaque)
            float sigma = 0.57735f * shadowRadius + 0.5f;
            p.setImageFilter(org.jetbrains.skia.ImageFilter.Companion.makeDropShadow(shadowDx, shadowDy, sigma, sigma, shadowColor, null, null));
        }
        return p;
    }

    /** Skia's font settings for this paint, as android's Paint.cpp sets them up */
    void applyFontFlags(Font f) {
        f.setEdging(isAntiAlias() ? (isSubpixelText() ? FontEdging.SUBPIXEL_ANTI_ALIAS : FontEdging.ANTI_ALIAS) : FontEdging.ALIAS);
        f.setSubpixel(isSubpixelText());
        f.setLinearMetrics(isLinearText());
        f.setHinting(hinting == HINTING_OFF ? FontHinting.NONE : TextShaper.HINTING);
        f.setEmboldened(isFakeBoldText() || typefaceOrDefault().fakeBold());
        f.setSkewX(textSkewX + (typefaceOrDefault().fakeItalic() ? -0.25f : 0f));
        f.setScaleX(textScaleX);
    }
}
