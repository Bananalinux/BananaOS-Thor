package android.widget;

import android.content.Context;
import android.view.Gravity;

/**
 * Button: a clickable, centred TextView with Android's Material button defaults (Widget.Material.Button, the theme an app gets on
 * Android 14 and under Robolectric): at least 48 dp high and 88 dp wide, 14 sp text in sans-serif-medium, all caps. What the
 * companion sets afterwards (its own background, padding, size and colour) overrides them, as on Android.
 */
public class Button extends TextView {
    protected Button() { super(); }
    public Button(Context context) { this(context, null); }
    public Button(Context context, android.util.AttributeSet attrs) {
        super(context, attrs);
        setClickable(true);
        setFocusable(true);
        setGravity(Gravity.CENTER);
        setAllCaps(true);
        float dp = context.getResources().getDisplayMetrics().density;
        setMinimumHeight((int) (48 * dp + 0.5f));
        setMinimumWidth((int) (88 * dp + 0.5f)); setMinWidth((int) (88 * dp + 0.5f));
        setTextSize(android.util.TypedValue.COMPLEX_UNIT_SP, 14f);
        setTypeface(android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.NORMAL));
    }
    public Button(Context context, android.util.AttributeSet attrs, int defStyleAttr) { this(context, attrs); }
    @Override public CharSequence getAccessibilityClassName() { return Button.class.getName(); }
}
