package androidx.core.view.accessibility;

import android.view.View;

public interface AccessibilityViewCommand {
    boolean perform(View view, CommandArguments arguments);
    abstract class CommandArguments {}
}
