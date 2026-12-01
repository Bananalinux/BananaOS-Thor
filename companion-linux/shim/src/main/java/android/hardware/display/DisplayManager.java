package android.hardware.display;

import android.os.Handler;
import android.view.Display;

import java.util.ArrayList;
import java.util.List;

/** One display (the bottom screen); no presentation displays on Linux (the top screen belongs to the game). */
public final class DisplayManager {
    public static final String DISPLAY_CATEGORY_PRESENTATION = "android.hardware.display.category.PRESENTATION";

    public interface DisplayListener {
        void onDisplayAdded(int displayId);
        void onDisplayRemoved(int displayId);
        void onDisplayChanged(int displayId);
    }

    private final List<Display> displays = new ArrayList<>();
    private final List<DisplayListener> listeners = new ArrayList<>();

    public DisplayManager(Display main) { displays.add(main); }

    public Display getDisplay(int displayId) { for (Display d : displays) if (d.getDisplayId() == displayId) return d; return null; }
    public Display[] getDisplays() { return displays.toArray(new Display[0]); }
    public Display[] getDisplays(String category) {
        if (DISPLAY_CATEGORY_PRESENTATION.equals(category)) {
            List<Display> l = new ArrayList<>();
            for (Display d : displays) if ((d.getFlags() & Display.FLAG_PRESENTATION) != 0) l.add(d);
            return l.toArray(new Display[0]);
        }
        return getDisplays();
    }
    public void registerDisplayListener(DisplayListener listener, Handler handler) { listeners.add(listener); }
    public void unregisterDisplayListener(DisplayListener listener) { listeners.remove(listener); }

    /** test / host hook: another display appears (ShadowDisplayManager.addDisplay) */
    public void addDisplay(Display d) { displays.add(d); for (DisplayListener l : new ArrayList<>(listeners)) l.onDisplayAdded(d.getDisplayId()); }
}
