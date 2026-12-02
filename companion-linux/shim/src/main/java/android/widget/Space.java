package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.util.AttributeSet;
import android.view.View;

/** An empty gap: draws nothing, measures as Android's (its minimum size, up to an AT_MOST bound, or the EXACTLY size). */
public final class Space extends View {
    protected Space() { super(); }
    public Space(Context context) { super(context); if (getVisibility() == VISIBLE) setVisibility(INVISIBLE); }
    public Space(Context context, AttributeSet attrs) { this(context); }

    @Override public void draw(Canvas canvas) {}

    private static int size(int size, int spec) {
        int mode = MeasureSpec.getMode(spec), s = MeasureSpec.getSize(spec);
        switch (mode) {
            case MeasureSpec.AT_MOST: return Math.min(size, s);
            case MeasureSpec.EXACTLY: return s;
            default: return size;
        }
    }

    @Override protected void onMeasure(int w, int h) {
        setMeasuredDimension(size(getSuggestedMinimumWidth(), w), size(getSuggestedMinimumHeight(), h));
    }
}
