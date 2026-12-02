package androidx.core.view;

import android.view.View;
import androidx.core.view.accessibility.AccessibilityViewCommand;

/** Accessibility actions (TalkBack) have no Linux counterpart: the action is accepted and never invoked. */
public class ViewCompat {
    public static int addAccessibilityAction(View view, CharSequence label, AccessibilityViewCommand command) { return 0; }
}
