package org.hypnos.launcher;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.Settings;
import android.util.Log;
import android.view.KeyEvent;

import java.io.File;
import java.text.Collator;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * The first run (docs/gaming-lineage/firstrun.md): FirstRun's pages, drawn by FirstRunView, with the real settings
 * behind them. It is an ordinary activity of the launcher in a task of its own, offered by Home once Home is up
 * (offer(), HomeActivity's one hook): it is never part of the boot, and if it fails, Home is what is left. It is
 * offered until it was finished once (every page skipped counts), at most FirstRun.MAX_OFFERS starts of the launcher.
 *
 * The settings are changed by HypnosFirstRun (android/homeboot/firstrun: a platform-signed provider; the launcher
 * holds none of those permissions): the system language (LocalePicker), Wi-Fi on, off and an open network joined
 * (WifiManager), the time zone (AlarmManager.setTimeZone) and network time, the card's state and its format
 * (StorageManager). What is too much for a page goes to the system's own screen: a network with a password to the
 * Wi-Fi panel (Settings.Panel.ACTION_WIFI). An image built without the helper (HYPNOS_FIRSTRUN=false) has no first
 * run: offer() looks for it. A helper that is there but does not answer leaves the pages running: the card is read
 * with the public StorageManager, and language, Wi-Fi and time zone are rows that open Settings' screens.
 *
 * Every call to the helper is made on a worker thread and posted back; one that throws is logged and the row simply
 * does not change. Nothing here is on Home's path.
 */
public final class FirstRunActivity extends Activity implements FirstRun.Host {
    private static final String TAG = "HypnosFirstRun";
    /** the button guide's intent: the Thor menu's Help page answers it (docs/gaming-lineage/firstrun.md, "The guide") */
    public static final String ACTION_GUIDE = "org.hypnos.action.BUTTON_GUIDE";
    public static final String EXTRA_FROM = "org.hypnos.extra.FROM";
    private static final Uri HELPER = Uri.parse("content://org.hypnos.firstrun");
    private static final String PREFS = "firstrun", KEY_DONE = "done", KEY_OFFERS = "offers";
    private static final long OFFER_DELAY_MS = 1500, POLL_MS = 1500;

    // ---- the hook ---------------------------------------------------------------------------------------------------
    private static boolean offered;

    /**
     * Home is up (HomeActivity.onResume): once per start of the launcher, a moment later, the first run is started
     * if it was never finished. Whatever goes wrong here is logged and Home stays as it is.
     */
    static void offer(final Activity home) {
        if (offered) return;
        offered = true;
        new Handler(Looper.getMainLooper()).postDelayed(() -> {
            try {
                SharedPreferences p = prefs(home);
                int offers = p.getInt(KEY_OFFERS, 0);
                if (!FirstRun.shouldOffer(p.getBoolean(KEY_DONE, false), offers)) return;
                if (home.isFinishing() || home.isDestroyed()) return;
                // (the helper's presence is the build's switch, HYPNOS_FIRSTRUN: an image without it has no first run)
                if (home.getPackageManager().resolveContentProvider(HELPER.getAuthority(), 0) == null) return;
                p.edit().putInt(KEY_OFFERS, offers + 1).apply();
                home.startActivity(new Intent(home, FirstRunActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            } catch (Throwable e) {
                Log.w(TAG, "the first run was not started", e);
            }
        }, OFFER_DELAY_MS);
    }

    private static SharedPreferences prefs(Context c) {
        // (device-protected: the answer is the same before and after the first unlock)
        return c.getApplicationContext().createDeviceProtectedStorageContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    // ---- the activity -----------------------------------------------------------------------------------------------
    private final Handler ui = new Handler(Looper.getMainLooper());
    private Handler worker;
    private HandlerThread thread;
    private FirstRun model;
    private FirstRunView view;
    private volatile boolean helper;
    private int page = -1, polls;
    private boolean away, resumed;
    private String diskId, cardPath;
    private final Runnable poll = this::poll;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        thread = new HandlerThread("firstrun");
        thread.start();
        worker = new Handler(thread.getLooper());
        Core.paletteAgain(this);
        model = new FirstRun(this, b != null ? b.getInt("page", 0) : 0);
        view = new FirstRunView(this, Core.tokens != null ? Core.tokens : Tokens.fallback(), getResources().getDisplayMetrics().density, model);
        setContentView(view);
        view.requestFocus();
        HomeActivity.immersive(this);
        HomeActivity.motionScale();
        model.guideAvailable(getPackageManager().resolveActivity(new Intent(ACTION_GUIDE), 0) != null);
        work(this::load);
    }

    @Override protected void onSaveInstanceState(Bundle b) { super.onSaveInstanceState(b); b.putInt("page", model.page()); }

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
        away = false;
        HomeActivity.immersive(this);
        ui.removeCallbacks(poll);
        ui.post(poll);
    }

    @Override protected void onPause() { super.onPause(); resumed = false; ui.removeCallbacks(poll); }

    @Override
    protected void onStop() {
        super.onStop();
        // Home pressed (or anything else in front that the pages did not open themselves): the pages go; they are
        // offered again at the launcher's next start, since nothing was finished
        if (!away && !isFinishing() && !isChangingConfigurations()) finish();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        ui.removeCallbacksAndMessages(null);
        thread.quitSafely();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (Keys.repeat(e)) return true;
        if (e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_START) {
            if (e.getAction() == KeyEvent.ACTION_DOWN) view.skip();
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    // (Back is the view's: B and Back go a page back there; on the first page nothing happens)
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() { }

    /** a job on the worker; what it throws is logged and dropped */
    private void work(Runnable r) {
        worker.post(() -> {
            try { r.run(); } catch (Throwable e) { Log.w(TAG, "a first-run step failed", e); }
        });
    }

    /** the model told on the main thread, then the view */
    private void tell(Runnable r) {
        ui.post(() -> {
            if (isDestroyed()) return;
            r.run();
            view.changed();
        });
    }

    /** a call to HypnosFirstRun: its Bundle, or null (no helper, not ok, anything thrown) */
    private Bundle call(String method, String arg, Bundle extras) {
        try {
            Bundle b = getContentResolver().call(HELPER, method, arg, extras);
            if (b == null) return null;
            if (!b.getBoolean("ok", false)) { Log.i(TAG, method + ": " + b.getString("error")); return null; }
            return b;
        } catch (Throwable e) {
            Log.i(TAG, method + ": " + e);
            return null;
        }
    }

    // ---- what the pages show (worker) --------------------------------------------------------------------------------
    private void load() {
        helper = call("state", null, null) != null;
        Log.i(TAG, helper ? "with HypnosFirstRun" : "no HypnosFirstRun in this image: Settings' screens for language, Wi-Fi and time");
        loadLocales();
        loadZones();
        readCard();
    }

    private void loadLocales() {
        Bundle b = helper ? call("locales", null, null) : null;
        String[] tags = b != null ? b.getStringArray("locales") : null;
        if (tags == null) tags = new String[0];
        final String current = b != null && b.getString("current") != null ? b.getString("current") : Locale.getDefault().toLanguageTag();
        // each language under its own name, in that name's order
        final List<String[]> list = new ArrayList<>();
        for (String t : tags) {
            Locale l = Locale.forLanguageTag(t);
            if (l.getLanguage().isEmpty()) continue;
            String n = l.getDisplayName(l);
            if (n.isEmpty()) continue;
            list.add(new String[] { t, n.substring(0, 1).toUpperCase(l) + n.substring(1) });
        }
        final Collator col = Collator.getInstance(Locale.ROOT);
        list.sort((x, y) -> col.compare(x[1], y[1]));
        final String[] t = new String[list.size()], n = new String[list.size()];
        for (int i = 0; i < t.length; i++) { t[i] = list.get(i)[0]; n[i] = list.get(i)[1]; }
        tell(() -> model.locales(t, n, current));
    }

    private void loadZones() {
        if (!helper) { tell(() -> model.zones(new String[0], new String[0], "")); return; }
        final long now = System.currentTimeMillis();
        List<String> ids = new ArrayList<>();
        for (String id : android.icu.util.TimeZone.getAvailableIDs(android.icu.util.TimeZone.SystemTimeZoneType.CANONICAL_LOCATION, null, null))
            if (FirstRun.zoneListed(id)) ids.add(id);
        // west to east, then by name
        ids.sort((x, y) -> {
            int a = java.util.TimeZone.getTimeZone(x).getOffset(now), c = java.util.TimeZone.getTimeZone(y).getOffset(now);
            return a != c ? Integer.compare(a, c) : x.substring(x.lastIndexOf('/') + 1).compareTo(y.substring(y.lastIndexOf('/') + 1));
        });
        final String[] i = ids.toArray(new String[0]), l = new String[i.length];
        for (int k = 0; k < i.length; k++) l[k] = FirstRun.zoneLabel(i[k], java.util.TimeZone.getTimeZone(i[k]).getOffset(now) / 60000);
        String cur = java.util.TimeZone.getDefault().getID();
        String canon = android.icu.util.TimeZone.getCanonicalID(cur);
        final String current = canon != null ? canon : cur;
        final boolean auto = Settings.Global.getInt(getContentResolver(), Settings.Global.AUTO_TIME, 1) != 0;
        tell(() -> { model.zones(i, l, current); model.autoTime(auto); });
    }

    /** every POLL_MS while a page that waits on something is in front: Wi-Fi's state and networks, the card */
    private void poll() {
        ui.removeCallbacks(poll);
        if (!resumed || model.finished()) return;
        if (page == FirstRun.WIFI) {
            // (a join that never ends is taken as failed after FirstRun.JOIN_TIMEOUT_MS: the row becomes retryable)
            int v = model.version;
            model.tick(android.os.SystemClock.uptimeMillis());
            if (model.version != v) view.changed();
            final boolean scan = polls++ % 3 == 0;
            work(() -> readWifi(scan));
        }
        else if (page == FirstRun.STORAGE) work(this::readCard);
        else return;
        ui.postDelayed(poll, POLL_MS);
    }

    private void readWifi(boolean scan) {
        boolean on;
        String ssid = "";
        Bundle s = helper ? call("wifiState", null, null) : null;
        if (s != null) {
            on = s.getBoolean("enabled");
            ssid = s.getString("ssid", "");
        } else {
            WifiManager w = getSystemService(WifiManager.class);
            on = w != null && w.isWifiEnabled();
            // (the network's name needs a permission the launcher does not hold: connected is all that is known)
            ConnectivityManager cm = getSystemService(ConnectivityManager.class);
            NetworkCapabilities nc = cm == null ? null : cm.getNetworkCapabilities(cm.getActiveNetwork());
            if (on && nc != null && nc.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) ssid = "Wi-Fi network";
        }
        final boolean o = on;
        final String id = ssid;
        tell(() -> model.wifi(o, id));
        if (!scan || !on || !helper) return;
        Bundle n = call("wifiScan", null, null);
        if (n == null) return;
        final String[] names = n.getStringArray("ssid"), sec = n.getStringArray("security");
        final int[] level = n.getIntArray("level");
        if (names == null || sec == null || level == null) return;
        // strongest first; one row per name (the strongest of a name's entries)
        Integer[] order = new Integer[names.length];
        for (int i = 0; i < order.length; i++) order[i] = i;
        Arrays.sort(order, (x, y) -> level[y] != level[x] ? Integer.compare(level[y], level[x]) : names[x].compareTo(names[y]));
        List<Integer> keep = new ArrayList<>();
        for (Integer i : order) {
            boolean dup = false;
            for (Integer k : keep) dup |= names[k].equals(names[i]);
            if (!dup) keep.add(i);
        }
        final String[] a = new String[keep.size()], b = new String[keep.size()];
        final int[] c = new int[keep.size()];
        for (int i = 0; i < a.length; i++) { a[i] = names[keep.get(i)]; b[i] = sec[keep.get(i)]; c[i] = level[keep.get(i)]; }
        tell(() -> model.networks(a, b, c));
    }

    private void readCard() {
        int state = FirstRun.CARD_NONE;
        String name = "the card", path = null, id = null;
        long size = 0;
        boolean format = false;
        Bundle b = helper ? call("card", null, null) : null;
        if (b != null) {
            String s = b.getString("state", "none");
            id = b.getString("diskId");
            String desc = b.getString("description");
            if (desc != null && !desc.isEmpty()) name = desc;
            size = b.getLong("size", 0);
            switch (s) {
                case "mounted": path = b.getString("path"); state = FirstRun.CARD_PLAIN; break;
                case "checking": state = FirstRun.CARD_CHECKING; break;
                case "formatting": state = FirstRun.CARD_FORMATTING; break;
                case "unmountable": case "unsupported": state = FirstRun.CARD_UNREADABLE; format = id != null; break;
                default: state = FirstRun.CARD_NONE;
            }
        } else {
            // the public API: a removable volume and its state
            StorageManager sm = getSystemService(StorageManager.class);
            for (StorageVolume v : sm.getStorageVolumes()) {
                if (!v.isRemovable()) continue;
                String d = v.getDescription(this);
                if (d != null && !d.isEmpty()) name = d;
                String st = v.getState();
                if (Environment.MEDIA_MOUNTED.equals(st) && v.getDirectory() != null) {
                    path = v.getDirectory().getPath();
                    state = FirstRun.CARD_PLAIN;
                } else if (Environment.MEDIA_CHECKING.equals(st)) state = FirstRun.CARD_CHECKING;
                else if (Environment.MEDIA_UNMOUNTABLE.equals(st) || Environment.MEDIA_NOFS.equals(st)) state = FirstRun.CARD_UNREADABLE;
                else continue;
                break;
            }
        }
        String games = "";
        if (state == FirstRun.CARD_PLAIN && path != null) {
            File dir = new File(path);
            if (size <= 0) size = dir.getTotalSpace();
            if (new File(dir, "roms").isDirectory()) { state = FirstRun.CARD_READY; games = name + " > roms"; }
        }
        final int st = state;
        final String n = name, sz = FirstRun.size(size), g = games, p = path, disk = id;
        final boolean f = format;
        tell(() -> { cardPath = p; diskId = disk; model.card(st, n, sz, g, f); });
    }

    // ---- FirstRun.Host (main thread) ---------------------------------------------------------------------------------
    @Override public void page(int p) {
        page = p;
        polls = 0;
        if (resumed) { ui.removeCallbacks(poll); ui.post(poll); }
    }

    @Override public void setLocale(String tag) { work(() -> call("setLocale", tag, null)); }

    @Override public void localeSettings() { open(new Intent(Settings.ACTION_LOCALE_SETTINGS), null); }

    @Override public void dateSettings() { open(new Intent(Settings.ACTION_DATE_SETTINGS), null); }

    @Override public void setWifi(boolean on) {
        if (!helper) { wifiPanel(); return; }
        work(() -> { call("setWifiEnabled", Boolean.toString(on), null); readWifi(false); });
    }

    @Override public void connect(String ssid) {
        Bundle x = new Bundle();
        x.putString("ssid", ssid);
        x.putString("security", "open");
        // (refused: the row says it could not connect and A tries again; "Other network" is the panel)
        work(() -> { if (call("wifiConnect", null, x) == null) tell(() -> model.joinFailed(ssid)); });
    }

    @Override public void wifiPanel() { open(new Intent(Settings.Panel.ACTION_WIFI), new Intent(Settings.ACTION_WIFI_SETTINGS)); }

    @Override public void setTimeZone(String id) { work(() -> call("setTimeZone", id, null)); }

    @Override public void setAutoTime(boolean on) { work(() -> call("setAutoTime", Boolean.toString(on), null)); }

    @Override public void useCard() {
        final String p = cardPath;
        if (p == null) return;
        work(() -> {
            File roms = new File(p, "roms");
            if (!roms.mkdirs() && !roms.isDirectory()) Log.w(TAG, "the games folder could not be made: " + roms);
            readCard();
            Core.storageChanged(); // (the launcher reads its games from the card from now on)
        });
    }

    @Override public void formatCard() {
        final String id = diskId;
        if (id == null) return;
        Bundle x = new Bundle();
        x.putString("diskId", id);
        x.putBoolean("confirm", true); // (FirstRun asked twice on the row that names the card)
        work(() -> { call("formatCard", null, x); readCard(); });
    }

    @Override public void guide() {
        try {
            startActivity(new Intent(ACTION_GUIDE).putExtra(EXTRA_FROM, "firstrun").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException e) {
            Log.i(TAG, "no button guide answers: " + e);
        }
    }

    @Override public void finish() {
        if (model != null && model.finished()) {
            prefs(this).edit().putBoolean(KEY_DONE, true).apply();
            final Context app = getApplicationContext();
            // (the helper's own record, for whoever else asks it; on a thread that outlives the activity's)
            if (helper) new Thread(() -> {
                try { app.getContentResolver().call(HELPER, "finish", null, null); } catch (Throwable e) { Log.i(TAG, "finish: " + e); }
            }, "firstrun-finish").start();
        }
        super.finish();
        overridePendingTransition(android.R.anim.fade_in, android.R.anim.fade_out);
    }

    /** one of the system's own screens over the pages (they stay under it and are polled again on return) */
    private void open(Intent first, Intent second) {
        away = true;
        try {
            startActivity(first);
        } catch (RuntimeException e) {
            if (second == null) { away = false; Log.i(TAG, "no screen for " + first.getAction()); return; }
            try { startActivity(second); } catch (RuntimeException e2) { away = false; Log.i(TAG, "no screen for " + second.getAction()); }
        }
    }
}
