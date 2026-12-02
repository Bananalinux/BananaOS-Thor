package android.text;

import java.lang.reflect.Array;
import java.util.ArrayList;
import java.util.List;

/** android.text.SpannableStringBuilder: text plus spans that follow edits (start/end move with insertions and deletions). */
public class SpannableStringBuilder implements CharSequence, GetChars, Spannable, Editable, Appendable {
    static final class Span { Object what; int start, end, flags; Span(Object w, int s, int e, int f) { what = w; start = s; end = e; flags = f; } }

    final StringBuilder text;
    final List<Span> spans = new ArrayList<>();
    private InputFilter[] filters = new InputFilter[0];

    public SpannableStringBuilder() { this(""); }
    public SpannableStringBuilder(CharSequence text) { this(text, 0, text.length()); }
    public SpannableStringBuilder(CharSequence text, int start, int end) {
        this.text = new StringBuilder(end - start); this.text.append(text, start, end);
        if (text instanceof Spanned sp) {
            for (Object o : sp.getSpans(start, end, Object.class)) {
                int s = Math.max(sp.getSpanStart(o), start) - start, e = Math.min(sp.getSpanEnd(o), end) - start;
                if (s <= e) spans.add(new Span(o, s, e, sp.getSpanFlags(o)));
            }
        }
    }
    public static SpannableStringBuilder valueOf(CharSequence source) { return source instanceof SpannableStringBuilder s ? s : new SpannableStringBuilder(source); }

    @Override public int length() { return text.length(); }
    @Override public char charAt(int index) { return text.charAt(index); }
    @Override public String toString() { return text.toString(); }
    @Override public CharSequence subSequence(int start, int end) { return new SpannableStringBuilder(this, start, end); }
    @Override public void getChars(int start, int end, char[] dest, int destoff) { text.getChars(start, end, dest, destoff); }

    @Override public void setSpan(Object what, int start, int end, int flags) {
        if (start > end || start < 0 || end > length()) throw new IndexOutOfBoundsException("setSpan (" + start + " ... " + end + ") ends beyond length " + length());
        for (Span s : spans) if (s.what == what) { s.start = start; s.end = end; s.flags = flags; return; }
        spans.add(new Span(what, start, end, flags));
    }
    @Override public void removeSpan(Object what) { spans.removeIf(s -> s.what == what); }
    @Override public void clearSpans() { spans.clear(); }
    private Span find(Object tag) { for (Span s : spans) if (s.what == tag) return s; return null; }
    @Override public int getSpanStart(Object tag) { Span s = find(tag); return s == null ? -1 : s.start; }
    @Override public int getSpanEnd(Object tag) { Span s = find(tag); return s == null ? -1 : s.end; }
    @Override public int getSpanFlags(Object tag) { Span s = find(tag); return s == null ? 0 : s.flags; }
    @SuppressWarnings("unchecked")
    @Override public <T> T[] getSpans(int queryStart, int queryEnd, Class<T> kind) {
        List<T> out = new ArrayList<>();
        for (Span s : spans) {
            if (kind != null && !kind.isInstance(s.what)) continue;
            if (s.start > queryEnd || s.end < queryStart) continue;
            if (s.start != s.end && queryStart != queryEnd) { if (s.start == queryEnd || s.end == queryStart) continue; }
            out.add((T) s.what);
        }
        T[] arr = (T[]) Array.newInstance(kind == null ? Object.class : kind, out.size());
        return out.toArray(arr);
    }
    @Override public int nextSpanTransition(int start, int limit, Class kind) {
        for (Span s : spans) {
            if (kind != null && !kind.isInstance(s.what)) continue;
            if (s.start > start && s.start < limit) limit = s.start;
            if (s.end > start && s.end < limit) limit = s.end;
        }
        return limit;
    }

    @Override public SpannableStringBuilder replace(int st, int en, CharSequence source, int start, int end) {
        for (InputFilter f : filters) {
            CharSequence repl = f.filter(source, start, end, this, st, en);
            if (repl != null) { source = repl; start = 0; end = repl.length(); }
        }
        int removed = en - st, added = end - start, delta = added - removed;
        text.replace(st, en, source.subSequence(start, end).toString());
        List<Span> dead = new ArrayList<>();
        for (Span s : spans) {
            s.start = move(s.start, st, en, delta, (s.flags & 0x30) == 0x10);
            s.end = move(s.end, st, en, delta, (s.flags & 0x03) == 0x01);
            if (s.end < s.start) dead.add(s);
        }
        spans.removeAll(dead);
        if (source instanceof Spanned sp) {
            for (Object o : sp.getSpans(start, end, Object.class)) {
                int s = Math.max(sp.getSpanStart(o), start) - start + st, e = Math.min(sp.getSpanEnd(o), end) - start + st;
                if (s <= e) spans.add(new Span(o, s, e, sp.getSpanFlags(o)));
            }
        }
        return this;
    }
    /** a span point after replacing [st, en) by delta more chars: MARK points stay at the start of an insertion */
    private static int move(int p, int st, int en, int delta, boolean mark) {
        if (p < st) return p;
        if (p > en || (p == en && en > st)) return p + delta;
        if (p == st && en == st) return mark ? p : p + delta;
        return st + (p == en ? Math.max(0, en - st + delta) : 0);
    }
    @Override public SpannableStringBuilder replace(int st, int en, CharSequence text) { return replace(st, en, text, 0, text.length()); }
    @Override public SpannableStringBuilder insert(int where, CharSequence tb, int start, int end) { return replace(where, where, tb, start, end); }
    @Override public SpannableStringBuilder insert(int where, CharSequence tb) { return replace(where, where, tb, 0, tb.length()); }
    @Override public SpannableStringBuilder delete(int start, int end) { return replace(start, end, "", 0, 0); }
    @Override public SpannableStringBuilder append(CharSequence text) { int l = length(); return replace(l, l, text, 0, text.length()); }
    public SpannableStringBuilder append(CharSequence text, Object what, int flags) { int start = length(); append(text); setSpan(what, start, length(), flags); return this; }
    @Override public SpannableStringBuilder append(CharSequence text, int start, int end) { int l = length(); return replace(l, l, text, start, end); }
    @Override public SpannableStringBuilder append(char text) { return append(String.valueOf(text)); }
    @Override public void clear() { replace(0, length(), "", 0, 0); }
    @Override public void setFilters(InputFilter[] filters) { this.filters = filters == null ? new InputFilter[0] : filters; }
    @Override public InputFilter[] getFilters() { return filters; }
    @Override public boolean equals(Object o) { return o instanceof SpannableStringBuilder b && b.toString().equals(toString()); }
    @Override public int hashCode() { return toString().hashCode(); }
}
