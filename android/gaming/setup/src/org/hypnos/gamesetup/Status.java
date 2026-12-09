/*
 * What the first-boot installs are doing, for the launcher and the Thor menu: kept in a preferences file (so it
 * survives this process), answered by StatusProvider, and broadcast on every change
 * (org.hypnos.gamesetup.STATUS, extras "package" and "state"; "state" = "done" when the run ends) to receivers
 * holding org.hypnos.gamesetup.permission.READ_STATUS. A frontend about to start a game whose emulator is
 * "installing" waits for "installed" or says so.
 */
package org.hypnos.gamesetup;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;

final class Status {
    static final String FILE = "status";
    static final String KEY_RUNNING = "@running";
    static final String INSTALLING = "installing";
    static final String INSTALLED = "installed";
    static final String FAILED = "failed";

    private final Context mContext;
    private final SharedPreferences mPrefs;

    Status(Context c) {
        mContext = c;
        mPrefs = c.getSharedPreferences(FILE, Context.MODE_PRIVATE);
        mPrefs.edit().putBoolean(KEY_RUNNING, true).commit();
    }

    /**
     * At boot, before the job (which waits a minute or more): no run is going on, and an install the last boot
     * didn't finish (the device turned off part way) is not "installing" any more; the job decides it again.
     */
    static void afterBoot(Context c) {
        SharedPreferences p = c.getSharedPreferences(FILE, Context.MODE_PRIVATE);
        SharedPreferences.Editor e = p.edit().putBoolean(KEY_RUNNING, false);
        for (java.util.Map.Entry<String, ?> x : p.getAll().entrySet())
            if (INSTALLING.equals(x.getValue())) e.remove(x.getKey());
        e.apply();
    }

    void set(String pkg, String state) {
        mPrefs.edit().putString(pkg, state).commit();
        send(pkg, state);
    }

    void done() {
        mPrefs.edit().putBoolean(KEY_RUNNING, false).commit();
        send(null, "done");
    }

    private void send(String pkg, String state) {
        Intent i = new Intent(SetupJob.ACTION_STATUS).putExtra("state", state);
        if (pkg != null) i.putExtra("package", pkg);
        mContext.sendBroadcast(i, SetupJob.STATUS_PERMISSION);
    }
}
