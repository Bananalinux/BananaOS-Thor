package android.shim;

import android.view.View;

/** Haptic feedback: the Thor's rumble is not driven from the companion on Linux (a hook for the host). */
public final class Haptics {
    private Haptics() {}
    public interface Sink { boolean perform(View v, int constant); }
    private static volatile Sink sink = (v, c) -> false;
    public static void set(Sink s) { sink = s; }
    public static boolean perform(View v, int constant) { return v.isHapticFeedbackEnabled() && sink.perform(v, constant); }
}
