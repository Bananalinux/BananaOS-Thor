package android.text.style;

import android.graphics.Typeface;
import android.text.TextPaint;

public class StyleSpan extends MetricAffectingSpan {
    private final int style;
    public StyleSpan(int style) { this.style = style; }
    public int getStyle() { return style; }
    @Override public void updateDrawState(TextPaint tp) { apply(tp); }
    @Override public void updateMeasureState(TextPaint tp) { apply(tp); }
    private void apply(TextPaint tp) { Typeface old = tp.getTypeface(); int s = (old == null ? 0 : old.getStyle()) | style; tp.setTypeface(Typeface.create(old, s)); }
}
