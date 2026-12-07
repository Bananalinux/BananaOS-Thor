package org.hypnos.launcher;

import java.util.ArrayList;
import java.util.List;

/**
 * The tray of minimized apps (docs/gaming-lineage/gestures.md, "Minimized on Android"): which tasks the player put
 * away, from which screen, newest first, and the pad's selection in it. A minimized app is a task behind its screen's
 * home, alive as after Home; this list is what lets it be pulled up again with one move.
 *
 *   - at most MAX chips; the oldest drops off (its app is still in recents, like any other)
 *   - minimizing an app already here moves its chip to the front
 *   - a chip goes when it is restored or closed, or when its task is gone (prune, each time the tray opens)
 *   - in memory only: the launcher is a persistent process, and after a reboot there is nothing to restore
 *
 * Plain Java (the picture is whatever the caller keeps in `art`), used on the main thread; tests/java covers it.
 */
final class Tray {
    static final int MAX = 8;

    static final class Chip {
        final int taskId;
        final String pkg, label;
        /** the display it was minimized from: restored there */
        final int display;
        long when;
        /** the picture the view draws (the launcher keeps a Tile here) */
        Object art;

        Chip(int taskId, String pkg, String label, int display, long when) {
            this.taskId = taskId; this.pkg = pkg; this.label = label; this.display = display; this.when = when;
        }
    }

    private final List<Chip> chips = new ArrayList<>();
    private int selected;

    int size() { return chips.size(); }

    Chip get(int i) { return chips.get(i); }

    boolean isEmpty() { return chips.isEmpty(); }

    /** an app was minimized: its chip at the front (one chip per task) */
    Chip add(int taskId, String pkg, String label, int display, long when) {
        remove(taskId);
        Chip c = new Chip(taskId, pkg, label, display, when);
        chips.add(0, c);
        while (chips.size() > MAX) chips.remove(chips.size() - 1);
        selected = 0;
        return c;
    }

    /** the chip of a task, or null */
    Chip find(int taskId) {
        for (Chip c : chips) if (c.taskId == taskId) return c;
        return null;
    }

    /** a chip restored, closed or gone; the selection stays on the same place (or the last chip) */
    Chip remove(int taskId) {
        for (int i = 0; i < chips.size(); i++) {
            if (chips.get(i).taskId != taskId) continue;
            Chip c = chips.remove(i);
            if (selected > i || selected >= chips.size()) selected = Math.max(0, selected - 1);
            return c;
        }
        return null;
    }

    /**
     * Only the chips whose task the system still has: alive holds the task ids of the recent tasks (n of them).
     * Returns how many went.
     */
    int prune(int[] alive, int n) {
        int gone = 0;
        for (int i = chips.size() - 1; i >= 0; i--) {
            boolean keep = false;
            for (int k = 0; k < n && !keep; k++) keep = alive[k] == chips.get(i).taskId;
            if (!keep) { remove(chips.get(i).taskId); gone++; }
        }
        return gone;
    }

    // ---- the pad's selection (Thor + R1, alt-tab style) ----------------------------------------------------------------

    /** the tray opened: the newest chip selected */
    void open() { selected = 0; }

    /** the next older chip, round to the newest after the oldest */
    void next() { if (!chips.isEmpty()) selected = (selected + 1) % chips.size(); }

    /** the next newer chip, round to the oldest before the newest */
    void prev() { if (!chips.isEmpty()) selected = (selected - 1 + chips.size()) % chips.size(); }

    int selectedIndex() { return chips.isEmpty() ? -1 : Math.min(selected, chips.size() - 1); }

    /** the selected chip, or null when the tray is empty */
    Chip selection() { int i = selectedIndex(); return i < 0 ? null : chips.get(i); }
}
