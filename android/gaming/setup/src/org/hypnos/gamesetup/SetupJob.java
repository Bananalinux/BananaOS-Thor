/*
 * HypnosGameSetup's one job: after boot, with Home already on screen, install the APKs the image ships in
 * /product/etc/hypnos/apks/ as ordinary apps (android/system/emulators/Android.bp says why not as system apps),
 * then give the allowlisted ones all-files access. Low priority, in the background, at most once per boot; nothing
 * on the boot path waits for it. docs/gaming-lineage/gaming.md, "First-boot installs".
 */
package org.hypnos.gamesetup;

import android.app.PendingIntent;
import android.app.job.JobInfo;
import android.app.job.JobParameters;
import android.app.job.JobScheduler;
import android.app.job.JobService;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.os.Process;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public class SetupJob extends JobService {
    static final String TAG = "HypnosGameSetup";
    static final int JOB_ID = 0x6a6d;   /* "jm" */
    static final File APK_DIR = new File("/product/etc/hypnos/apks");
    static final File ALLOWLIST = new File("/product/etc/hypnos/gaming/storage-allowlist.conf");
    static final String PREFS = "setup";
    static final String KEY_INSTALLED = "installed_by_us";
    /** progress for the launcher and the menu (StatusProvider; this broadcast, receivers need STATUS_PERMISSION) */
    static final String ACTION_STATUS = "org.hypnos.gamesetup.STATUS";
    static final String STATUS_PERMISSION = "org.hypnos.gamesetup.permission.READ_STATUS";
    private static final String ACTION_COMMITTED = "org.hypnos.gamesetup.COMMITTED";
    /** the legacy storage permissions an emulator targeting Android 10 or older still asks for */
    private static final String[] STORAGE_PERMISSIONS = {
        "android.permission.READ_EXTERNAL_STORAGE", "android.permission.WRITE_EXTERNAL_STORAGE",
    };

    private volatile boolean mStopped;
    private Thread mWorker;

    /** queued after boot: no sooner than a minute in (the first launcher frames and the first game come first) */
    static void schedule(Context c) {
        JobScheduler js = c.getSystemService(JobScheduler.class);
        if (js.getPendingJob(JOB_ID) != null) return;
        JobInfo job = new JobInfo.Builder(JOB_ID, new ComponentName(c, SetupJob.class))
                .setMinimumLatency(60_000)
                .setRequiresStorageNotLow(true)
                .setPriority(JobInfo.PRIORITY_LOW)
                .build();
        js.schedule(job);
    }

    @Override
    public boolean onStartJob(JobParameters params) {
        mStopped = false;
        mWorker = new Thread(() -> {
            Process.setThreadPriority(Process.THREAD_PRIORITY_BACKGROUND);
            boolean again = false;
            try {
                again = run();
            } catch (RuntimeException e) {
                Log.e(TAG, "setup failed", e);
            }
            jobFinished(params, again);
        }, TAG);
        mWorker.start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        mStopped = true;   /* the APK being written finishes; the rest wait for the next run */
        return true;
    }

    /**
     * @return whether to run again (stopped part way). The status says the run is over however it ends (done,
     * stopped part way, or an exception): a frontend never waits on a run that isn't happening.
     */
    boolean run() {
        Status status = new Status(this);
        try {
            return installAll(status);
        } finally {
            status.done();
        }
    }

    private boolean installAll(Status status) {
        File[] apks = APK_DIR.listFiles((d, n) -> n.endsWith(".apk"));
        if (apks == null) apks = new File[0];
        Arrays.sort(apks);
        SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        Set<String> ours = Plan.parseRecord(prefs.getString(KEY_INSTALLED, ""));
        PackageManager pm = getPackageManager();

        for (File apk : apks) {
            if (mStopped) return true;
            PackageInfo shipped = pm.getPackageArchiveInfo(apk.getPath(), PackageManager.GET_SIGNING_CERTIFICATES);
            if (shipped == null) {
                Log.w(TAG, apk + ": not an APK this Android can read");
                continue;
            }
            String pkg = shipped.packageName;
            PackageInfo installed = installedInfo(pm, pkg);
            if (installed != null && !ours.contains(pkg) && installedByUs(pm, pkg)) {
                // (an install whose answer came after install() stopped waiting: ours all the same, so an uninstall by
                // the owner is never undone at the next boot)
                ours.add(pkg);
                prefs.edit().putString(KEY_INSTALLED, Plan.formatRecord(ours)).commit();
            }
            Plan.Action a = Plan.decide(installed == null ? -1 : installed.getLongVersionCode(),
                    shipped.getLongVersionCode(), ours.contains(pkg),
                    installed == null || !disjoint(digests(installed), digests(shipped)));
            Log.i(TAG, pkg + " " + shipped.getLongVersionCode() + ": " + a);
            if (a != Plan.Action.INSTALL && a != Plan.Action.UPGRADE) {
                status.set(pkg, a == Plan.Action.KEEP ? Status.INSTALLED : a.name().toLowerCase(java.util.Locale.ROOT));
                continue;
            }
            status.set(pkg, Status.INSTALLING);
            if (install(apk, pkg)) {
                ours.add(pkg);
                prefs.edit().putString(KEY_INSTALLED, Plan.formatRecord(ours)).commit();
                status.set(pkg, Status.INSTALLED);
            } else {
                status.set(pkg, Status.FAILED);
            }
        }
        grantStorage();
        return false;
    }

    private static PackageInfo installedInfo(PackageManager pm, String pkg) {
        try {
            return pm.getPackageInfo(pkg, PackageManager.GET_SIGNING_CERTIFICATES);
        } catch (PackageManager.NameNotFoundException e) {
            return null;
        }
    }

    private boolean installedByUs(PackageManager pm, String pkg) {
        try {
            return getPackageName().equals(pm.getInstallSourceInfo(pkg).getInstallingPackageName());
        } catch (PackageManager.NameNotFoundException | RuntimeException e) {
            return false;
        }
    }

    static Set<String> digests(PackageInfo pi) {
        Set<String> out = new HashSet<>();
        if (pi == null || pi.signingInfo == null) return out;
        Signature[] sigs = pi.signingInfo.hasMultipleSigners()
                ? pi.signingInfo.getApkContentsSigners() : pi.signingInfo.getSigningCertificateHistory();
        if (sigs == null) return out;
        for (Signature s : sigs) {
            try {
                byte[] d = MessageDigest.getInstance("SHA-256").digest(s.toByteArray());
                StringBuilder b = new StringBuilder();
                for (byte x : d) b.append(String.format("%02x", x));
                out.add(b.toString());
            } catch (NoSuchAlgorithmException e) {
                throw new IllegalStateException(e);
            }
        }
        return out;
    }

    private static boolean disjoint(Set<String> a, Set<String> b) {
        for (String x : a) if (b.contains(x)) return false;
        return true;
    }

    /** one APK through a PackageInstaller session, as an ordinary app; waits for the result */
    private boolean install(File apk, String pkg) {
        PackageInstaller pi = getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams p =
                new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        p.setAppPackageName(pkg);
        p.setSize(apk.length());
        p.setInstallReason(PackageManager.INSTALL_REASON_DEVICE_SETUP);
        p.setPackageSource(PackageInstaller.PACKAGE_SOURCE_OTHER);
        p.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
        /* the legacy storage permissions are "restricted": allowlisted at install, as a store would */
        p.setWhitelistedRestrictedPermissions(PackageInstaller.SessionParams.RESTRICTED_PERMISSIONS_ALL);

        final int[] result = {PackageInstaller.STATUS_FAILURE};
        final String[] message = {null};
        CountDownLatch latch = new CountDownLatch(1);
        String action = ACTION_COMMITTED + "." + pkg;
        BroadcastReceiver r = new BroadcastReceiver() {
            @Override
            public void onReceive(Context c, Intent i) {
                result[0] = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
                message[0] = i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
                latch.countDown();
            }
        };
        registerReceiver(r, new IntentFilter(action), Context.RECEIVER_NOT_EXPORTED);
        int id = -1;
        try {
            id = pi.createSession(p);
            try (PackageInstaller.Session s = pi.openSession(id)) {
                try (InputStream in = new FileInputStream(apk);
                     OutputStream out = s.openWrite("base.apk", 0, apk.length())) {
                    byte[] buf = new byte[1 << 20];
                    for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
                    s.fsync(out);
                }
                Intent done = new Intent(action).setPackage(getPackageName());
                PendingIntent pend = PendingIntent.getBroadcast(this, id, done,
                        PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_MUTABLE);
                s.commit(pend.getIntentSender());
            }
            if (!latch.await(10, TimeUnit.MINUTES)) {
                Log.e(TAG, pkg + ": no answer from the installer");
                return false;
            }
            if (result[0] != PackageInstaller.STATUS_SUCCESS) {
                Log.e(TAG, pkg + ": install failed: " + result[0] + " " + message[0]);
                return false;
            }
            return true;
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, pkg + ": install failed", e);
            if (id >= 0) {
                try {
                    pi.abandonSession(id);
                } catch (RuntimeException ignored) {
                    /* already committed or gone */
                }
            }
            return false;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        } finally {
            unregisterReceiver(r);
        }
    }

    /** all-files access (and an old target's storage permissions) for each allowlisted app, by its signer */
    void grantStorage() {
        Plan.Allowlist list;
        try {
            list = Plan.Allowlist.parse(new String(Files.readAllBytes(ALLOWLIST.toPath()), StandardCharsets.UTF_8));
        } catch (IOException e) {
            Log.w(TAG, "no allowlist at " + ALLOWLIST + ": nothing granted");
            return;
        }
        for (String problem : list.problems) Log.w(TAG, ALLOWLIST + " " + problem);
        PackageManager pm = getPackageManager();
        for (String pkg : list.packages()) {
            PackageInfo pi;
            try {
                pi = pm.getPackageInfo(pkg, PackageManager.GET_SIGNING_CERTIFICATES
                        | PackageManager.GET_PERMISSIONS);
            } catch (PackageManager.NameNotFoundException e) {
                continue;
            }
            if (!list.allows(pkg, digests(pi))) {
                Log.w(TAG, pkg + ": signed by a certificate the allowlist doesn't name; not granted");
                continue;
            }
            ApplicationInfo ai = pi.applicationInfo;
            Set<String> asked = new HashSet<>(Arrays.asList(
                    pi.requestedPermissions == null ? new String[0] : pi.requestedPermissions));
            try {
                if (asked.contains("android.permission.MANAGE_EXTERNAL_STORAGE")) {
                    SystemCalls.allowAllFilesAccess(this, ai.uid, pkg);
                }
                for (String perm : STORAGE_PERMISSIONS) {
                    if (asked.contains(perm) && !SystemCalls.isGranted(this, pkg, perm)) {
                        SystemCalls.grant(this, pkg, perm, Process.myUserHandle());
                    }
                }
                Log.i(TAG, pkg + ": storage access granted");
            } catch (RuntimeException e) {
                Log.e(TAG, pkg + ": grant failed", e);
            }
        }
    }
}
