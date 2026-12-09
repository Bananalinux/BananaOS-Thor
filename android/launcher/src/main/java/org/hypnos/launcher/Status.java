package org.hypnos.launcher;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.wifi.WifiManager;
import android.os.BatteryManager;
import android.text.format.DateFormat;

import java.util.ArrayList;
import java.util.Date;
import java.util.List;

/**
 * The status the screens show: the time (a broadcast each minute: no timer of our own), the battery and Wi-Fi.
 * Listeners are called on the main thread when something changed; while no screen listens nothing is registered.
 */
final class Status {
    /** the time, the short date beside it on the top screen ("Mon, Dec 7", in the locale's order) and the long one */
    static String time = "", day = "", date = "";
    static int battery = -1, wifi = -1;
    static boolean charging;

    private static final List<Runnable> listeners = new ArrayList<>();
    private static ConnectivityManager.NetworkCallback netCb;
    private static final BroadcastReceiver receiver = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) { if (read(c, i)) changed(); }
    };

    static void listen(Context c, Runnable r) {
        Context app = c.getApplicationContext();
        if (listeners.isEmpty()) {
            IntentFilter f = new IntentFilter();
            f.addAction(Intent.ACTION_TIME_TICK);
            f.addAction(Intent.ACTION_TIME_CHANGED);
            f.addAction(Intent.ACTION_TIMEZONE_CHANGED);
            f.addAction(Intent.ACTION_BATTERY_CHANGED);
            Intent sticky = app.registerReceiver(receiver, f);
            read(app, sticky);
            ConnectivityManager cm = app.getSystemService(ConnectivityManager.class);
            netCb = new ConnectivityManager.NetworkCallback() {
                @Override public void onCapabilitiesChanged(Network n, NetworkCapabilities nc) { wifiFrom(nc); }
                @Override public void onLost(Network n) { Core.ui.post(() -> { wifi = -1; changed(); }); }
            };
            try { cm.registerDefaultNetworkCallback(netCb, Core.ui); } catch (RuntimeException e) { netCb = null; }
        }
        listeners.add(r);
        r.run();
    }

    static void unlisten(Context c, Runnable r) {
        listeners.remove(r);
        if (!listeners.isEmpty()) return;
        Context app = c.getApplicationContext();
        try { app.unregisterReceiver(receiver); } catch (RuntimeException ignored) { }
        if (netCb != null) { try { app.getSystemService(ConnectivityManager.class).unregisterNetworkCallback(netCb); } catch (RuntimeException ignored) { } netCb = null; }
    }

    private static void wifiFrom(NetworkCapabilities nc) {
        int level = -1;
        if (nc.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) {
            int rssi = nc.getSignalStrength();
            level = rssi == NetworkCapabilities.SIGNAL_STRENGTH_UNSPECIFIED ? 3 : WifiManager.calculateSignalLevel(rssi, 4);
        }
        final int l = level;
        Core.ui.post(() -> { if (wifi != l) { wifi = l; changed(); } });
    }

    private static boolean read(Context c, Intent battery) {
        Date now = new Date();
        String t = DateFormat.getTimeFormat(c).format(now);
        String d = DateFormat.format("EEEE, MMMM d", now).toString();
        String dy = DateFormat.format(DateFormat.getBestDateTimePattern(java.util.Locale.getDefault(), "EEEMMMd"), now).toString();
        boolean ch = !t.equals(time) || !d.equals(date) || !dy.equals(day);
        time = t; date = d; day = dy;
        if (battery != null && Intent.ACTION_BATTERY_CHANGED.equals(battery.getAction())) {
            int lvl = battery.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), scale = battery.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
            int pct = lvl < 0 ? -1 : lvl * 100 / Math.max(1, scale);
            int st = battery.getIntExtra(BatteryManager.EXTRA_STATUS, 0);
            boolean chg = st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL;
            ch |= pct != Status.battery || chg != charging;
            Status.battery = pct; charging = chg;
        }
        return ch;
    }

    private static void changed() { for (Runnable r : new ArrayList<>(listeners)) r.run(); }

    private Status() { }
}
