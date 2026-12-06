package org.bananaos.thormenu;

import android.content.SharedPreferences;
import android.os.IBinder;
import android.os.Parcel;
import android.os.ParcelFileDescriptor;
import android.os.ResultReceiver;
import android.util.Log;

import java.io.FileInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

/**
 * Opt-in "deep sleep" (agent 6's design, docs/gaming-lineage/perf.md "Deep sleep"): with the screen off, Doze is
 * forced into deep idle at once, instead of after the framework's own wait, so background jobs, alarms, network and
 * wakelocks of every non-exempt app are held until the screen comes on. Off by default and marked risky in the
 * menu: messengers and downloads stop until wake.
 *
 * How: the same as `cmd deviceidle force-idle deep` / `cmd deviceidle unforce`, without a shell. The command is sent
 * to the "deviceidle" binder as a shell-command transaction (Binder.SHELL_COMMAND_TRANSACTION, '_CMD'), whose
 * parcel Binder.onTransact reads as: in, out, err file descriptors, the arguments, a ShellCallback (may be null) and
 * a ResultReceiver (frameworks/base core/java/android/os/Binder.java). DeviceIdleController's "force-idle" and
 * "unforce" only check DEVICE_POWER (protectionLevel signature|role: ThorMenu's platform key has it), at
 * apex/jobscheduler/service/java/com/android/server/DeviceIdleController.java, onShellCommand. Deep idle must be
 * enabled (config_enableAutoPowerModes: LineageOS's vendor/lineage overlay sets it true).
 *
 * Unchecked on a device: SELinux must let system_server write to ThorMenu's pipe (fd use and fifo write from
 * system_server to platform_app). If it can't, the command fails and nothing changes (logged).
 */
final class DeepSleep {
    private static final String TAG = Menu.TAG;
    static final String PREF = "deep_sleep";
    private static final int SHELL_COMMAND_TRANSACTION = ('_' << 24) | ('C' << 16) | ('M' << 8) | 'D';

    private final SharedPreferences prefs;
    private boolean forced;

    DeepSleep(SharedPreferences prefs) { this.prefs = prefs; }

    boolean enabled() { return prefs.getBoolean(PREF, false); }

    boolean setEnabled(boolean on) {
        prefs.edit().putBoolean(PREF, on).apply();
        if (!on && forced) unforce();
        return true;
    }

    /** (worker) the screen went off */
    void screenOff() {
        if (!enabled()) return;
        String out = run("force-idle", "deep");
        forced = out != null && out.contains("Now forced");
        Log.i(TAG, "deep sleep: " + (out == null ? "failed" : out.trim()));
    }

    /** (worker) the screen came on, or ThorMenu (re)started: Doze back to its own rules */
    void unforce() {
        String out = run("unforce");
        forced = false;
        if (out == null) Log.w(TAG, "deep sleep: unforce failed");
    }

    /** a deviceidle shell command; its output, or null */
    static String run(String... args) {
        IBinder b;
        try {
            b = (IBinder) Class.forName("android.os.ServiceManager").getMethod("getService", String.class).invoke(null, "deviceidle");
        } catch (Throwable e) {
            Log.w(TAG, "deviceidle", e);
            return null;
        }
        if (b == null) return null;
        ParcelFileDescriptor[] in = null, out = null;
        Parcel data = Parcel.obtain(), reply = Parcel.obtain();
        try {
            in = ParcelFileDescriptor.createPipe();
            out = ParcelFileDescriptor.createPipe();
            in[1].close(); // (no input: the reader sees the end at once)
            in[1] = null;
            data.writeFileDescriptor(in[0].getFileDescriptor());
            data.writeFileDescriptor(out[1].getFileDescriptor());
            data.writeFileDescriptor(out[1].getFileDescriptor());
            data.writeStringArray(args);
            data.writeStrongBinder(null);                      // ShellCallback
            new ResultReceiver(null).writeToParcel(data, 0);   // (the exit code; unused)
            b.transact(SHELL_COMMAND_TRANSACTION, data, reply, 0);
            out[1].close();
            out[1] = null;
            byte[] buf = new byte[4096];
            StringBuilder s = new StringBuilder();
            try (FileInputStream r = new ParcelFileDescriptor.AutoCloseInputStream(out[0])) {
                out[0] = null;
                for (int n; (n = r.read(buf)) > 0;) s.append(new String(buf, 0, n, StandardCharsets.UTF_8));
            }
            return s.toString();
        } catch (Throwable e) {
            Log.w(TAG, "deviceidle " + String.join(" ", args), e);
            return null;
        } finally {
            data.recycle();
            reply.recycle();
            close(in);
            close(out);
        }
    }

    private static void close(ParcelFileDescriptor[] p) {
        if (p == null) return;
        for (ParcelFileDescriptor f : p) if (f != null) try { f.close(); } catch (IOException e) { /* closing */ }
    }
}
