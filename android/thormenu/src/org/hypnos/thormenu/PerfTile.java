package org.hypnos.thormenu;

import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

/**
 * A Quick Settings tile for the performance mode: a tap moves on to the next one (Power saving, Balanced, High,
 * Max: Options.PERF), the same backend as the menu's row (Controls.setPerf: the profiled game's profile while one is
 * in front, else the system-wide mode). The tile's work is done on the menu's worker thread, never SystemUI's binder
 * thread.
 */
public final class PerfTile extends TileService {
    private int at = -1;

    @Override
    public void onStartListening() {
        Menu m = App.menu();
        m.worker.post(() -> {
            Controls.Snapshot s = m.controls.load();
            m.ui.post(() -> show(s.perf));
        });
    }

    @Override
    public void onClick() {
        Menu m = App.menu();
        final int next = Options.step(at, 1, Options.PERF.length);
        show(next);
        m.worker.post(() -> m.controls.setPerf(next, m.profiles.active()));
    }

    private void show(int i) {
        at = i;
        Tile t = getQsTile();
        if (t == null) return;
        t.setLabel("Performance");
        t.setSubtitle(i >= 0 ? Options.PERF[i].label : "—");
        t.setState(i < 0 ? Tile.STATE_UNAVAILABLE : i == 1 ? Tile.STATE_INACTIVE : Tile.STATE_ACTIVE);
        t.updateTile();
    }
}
