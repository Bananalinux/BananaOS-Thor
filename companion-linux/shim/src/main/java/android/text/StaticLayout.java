package android.text;

import java.text.BreakIterator;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * android.text.StaticLayout: greedy line breaking (BREAK_STRATEGY_SIMPLE) at the line-break opportunities of the text, trailing
 * whitespace hanging, a too-long word broken at the char; line tops, descents and spacing exactly as AOSP's StaticLayout.out()
 * (includePad uses the font's top/bottom on the first/last line; extra = (below - above) * (mult - 1) + add, rounded); maxLines
 * with the last line ellipsized as calculateEllipsis.
 */
public class StaticLayout extends Layout {
    private static final double EXTRA_ROUNDING = 0.5;

    public static final class Builder {
        private CharSequence text; private int start, end, width; private TextPaint paint;
        private Alignment align = Alignment.ALIGN_NORMAL;
        private float spacingMult = 1f, spacingAdd = 0f;
        private boolean includePad = true, fallbackLineSpacing;
        private TextUtils.TruncateAt ellipsize;
        private int ellipsizedWidth = -1, maxLines = Integer.MAX_VALUE, breakStrategy, hyphenation, justification;

        public static Builder obtain(CharSequence source, int start, int end, TextPaint paint, int width) {
            Builder b = new Builder();
            b.text = source; b.start = start; b.end = end; b.paint = paint; b.width = width; b.ellipsizedWidth = width;
            return b;
        }
        public Builder setText(CharSequence source) { return setText(source, 0, source.length()); }
        public Builder setText(CharSequence source, int start, int end) { text = source; this.start = start; this.end = end; return this; }
        public Builder setPaint(TextPaint paint) { this.paint = paint; return this; }
        public Builder setWidth(int width) { this.width = width; if (ellipsize == null) ellipsizedWidth = width; return this; }
        public Builder setAlignment(Alignment alignment) { align = alignment; return this; }
        public Builder setTextDirection(TextDirectionHeuristic textDir) { return this; }
        public Builder setLineSpacing(float spacingAdd, float spacingMult) { this.spacingAdd = spacingAdd; this.spacingMult = spacingMult; return this; }
        public Builder setIncludePad(boolean includePad) { this.includePad = includePad; return this; }
        public Builder setUseLineSpacingFromFallbacks(boolean b) { fallbackLineSpacing = b; return this; }
        public Builder setEllipsizedWidth(int w) { ellipsizedWidth = w; return this; }
        public Builder setEllipsize(TextUtils.TruncateAt e) { ellipsize = e; return this; }
        public Builder setMaxLines(int maxLines) { this.maxLines = maxLines; return this; }
        public Builder setBreakStrategy(int s) { breakStrategy = s; return this; }
        public Builder setHyphenationFrequency(int h) { hyphenation = h; return this; }
        public Builder setJustificationMode(int j) { justification = j; return this; }
        public Builder setIndents(int[] left, int[] right) { return this; }
        public StaticLayout build() { return new StaticLayout(this); }
    }

    private final List<int[]> lines = new ArrayList<>();   // {start, top, descent, ellipsisStart, ellipsisCount}
    private int topPadding, bottomPadding;
    private final TextUtils.TruncateAt ellipsize;
    private final int ellipsizedWidth;

    public StaticLayout(CharSequence source, TextPaint paint, int width, Alignment align, float spacingmult, float spacingadd, boolean includepad) {
        this(Builder.obtain(source, 0, source.length(), paint, width).setAlignment(align).setLineSpacing(spacingadd, spacingmult).setIncludePad(includepad));
    }
    public StaticLayout(CharSequence source, int bufstart, int bufend, TextPaint paint, int outerwidth, Alignment align, float spacingmult, float spacingadd,
                        boolean includepad, TextUtils.TruncateAt ellipsize, int ellipsizedWidth) {
        this(Builder.obtain(source, bufstart, bufend, paint, outerwidth).setAlignment(align).setLineSpacing(spacingadd, spacingmult).setIncludePad(includepad)
            .setEllipsize(ellipsize).setEllipsizedWidth(ellipsizedWidth).setMaxLines(ellipsize == null ? Integer.MAX_VALUE : 1));
    }

    private StaticLayout(Builder b) {
        super(b.start == 0 && b.end == b.text.length() ? b.text : b.text.subSequence(b.start, b.end), b.paint, b.width, b.align, b.spacingMult, b.spacingAdd);
        ellipsize = b.ellipsize;
        ellipsizedWidth = b.ellipsizedWidth < 0 ? b.width : b.ellipsizedWidth;
        generate(b);
    }

    @Override TextUtils.TruncateAt ellipsizeMode() { return ellipsize == null ? TextUtils.TruncateAt.END : ellipsize; }

    private void generate(Builder b) {
        String text = mText.toString();
        android.graphics.Paint.FontMetricsInt fm = mPaint.getFontMetricsInt();
        boolean needMultiply = mSpacingMult != 1 || mSpacingAdd != 0;
        int v = 0;
        int len = text.length();
        List<int[]> breaks = new ArrayList<>();   // {start, end} of each line before maxLines
        int paraStart = 0;
        while (true) {
            int paraEnd = text.indexOf('\n', paraStart);
            paraEnd = paraEnd < 0 ? len : paraEnd + 1;
            breakParagraph(text, paraStart, paraEnd, breaks);
            if (paraEnd >= len) break;
            paraStart = paraEnd;
        }
        if (len > 0 && text.charAt(len - 1) == '\n') breaks.add(new int[]{len, len});
        if (breaks.isEmpty()) breaks.add(new int[]{0, 0});
        int lineCount = Math.min(breaks.size(), b.maxLines);
        boolean ellipsizeLast = breaks.size() > b.maxLines && ellipsize != null;
        for (int i = 0; i < lineCount; i++) {
            int[] br = breaks.get(i);
            boolean first = i == 0, last = i == lineCount - 1;
            int above = fm.ascent, below = fm.descent;
            if (first) { if (b.includePad) { topPadding = fm.top - fm.ascent; above = fm.top; } }
            if (last) { if (b.includePad) { bottomPadding = fm.bottom - fm.descent; below = fm.bottom; } }
            int extra;
            if (needMultiply && !last) {
                double ex = (below - above) * (mSpacingMult - 1) + mSpacingAdd;
                extra = ex >= 0 ? (int) (ex + EXTRA_ROUNDING) : -(int) (-ex + EXTRA_ROUNDING);
            } else extra = 0;
            int es = -1, ec = 0;
            int lineEnd = br[1];
            if (last && ellipsizeLast) {
                int paraEnd = text.indexOf('\n', br[0]);
                lineEnd = paraEnd < 0 ? len : paraEnd;
                int[] e = ellipsis(text, br[0], lineEnd);
                es = e[0]; ec = e[1];
            } else if (ellipsize != null && b.maxLines == 1 && lineCount == 1 && mPaint.measureText(trimTrailing(text.substring(br[0], br[1]).replace("\n", ""))) > ellipsizedWidth) {
                int[] e = ellipsis(text, br[0], br[1]);
                es = e[0]; ec = e[1];
            }
            lines.add(new int[]{br[0], v, below + extra, es, ec});
            v += (below - above) + extra;
        }
        lines.add(new int[]{lineCount < breaks.size() ? breaks.get(lineCount)[0] : len, v, 0, -1, 0});
    }

    /** calculateEllipsis: where the ellipsis replaces text on a line (offsets relative to the line start) */
    private int[] ellipsis(String text, int lineStart, int lineEnd) {
        String line = text.substring(lineStart, lineEnd);
        if (line.endsWith("\n")) line = line.substring(0, line.length() - 1);
        float avail = ellipsizedWidth;
        float lineWidth = measure(line);
        if (lineWidth <= avail) return new int[]{-1, 0};
        String ell = TextUtils.getEllipsisString(ellipsizeMode());
        float ellipsisWidth = measure(ell);
        float[] w = new float[line.length()];
        if (!line.isEmpty()) android.shim.TextShaper.widths(mPaint, line, 0, line.length(), w);
        int len = line.length();
        if (ellipsize == TextUtils.TruncateAt.START) {
            float sum = 0; int i;
            for (i = len; i > 0; i--) { float wi = w[i - 1]; if (wi + sum + ellipsisWidth > avail) { while (i < len && w[i] == 0) i++; break; } sum += wi; }
            return new int[]{0, i};
        }
        if (ellipsize == TextUtils.TruncateAt.MIDDLE) {
            float lsum = 0, rsum = 0; int left, right;
            float ravail = (avail - ellipsisWidth) / 2;
            for (right = len; right > 0; right--) { float wi = w[right - 1]; if (wi + rsum > ravail) { while (right < len && w[right] == 0) right++; break; } rsum += wi; }
            float lavail = avail - ellipsisWidth - rsum;
            for (left = 0; left < right; left++) { float wi = w[left]; if (wi + lsum > lavail) break; lsum += wi; }
            return new int[]{left, right - left};
        }
        float sum = 0; int i;
        for (i = 0; i < len; i++) { float wi = w[i]; if (wi + sum + ellipsisWidth > avail) break; sum += wi; }
        return new int[]{i, len - i};
    }

    /** greedy breaking of one paragraph [start, end) (end includes its '\n') */
    private void breakParagraph(String text, int start, int end, List<int[]> out) {
        int contentEnd = end > start && text.charAt(end - 1) == '\n' ? end - 1 : end;
        String para = text.substring(start, contentEnd);
        if (para.isEmpty()) { out.add(new int[]{start, end}); return; }
        float[] w = new float[para.length()];
        android.shim.TextShaper.widths(mPaint, para, 0, para.length(), w);
        BreakIterator bi = BreakIterator.getLineInstance(Locale.getDefault());
        bi.setText(para);
        int lineStart = 0;
        while (lineStart < para.length()) {
            float width = 0, widthAtBreak = 0;
            int lastBreak = -1;
            int i = lineStart;
            int next = bi.following(lineStart);
            boolean placed = false;
            while (i < para.length()) {
                if (i == next) { lastBreak = i; widthAtBreak = width; next = bi.next(); if (next == BreakIterator.DONE) next = para.length(); }
                char c = para.charAt(i);
                width += w[i];
                if (!Character.isWhitespace(c) && width > mWidth) {
                    int cut;
                    if (lastBreak > lineStart) cut = lastBreak;
                    else { cut = Math.max(i, lineStart + 1); while (cut < para.length() && w[cut] == 0) cut++; }
                    out.add(new int[]{start + lineStart, start + cut});
                    lineStart = cut;
                    placed = true;
                    break;
                }
                i++;
            }
            if (!placed) { out.add(new int[]{start + lineStart, end}); return; }
        }
        // the paragraph's '\n' belongs to its last line
        if (!out.isEmpty() && end > contentEnd) out.get(out.size() - 1)[1] = end;
    }

    @Override public int getLineCount() { return lines.size() - 1; }
    @Override public int getLineTop(int line) { return lines.get(line)[1]; }
    @Override public int getLineDescent(int line) { return lines.get(line)[2]; }
    @Override public int getLineStart(int line) { return lines.get(line)[0]; }
    @Override public int getTopPadding() { return topPadding; }
    @Override public int getBottomPadding() { return bottomPadding; }
    @Override public int getEllipsisStart(int line) { return lines.get(line)[3]; }
    @Override public int getEllipsisCount(int line) { return lines.get(line)[4]; }
    @Override public int getEllipsizedWidth() { return ellipsizedWidth; }
}
