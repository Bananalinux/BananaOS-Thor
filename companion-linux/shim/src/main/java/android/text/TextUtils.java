package android.text;

import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;
import java.util.regex.Pattern;

/** android.text.TextUtils: ellipsize exactly as AOSP's (MeasuredParagraph.breakText on per-char shaped widths, "…"). */
public class TextUtils {
    public enum TruncateAt { START, MIDDLE, END, MARQUEE, END_SMALL }
    public interface EllipsizeCallback { void ellipsized(int start, int end); }
    public interface StringSplitter extends Iterable<String> { void setString(String string); }

    private static final String ELLIPSIS_NORMAL = "…", ELLIPSIS_TWO_DOTS = "‥";

    public TextUtils() {}

    public static boolean isEmpty(CharSequence str) { return str == null || str.length() == 0; }
    public static boolean equals(CharSequence a, CharSequence b) {
        if (a == b) return true;
        if (a != null && b != null && a.length() == b.length()) {
            if (a instanceof String && b instanceof String) return a.equals(b);
            for (int i = 0; i < a.length(); i++) if (a.charAt(i) != b.charAt(i)) return false;
            return true;
        }
        return false;
    }
    public static String join(CharSequence delimiter, Object[] tokens) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < tokens.length; i++) { if (i > 0) sb.append(delimiter); sb.append(tokens[i]); }
        return sb.toString();
    }
    public static String join(CharSequence delimiter, Iterable tokens) {
        StringBuilder sb = new StringBuilder();
        Iterator<?> it = tokens.iterator();
        if (it.hasNext()) { sb.append(it.next()); while (it.hasNext()) { sb.append(delimiter); sb.append(it.next()); } }
        return sb.toString();
    }
    public static String[] split(String text, String expression) { return text.length() == 0 ? new String[0] : text.split(expression, -1); }
    public static String[] split(String text, Pattern pattern) { return text.length() == 0 ? new String[0] : pattern.split(text, -1); }
    public static int getTrimmedLength(CharSequence s) {
        int len = s.length(), start = 0;
        while (start < len && s.charAt(start) <= ' ') start++;
        int end = len;
        while (end > start && s.charAt(end - 1) <= ' ') end--;
        return end - start;
    }
    public static boolean isDigitsOnly(CharSequence str) {
        for (int i = 0; i < str.length(); ) { int cp = Character.codePointAt(str, i); if (!Character.isDigit(cp)) return false; i += Character.charCount(cp); }
        return true;
    }
    public static boolean isGraphic(CharSequence str) { for (int i = 0; i < str.length(); i++) if (!Character.isWhitespace(str.charAt(i))) return true; return false; }
    public static CharSequence concat(CharSequence... text) {
        boolean spanned = false;
        for (CharSequence t : text) if (t instanceof Spanned) { spanned = true; break; }
        if (spanned) { SpannableStringBuilder ssb = new SpannableStringBuilder(); for (CharSequence t : text) ssb.append(t == null ? "null" : t); return new SpannedString(ssb); }
        StringBuilder sb = new StringBuilder(); for (CharSequence t : text) sb.append(t); return sb.toString();
    }
    public static String htmlEncode(String s) {
        StringBuilder sb = new StringBuilder();
        for (char c : s.toCharArray()) {
            switch (c) { case '<' -> sb.append("&lt;"); case '>' -> sb.append("&gt;"); case '&' -> sb.append("&amp;"); case '\'' -> sb.append("&#39;"); case '"' -> sb.append("&quot;"); default -> sb.append(c); }
        }
        return sb.toString();
    }
    public static CharSequence stringOrSpannedString(CharSequence source) { return source == null ? null : source instanceof Spanned ? new SpannedString(source) : source.toString(); }
    public static int indexOf(CharSequence s, char ch) { return s.toString().indexOf(ch); }
    public static String getEllipsisString(TruncateAt method) { return method == TruncateAt.END_SMALL ? ELLIPSIS_TWO_DOTS : ELLIPSIS_NORMAL; }

    /** the per-char widths of text (MeasuredParagraph's mWidths) and its whole width */
    static final class Measured {
        final float[] widths; final float whole; final char[] chars;
        Measured(TextPaint paint, CharSequence text) {
            String s = text.toString();
            chars = s.toCharArray();
            widths = new float[s.length()];
            if (s.length() > 0) android.shim.TextShaper.widths(paint, s, 0, s.length(), widths);
            whole = paint.measureText(s);
        }
        int breakText(int limit, boolean forwards, float width) {
            if (forwards) {
                int i = 0;
                while (i < limit) { width -= widths[i]; if (width < 0.0f) break; i++; }
                while (i > 0 && chars[i - 1] == ' ') i--;
                return i;
            } else {
                int i = limit - 1;
                while (i >= 0) { width -= widths[i]; if (width < 0.0f) break; i--; }
                while (i < limit - 1 && (chars[i + 1] == ' ' || chars[i + 1] == '\t')) i++;
                return limit - i - 1;
            }
        }
        float measure(int start, int limit) { float w = 0; for (int i = start; i < limit; i++) w += widths[i]; return w; }
    }

    public static CharSequence ellipsize(CharSequence text, TextPaint p, float avail, TruncateAt where) {
        return ellipsize(text, p, avail, where, false, null);
    }
    public static CharSequence ellipsize(CharSequence text, TextPaint paint, float avail, TruncateAt where, boolean preserveLength, EllipsizeCallback callback) {
        String ellipsis = getEllipsisString(where);
        int len = text.length();
        Measured mt = new Measured(paint, text);
        float width = mt.whole;
        if (width <= avail) {
            if (callback != null) callback.ellipsized(0, 0);
            return text;
        }
        float ellipsiswid = paint.measureText(ellipsis);
        avail -= ellipsiswid;
        int left = 0, right = len;
        if (avail < 0) {
            // doesn't fit at all
        } else if (where == TruncateAt.START) {
            right = len - mt.breakText(len, false, avail);
        } else if (where == TruncateAt.END || where == TruncateAt.END_SMALL || where == TruncateAt.MARQUEE) {
            left = mt.breakText(len, true, avail);
        } else {
            right = len - mt.breakText(len, false, avail / 2);
            avail -= mt.measure(right, len);
            left = mt.breakText(right, true, avail);
        }
        if (callback != null) callback.ellipsized(left, right);
        int remaining = len - (right - left);
        if (preserveLength) {
            char[] buf = text.toString().toCharArray();
            if (left < right) {
                int ellipsisLen = ellipsis.length();
                int n = Math.min(ellipsisLen, right - left);
                ellipsis.getChars(0, n, buf, left);
                for (int i = left + n; i < right; i++) buf[i] = '﻿';
            }
            String s = new String(buf);
            if (text instanceof Spanned) { SpannableString ss = new SpannableString(text); ss.replace(0, len, s); return ss; }
            return s;
        }
        if (remaining == 0) return "";
        if (text instanceof Spanned) {
            SpannableStringBuilder ssb = new SpannableStringBuilder();
            ssb.append(text, 0, left);
            ssb.append(ellipsis);
            ssb.append(text, right, len);
            return ssb;
        }
        StringBuilder sb = new StringBuilder(remaining + ellipsis.length());
        sb.append(text, 0, left);
        sb.append(ellipsis);
        sb.append(text, right, len);
        return sb.toString();
    }

    public static class SimpleStringSplitter implements StringSplitter, Iterator<String> {
        private String string; private final char delimiter; private int position, length;
        public SimpleStringSplitter(char delimiter) { this.delimiter = delimiter; }
        @Override public void setString(String string) { this.string = string; position = 0; length = string.length(); }
        @Override public Iterator<String> iterator() { return this; }
        @Override public boolean hasNext() { return position < length; }
        @Override public String next() { int end = string.indexOf(delimiter, position); if (end == -1) end = length; String s = string.substring(position, end); position = end + 1; return s; }
    }
}
