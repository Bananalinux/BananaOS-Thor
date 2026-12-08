package org.hypnos.launcher;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * The launcher's side of HypnOS settings (docs/gaming-lineage/settings.md). The hub itself lives in ThorMenu
 * (org.hypnos.thormenu.HubActivity); what it shows about the library is the launcher's to know, so it asks here:
 * content://org.hypnos.launcher.hub, call() only, for holders of org.hypnos.launcher.permission.HUB (signature).
 *
 *   state              a Bundle: roms (the games folder), games, systems, noCover (games without box art), backdrop,
 *                      and per system that has games: emuSystem (its name), emuApp (its emulator's name) and
 *                      emuState (0 no entry in the launch table, 1 not installed, 2 installed)
 *   rescan             the library read again; returns when it has been (20 s at most)
 *   backdrop on|off    the "backdrop" preference, as the options sheet's row sets it
 *
 * And the one call the launcher makes: open(), the options sheet's "HypnOS settings".
 */
public class HubBridge extends ContentProvider {
    static final String ACTION_OPEN = "org.hypnos.settings.OPEN";
    static final int NONE = 0, MISSING = 1, INSTALLED = 2;

    /** HypnOS settings, from the options sheet: ThorMenu's activity puts itself on the bottom screen */
    static void open(Context c) {
        try {
            c.startActivity(new Intent(ACTION_OPEN).setPackage("org.hypnos.thormenu").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException e) {
            Log.w(Core.TAG, "HypnOS settings didn't open", e);
        }
    }

    @Override public boolean onCreate() { return true; }

    @Override
    public Bundle call(String method, String arg, Bundle extras) {
        final Context c = getContext();
        if (c == null || method == null) return null;
        switch (method) {
            case "state":
                return state(c);
            case "rescan": {
                final CountDownLatch done = new CountDownLatch(1);
                final Runnable heard = done::countDown;
                Core.ui.post(() -> { Core.listen(heard); Core.reload(); });
                try { done.await(20, TimeUnit.SECONDS); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
                Core.ui.post(() -> Core.unlisten(heard));
                return new Bundle();
            }
            case "backdrop":
                c.getSharedPreferences("hypnos", Context.MODE_PRIVATE).edit().putBoolean("backdrop", !"off".equals(arg)).apply();
                Core.ui.post(HomeActivity::refresh);
                return new Bundle();
            default:
                return null;
        }
    }

    private static Bundle state(Context c) {
        final Library lib = Core.library;
        final LaunchTable table = Core.table;
        final PackageManager pm = c.getPackageManager();
        int games = 0, with = 0, noCover = 0;
        final List<String> names = new ArrayList<>(), apps = new ArrayList<>();
        final List<Integer> states = new ArrayList<>();
        for (Library.Sys s : lib.systems) {
            if (s.games.isEmpty()) continue;
            with++;
            games += s.games.size();
            for (Library.Game g : s.games) if (g.cover == null) noCover++;
            final LaunchTable.Entry e = table.find(s.id, Core.setting("launch." + s.id));
            names.add(s.name.isEmpty() ? s.id : s.name);
            if (e == null) { apps.add(""); states.add(NONE); continue; }
            if (!e.page().isEmpty()) { apps.add("HypnOS"); states.add(INSTALLED); continue; }
            final String core = LaunchTable.coreOf(s.run, Core.setting("core." + s.id), e.core);
            final String pkg = LaunchTable.expand(e.pkg, "", core);
            String label = pkg;
            int state = MISSING;
            try {
                label = String.valueOf(pm.getApplicationLabel(pm.getApplicationInfo(pkg, 0)));
                state = INSTALLED;
            } catch (PackageManager.NameNotFoundException | RuntimeException x) { /* (not installed: its package name is all there is) */ }
            apps.add(core == null || core.isEmpty() || label.contains(core) ? label : label + " (" + core + ")");
            states.add(state);
        }
        final Bundle b = new Bundle();
        b.putString("roms", String.valueOf(Core.roms));
        b.putInt("games", games);
        b.putInt("systems", with);
        b.putInt("noCover", noCover);
        b.putBoolean("backdrop", c.getSharedPreferences("hypnos", Context.MODE_PRIVATE).getBoolean("backdrop", true));
        b.putStringArray("emuSystem", names.toArray(new String[0]));
        b.putStringArray("emuApp", apps.toArray(new String[0]));
        final int[] st = new int[states.size()];
        for (int i = 0; i < st.length; i++) st[i] = states.get(i);
        b.putIntArray("emuState", st);
        return b;
    }

    // (call() only: nothing to query or change through the other verbs)
    @Override public Cursor query(Uri u, String[] p, String s, String[] a, String o) { return null; }
    @Override public String getType(Uri u) { return null; }
    @Override public Uri insert(Uri u, ContentValues v) { return null; }
    @Override public int delete(Uri u, String s, String[] a) { return 0; }
    @Override public int update(Uri u, ContentValues v, String s, String[] a) { return 0; }
}
