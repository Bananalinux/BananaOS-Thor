package android.widget;

import android.content.Context;
import android.view.Gravity;

/** Button: a clickable, centred TextView (the companion gives it its own background). */
public class Button extends TextView {
    protected Button() { super(); }
    public Button(Context context) { this(context, null); }
    public Button(Context context, android.util.AttributeSet attrs) {
        super(context, attrs);
        setClickable(true);
        setFocusable(true);
        setGravity(Gravity.CENTER);
        setAllCaps(true);
    }
    public Button(Context context, android.util.AttributeSet attrs, int defStyleAttr) { this(context, attrs); }
    @Override public CharSequence getAccessibilityClassName() { return Button.class.getName(); }
}
