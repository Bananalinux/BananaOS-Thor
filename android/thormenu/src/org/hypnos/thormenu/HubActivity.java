package org.hypnos.thormenu;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.display.DisplayManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.StatFs;
import android.os.SystemClock;
import android.os.SystemProperties;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.WindowManager;

import java.io.File;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * HypnOS settings on the screen (docs/gaming-lineage/settings.md): HubModel's pages drawn by a MenuView, on the bottom
 * screen. It is opened by an intent anyone may send (ACTION, optionally EXTRA_PAGE = one of HubModel.KEYS): the
 * launcher's options sheet, the Thor menu's "HypnOS settings" and "More controller settings" rows. Started on another
 * screen (the launcher's top one), it starts itself again on the menu's screen, so a caller needs no display logic.
 *
 * This class is the device's side of HubModel (Port: hypnos-hwd, the launcher's bridge, the navigation bar's property,
 * what the build and the storage say) and its view (Screen: a MenuView in hub mode). Everything slow runs on ThorMenu's
 * worker thread. It needs no permission ThorMenu didn't have, but one: the launcher's signature permission for its
 * bridge (org.hypnos.launcher.permission.HUB).
 */
public final class HubActivity extends Activity implements MenuView.Callbacks, HubModel.Port, HubModel.Screen {
    public static final String ACTION = "org.hypnos.settings.OPEN", EXTRA_PAGE = "page";
    private static final String EXTRA_MOVED = "org.hypnos.thormenu.moved";
    static final Uri LAUNCHER = Uri.parse("content://org.hypnos.launcher.hub");
    static final String NAVBAR = "persist.hypnos.navbar", UPDATER = "org.lineageos.updater";
    private static final String TAG = "ThorMenu";

    private MenuView view;
    private HubModel model;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private boolean gone, started;

    /** the intent that opens the hub (page: one of HubModel.KEYS, or null for the list of pages) */
    static Intent intent(Context c, String page) {
        Intent i = new Intent(c, HubActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        if (page != null) i.putExtra(EXTRA_PAGE, page);
        return i;
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        overrideActivityTransition(OVERRIDE_TRANSITION_OPEN, 0, 0);
        overrideActivityTransition(OVERRIDE_TRANSITION_CLOSE, 0, 0);
        // the bottom screen (the Thor menu's own rule: the top one when the bottom is off, the TV when docked)
        final Display want = App.menu().controls.menuDisplay();
        final Display here = getDisplay();
        if (here != null && want != null && here.getDisplayId() != want.getDisplayId() && !getIntent().getBooleanExtra(EXTRA_MOVED, false)) {
            ActivityOptions o = ActivityOptions.makeBasic();
            o.setLaunchDisplayId(want.getDisplayId());
            try {
                startActivity(intent(this, getIntent().getStringExtra(EXTRA_PAGE)).putExtra(EXTRA_MOVED, true), o.toBundle());
                gone = true;
                finish();
                overridePendingTransition(0, 0);
                return;
            } catch (RuntimeException e) {
                Log.w(TAG, "the hub stays on this screen", e);
            }
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED);
        view = new MenuView(this, this, Palette.read(this));
        view.setHub(HubModel.FOOTER, HubModel.FOOTER_KEY, HubModel.FOOTER_HELP);
        setContentView(view);
        view.requestFocus();
        model = new HubModel(this);
        model.attach(this, pageOf(getIntent()));
    }

    /** the first run's "Show the button guide" (FirstRunActivity.ACTION_GUIDE): the Help page */
    public static final String ACTION_GUIDE = "org.hypnos.action.BUTTON_GUIDE";

    private static int pageOf(Intent i) {
        final String p = i == null ? null : ACTION_GUIDE.equals(i.getAction()) ? "help" : i.getStringExtra(EXTRA_PAGE);
        for (int k = 0; p != null && k < HubModel.KEYS.length; k++) if (HubModel.KEYS[k].equals(p)) return k;
        return HubModel.HUB;
    }

    @Override
    protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        setIntent(i);
        final int p = pageOf(i);
        if (model != null && p != HubModel.HUB && p != model.page()) model.open(p);
    }

    @Override
    protected void onStart() {
        super.onStart();
        // back from Android's Settings or the updater: what they changed is read again
        if (model != null && started) model.reload();
        started = true;
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (model != null) model.stop();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        gone = true;
        ui.removeCallbacksAndMessages(null);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (view == null) return super.dispatchKeyEvent(e);
        if (App.menu().thorKey(e)) return true;
        if (model.key(e.getKeyCode(), e.getScanCode(), e.getAction() == KeyEvent.ACTION_DOWN, e.getRepeatCount())) return true;
        return view.dispatchKeyEvent(e) || super.dispatchKeyEvent(e);
    }

    // ---- MenuView's callbacks ------------------------------------------------------------------------------------------
    @Override public void changed(Row r) { model.changed(r); }
    @Override public void action(Row r) { model.action(r); }
    @Override public void footer(int i) { model.footer(i); }
    @Override public void tab(int i) { model.tab(i); }
    @Override public void close() { model.back(); }

    // ---- HubModel.Screen -----------------------------------------------------------------------------------------------
    @Override public void page(String[] tabs, List<Row>[] rows, int tab, int sel, int dir) { view.setPage(tabs, rows, tab, sel, dir); }
    @Override public void title(String s) { view.setTitle(s); }
    @Override public void chip(String s) { view.setStats(s); }
    @Override public void art(int mode, Guide.Label[] labels) { view.setArt(mode, labels); }
    @Override public void lit(int mask) { view.setLit(mask); }
    @Override public void redraw() { view.invalidate(); }
    @Override public int sel() { return view.sel(); }

    // ---- HubModel.Port -------------------------------------------------------------------------------------------------
    @Override public String hwd(String line) { return Hwd.request(line); }

    @Override
    public boolean launcher(String method, String arg) {
        try {
            return getContentResolver().call(LAUNCHER, method, arg, null) != null;
        } catch (RuntimeException e) {
            Log.i(TAG, "the launcher's bridge: " + e);
            return false;
        }
    }

    @Override
    public boolean navbar(boolean shown) {
        try {
            SystemProperties.set(NAVBAR, shown ? "shown" : "hidden");
            return true;
        } catch (RuntimeException e) {
            Log.w(TAG, NAVBAR, e);
            return false;
        }
    }

    @Override
    public void worker(Object token, Runnable job, long delayMs) {
        final Handler w = App.menu().worker;
        if (token != null) w.removeCallbacksAndMessages(token);
        w.postAtTime(job, token, SystemClock.uptimeMillis() + delayMs);
    }

    @Override public void ui(Runnable r) { ui.post(() -> { if (!gone) r.run(); }); }
    @Override public void later(Runnable r, long ms) { ui.postDelayed(r, ms); }
    @Override public void cancel(Runnable r) { ui.removeCallbacks(r); }
    @Override public long now() { return SystemClock.uptimeMillis(); }

    @Override
    public void open(String what) {
        Intent i = what.equals("updater") ? getPackageManager().getLaunchIntentForPackage(UPDATER)
            : new Intent(android.provider.Settings.ACTION_SETTINGS);
        if (i == null) return;
        ActivityOptions o = ActivityOptions.makeBasic();
        final Display d = getDisplay();
        if (d != null) o.setLaunchDisplayId(d.getDisplayId());
        try {
            startActivity(i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), o.toBundle());
        } catch (RuntimeException e) {
            Log.w(TAG, what, e);
        }
    }

    /** B from the list of pages: the view's exit plays, then the window goes without an animation of its own */
    @Override
    public void leave() {
        if (gone) return;
        view.animateOut(() -> {
            if (gone) return;
            gone = true;
            finish();
            overridePendingTransition(0, 0);
        });
    }

    /** (worker) everything the pages show; what can't be read is left empty, and its row is then left out or dimmed */
    @Override
    public HubModel.State load() {
        final HubModel.State s = new HubModel.State();
        final String caps = Hwd.request("CAPS");
        s.caps = caps == null ? "" : caps;
        s.pad = Options.kv(Hwd.request("PAD"));
        final String remap = Hwd.request("PAD REMAP");
        final Map<String, String> rm = new HashMap<>(Options.kv(remap));
        if (remap != null) rm.put("state", remap.trim().split("\\s+")[0]); // (its first word: on, off)
        s.remap = rm;
        s.padFirmware = s.pad.get("firmware") == null ? "" : s.pad.get("firmware");

        try {
            final Bundle b = getContentResolver().call(LAUNCHER, "state", null, null);
            if (b != null) {
                s.launcher = true;
                s.roms = b.getString("roms", "");
                s.games = b.getInt("games", -1);
                s.systems = b.getInt("systems", 0);
                s.noCover = b.getInt("noCover", -1);
                s.backdrop = b.getBoolean("backdrop", true);
                final String[] sys = b.getStringArray("emuSystem"), app = b.getStringArray("emuApp");
                final int[] st = b.getIntArray("emuState");
                if (sys != null && app != null && st != null && sys.length == app.length && sys.length == st.length) {
                    s.emuSystem = sys; s.emuApp = app; s.emuState = st;
                }
            }
        } catch (RuntimeException e) {
            Log.i(TAG, "the launcher's bridge: " + e);
        }

        final String nav = SystemProperties.get(NAVBAR, "");
        s.navbar = nav.equals("shown") ? Boolean.TRUE : nav.equals("hidden") ? Boolean.FALSE : null;
        final Display[] all = getSystemService(DisplayManager.class).getDisplays();
        final java.util.ArrayList<String> names = new java.util.ArrayList<>(), infos = new java.util.ArrayList<>();
        for (Display d : all) {
            final int kind = Options.panelKind(Controls.uniqueId(d));
            final String name = kind == Options.SCREEN_TOP ? "Top screen" : kind == Options.SCREEN_BOTTOM ? "Bottom screen"
                : Sys.isExternal(d) ? "TV or monitor" : null;
            if (name == null) continue; // (virtual displays: a recording, a cast)
            final Display.Mode m = d.getMode();
            names.add(name);
            infos.add(m.getPhysicalWidth() + " x " + m.getPhysicalHeight() + " · " + Math.round(m.getRefreshRate()) + " Hz"
                + (Controls.isLit(d.getState()) ? "" : " · off"));
        }
        s.display = names.toArray(new String[0]);
        s.displayInfo = infos.toArray(new String[0]);

        final String lineage = SystemProperties.get("ro.lineage.version", "");
        s.version = lineage.isEmpty() ? Build.DISPLAY : lineage;
        s.edition = SystemProperties.get("ro.hypnos.edition", "");
        s.android = Build.VERSION.RELEASE_OR_CODENAME;
        s.device = Build.MODEL;
        boolean updater = !SystemProperties.get("lineage.updater.uri", "").isEmpty();
        if (updater) {
            try { getPackageManager().getPackageInfo(UPDATER, 0); } catch (PackageManager.NameNotFoundException e) { updater = false; }
        }
        s.updater = updater;

        s.storage = space(Environment.getDataDirectory());
        try {
            for (StorageVolume v : getSystemService(StorageManager.class).getStorageVolumes()) {
                final File dir = v.getDirectory();
                if (dir != null && v.isRemovable() && Environment.MEDIA_MOUNTED.equals(v.getState())) { s.card = space(dir); break; }
            }
        } catch (RuntimeException e) {
            Log.i(TAG, "the card: " + e);
        }
        final ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(mi);
        if (mi.totalMem > 0) s.memory = gb(mi.availMem) + " free of " + gb(mi.totalMem);
        return s;
    }

    /** "91 GB free of 235 GB", or "" when the folder can't be measured */
    private static String space(File dir) {
        try {
            final StatFs f = new StatFs(dir.getPath());
            return f.getTotalBytes() <= 0 ? "" : gb(f.getAvailableBytes()) + " free of " + gb(f.getTotalBytes());
        } catch (RuntimeException e) {
            return "";
        }
    }

    static String gb(long bytes) {
        final double g = bytes / 1e9;
        return g >= 10 ? Math.round(g) + " GB" : Math.round(g * 10) / 10.0 + " GB";
    }
}
