package android.view;

import android.graphics.Rect;

public final class WindowMetrics {
    private final Rect bounds;
    public WindowMetrics(Rect bounds) { this.bounds = bounds; }
    public Rect getBounds() { return new Rect(bounds); }
    public WindowInsets getWindowInsets() { return null; }
}
