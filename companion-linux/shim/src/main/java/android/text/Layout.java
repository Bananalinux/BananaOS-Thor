package android.text;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.text.style.CharacterStyle;

/** android.text.Layout: lines of text with AOSP's alignment, positions and drawing (ForegroundColorSpan-style spans per run). */
public abstract class Layout {
    public enum Alignment { ALIGN_NORMAL, ALIGN_OPPOSITE, ALIGN_CENTER, ALIGN_LEFT, ALIGN_RIGHT }
    public static final int BREAK_STRATEGY_SIMPLE = 0, BREAK_STRATEGY_HIGH_QUALITY = 1, BREAK_STRATEGY_BALANCED = 2;
    public static final int HYPHENATION_FREQUENCY_NONE = 0, HYPHENATION_FREQUENCY_NORMAL = 1, HYPHENATION_FREQUENCY_FULL = 2;
    public static final int JUSTIFICATION_MODE_NONE = 0, JUSTIFICATION_MODE_INTER_WORD = 1;
    public static final int DIR_LEFT_TO_RIGHT = 1, DIR_RIGHT_TO_LEFT = -1;

    protected final CharSequence mText;
    protected final TextPaint mPaint;
    protected final int mWidth;
    protected final Alignment mAlignment;
    protected final float mSpacingMult, mSpacingAdd;

    protected Layout(CharSequence text, TextPaint paint, int width, Alignment align, float spacingMult, float spacingAdd) {
        if (width < 0) throw new IllegalArgumentException("Layout: " + width + " < 0");
        mText = text; mPaint = paint; mWidth = width; mAlignment = align == null ? Alignment.ALIGN_NORMAL : align;
        mSpacingMult = spacingMult; mSpacingAdd = spacingAdd;
    }

    public static float getDesiredWidth(CharSequence source, TextPaint paint) { return getDesiredWidth(source, 0, source.length(), paint); }
    public static float getDesiredWidth(CharSequence source, int start, int end, TextPaint paint) {
        float need = 0;
        int next;
        for (int i = start; i <= end; i = next) {
            next = TextUtils.indexOf(source.subSequence(0, end), '\n') < 0 ? end : indexOf(source, '\n', i, end);
            if (next < 0) next = end;
            float w = paint.measureText(source.subSequence(i, next).toString());
            if (w > need) need = w;
            next++;
        }
        return need;
    }
    static int indexOf(CharSequence s, char c, int start, int end) { for (int i = start; i < end; i++) if (s.charAt(i) == c) return i; return -1; }

    public final CharSequence getText() { return mText; }
    public final TextPaint getPaint() { return mPaint; }
    public final int getWidth() { return mWidth; }
    public int getEllipsizedWidth() { return mWidth; }
    public final Alignment getAlignment() { return mAlignment; }
    public final float getSpacingMultiplier() { return mSpacingMult; }
    public final float getSpacingAdd() { return mSpacingAdd; }

    public abstract int getLineCount();
    public abstract int getLineTop(int line);
    public abstract int getLineDescent(int line);
    public abstract int getLineStart(int line);
    public abstract int getTopPadding();
    public abstract int getBottomPadding();
    public abstract int getEllipsisStart(int line);
    public abstract int getEllipsisCount(int line);
    public int getParagraphDirection(int line) { return DIR_LEFT_TO_RIGHT; }
    public boolean getLineContainsTab(int line) { return false; }

    public int getHeight() { return getLineTop(getLineCount()); }
    public final int getLineEnd(int line) { return getLineStart(line + 1); }
    public final int getLineBottom(int line) { return getLineTop(line + 1); }
    public final int getLineBaseline(int line) { return getLineTop(line + 1) - getLineDescent(line); }
    public final int getLineAscent(int line) { return getLineTop(line) - (getLineTop(line + 1) - getLineDescent(line)); }
    public int getLineForVertical(int vertical) {
        int high = getLineCount(), low = -1, guess;
        while (high - low > 1) { guess = (high + low) / 2; if (getLineTop(guess) > vertical) high = guess; else low = guess; }
        return Math.max(low, 0);
    }
    public int getLineForOffset(int offset) {
        int high = getLineCount(), low = -1, guess;
        while (high - low > 1) { guess = (high + low) / 2; if (getLineStart(guess) > offset) high = guess; else low = guess; }
        return Math.max(low, 0);
    }

    /** the visible text of a line (no trailing newline; the ellipsis in place) */
    String lineText(int line) {
        int start = getLineStart(line), end = getLineEnd(line);
        String s = mText.subSequence(start, end).toString();
        if (s.endsWith("\n")) s = s.substring(0, s.length() - 1);
        int es = getEllipsisStart(line), ec = getEllipsisCount(line);
        if (ec > 0 && es >= 0 && es <= s.length()) {
            String ell = TextUtils.getEllipsisString(ellipsizeMode());
            s = s.substring(0, es) + ell + s.substring(Math.min(s.length(), es + ec));
        }
        return s;
    }
    TextUtils.TruncateAt ellipsizeMode() { return TextUtils.TruncateAt.END; }

    /** width of a line's text without its trailing whitespace (getLineMax) */
    public float getLineMax(int line) { return measure(trimTrailing(lineText(line))); }
    public float getLineWidth(int line) { return getLineMax(line); }
    static String trimTrailing(String s) { int e = s.length(); while (e > 0 && Character.isWhitespace(s.charAt(e - 1))) e--; return s.substring(0, e); }
    float measure(String s) { return s.isEmpty() ? 0f : mPaint.measureText(s); }

    private Alignment absolute() {
        return switch (mAlignment) { case ALIGN_OPPOSITE, ALIGN_RIGHT -> Alignment.ALIGN_RIGHT; case ALIGN_CENTER -> Alignment.ALIGN_CENTER; default -> Alignment.ALIGN_LEFT; };
    }
    /** Layout.getLineStartPos: the x a line's text starts at */
    int lineStartPos(int line) {
        int left = 0, right = mWidth;
        Alignment a = absolute();
        if (a == Alignment.ALIGN_LEFT) return left;
        int max = (int) getLineExtent(line);
        if (a == Alignment.ALIGN_RIGHT) return right - max;
        return (right + left - (max & ~1)) >> 1;
    }
    float getLineExtent(int line) { return getLineMax(line); }
    public float getLineLeft(int line) { return lineStartPos(line); }
    public float getLineRight(int line) { return lineStartPos(line) + getLineMax(line); }
    public float getPrimaryHorizontal(int offset) {
        int line = getLineForOffset(offset);
        int start = getLineStart(line);
        String t = lineText(line);
        int n = Math.max(0, Math.min(offset - start, t.length()));
        return lineStartPos(line) + measure(t.substring(0, n));
    }
    public float getSecondaryHorizontal(int offset) { return getPrimaryHorizontal(offset); }
    public int getOffsetForHorizontal(int line, float horiz) {
        int start = getLineStart(line);
        String t = lineText(line);
        float x = lineStartPos(line);
        float[] w = new float[t.length()];
        if (!t.isEmpty()) android.shim.TextShaper.widths(mPaint, t, 0, t.length(), w);
        for (int i = 0; i < t.length(); i++) { if (horiz < x + w[i] / 2) return start + i; x += w[i]; }
        return start + t.length();
    }
    public void getLineBounds(int line, android.graphics.Rect bounds) { bounds.set(0, getLineTop(line), mWidth, getLineBottom(line)); }
    public void getSelectionPath(int start, int end, Path dest) {
        dest.reset();
        if (start == end) return;
        int l0 = getLineForOffset(start), l1 = getLineForOffset(end);
        for (int l = l0; l <= l1; l++) {
            float x0 = l == l0 ? getPrimaryHorizontal(start) : getLineLeft(l), x1 = l == l1 ? getPrimaryHorizontal(end) : getLineRight(l);
            dest.addRect(x0, getLineTop(l), x1, getLineBottom(l), Path.Direction.CW);
        }
    }

    public void draw(Canvas canvas) { draw(canvas, null, null, 0); }
    public void draw(Canvas c, Path highlight, Paint highlightPaint, int cursorOffsetVertical) {
        if (highlight != null && highlightPaint != null) c.drawPath(highlight, highlightPaint);
        int count = getLineCount();
        Spanned sp = mText instanceof Spanned s ? s : null;
        for (int line = 0; line < count; line++) {
            String t = lineText(line);
            if (t.isEmpty()) continue;
            float x = lineStartPos(line);
            int baseline = getLineBaseline(line);
            int start = getLineStart(line);
            if (sp == null || getEllipsisCount(line) > 0) { c.drawText(t, x, baseline, mPaint); continue; }
            // runs between span transitions, each drawn with the spans' draw state
            int i = 0;
            TextPaint wp = new TextPaint();
            while (i < t.length()) {
                int next = sp.nextSpanTransition(start + i, start + t.length(), CharacterStyle.class) - start;
                if (next <= i) next = t.length();
                wp.set(mPaint);
                for (CharacterStyle cs : sp.getSpans(start + i, start + next, CharacterStyle.class)) cs.updateDrawState(wp);
                String run = t.substring(i, next);
                c.drawText(run, x, baseline, wp);
                x += measure(run);
                i = next;
            }
        }
    }
}
