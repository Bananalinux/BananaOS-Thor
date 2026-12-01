package android.shim;

import android.content.*;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.content.res.Resources;
import android.os.Bundle;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.view.Display;

import java.io.*;
import java.util.*;

/**
 * The base Context of the Linux port (Android's ContextImpl): the app's private storage under Env.dataDir(), the assets
 * directory, one display (the bottom screen) and the system services the companion asks for. Starting another app's activity
 * goes to the Launcher seam.
 */
public class AppContext extends Context {
    public static final String PACKAGE = "app.dsforever.companion";
    /** upstream's versionName / versionCode at the pinned commit (app/build.gradle.kts) */
    public static final String VERSION_NAME = "1.0.44";
    public static final int VERSION_CODE = 1547;

    private static volatile AppContext current;
    private static volatile Resources system;

    private final File data;
    private final AssetManager assets;
    private final DisplayMetrics metrics = new DisplayMetrics();
    private final Configuration config = new Configuration();
    private final Resources resources;
    private final Display display;
    private Context app;
    private final Map<String, Object> services = new HashMap<>();
    private final PackageManager pm = new Pm();
    private final ContentResolver resolver = new Resolver();
    private final ApplicationInfo info;
    private final Map<BroadcastReceiver, IntentFilter> receivers = new LinkedHashMap<>();
    private final Set<String> granted = new HashSet<>();

    public AppContext(File data, File assetsDir, int width, int height, float density) {
        this.data = data;
        this.assets = new AssetManager(assetsDir);
        metrics.widthPixels = width; metrics.heightPixels = height;
        metrics.density = density; metrics.scaledDensity = density; metrics.densityDpi = Math.round(density * 160);
        metrics.xdpi = metrics.densityDpi; metrics.ydpi = metrics.densityDpi;
        config.screenWidthDp = Math.round(width / density); config.screenHeightDp = Math.round(height / density);
        config.smallestScreenWidthDp = Math.min(config.screenWidthDp, config.screenHeightDp);
        config.densityDpi = metrics.densityDpi;
        config.orientation = width >= height ? Configuration.ORIENTATION_LANDSCAPE : Configuration.ORIENTATION_PORTRAIT;
        resources = new Resources(assets, metrics, config);
        display = new Display(Display.DEFAULT_DISPLAY, "Built-in Screen", width, height, Env.refreshRate(), metrics);
        info = new ApplicationInfo() {};
        info.packageName = PACKAGE;
        info.nativeLibraryDir = new File(data, "lib").getPath();
        info.dataDir = data.getPath();
        info.sourceDir = new File(data, "base.apk").getPath();
        info.targetSdkVersion = 35;
        info.flags = 0;
        system = resources;
        current = this;
    }

    /** the context made from Env (the app's real run) */
    public static AppContext fromEnv() { return new AppContext(Env.dataDir(), Env.assetsDir(), Env.width(), Env.height(), Env.density()); }

    public static AppContext current() { return current; }
    public static Resources systemResources() { return system; }

    public void setApplication(Context app) { this.app = app; }
    public void grant(String permission) { granted.add(permission); }
    public void putService(String name, Object service) { services.put(name, service); }

    private static File mk(File f) { f.mkdirs(); return f; }

    @Override public AssetManager getAssets() { return assets; }
    @Override public Resources getResources() { return resources; }
    @Override public PackageManager getPackageManager() { return pm; }
    @Override public ContentResolver getContentResolver() { return resolver; }
    @Override public Looper getMainLooper() { return Looper.getMainLooper(); }
    @Override public Context getApplicationContext() { return app != null ? app : this; }
    @Override public ApplicationInfo getApplicationInfo() { return info; }
    @Override public String getPackageName() { return PACKAGE; }
    @Override public String getPackageCodePath() { return info.sourceDir; }
    @Override public SharedPreferences getSharedPreferences(String name, int mode) { return Prefs.get(new File(data, "shared_prefs"), name); }
    @Override public boolean deleteSharedPreferences(String name) { return new File(new File(data, "shared_prefs"), name + ".json").delete(); }
    @Override public File getDataDir() { return mk(data); }
    @Override public File getFilesDir() { return mk(new File(data, "files")); }
    @Override public File getNoBackupFilesDir() { return mk(new File(data, "no_backup")); }
    @Override public File getCacheDir() { return mk(new File(data, "cache")); }
    @Override public File getCodeCacheDir() { return mk(new File(data, "code_cache")); }
    @Override public File getExternalFilesDir(String type) { File f = new File(data, "external/files"); if (type != null) f = new File(f, type); return mk(f); }
    @Override public File[] getExternalFilesDirs(String type) { return new File[]{getExternalFilesDir(type)}; }
    @Override public File getExternalCacheDir() { return mk(new File(data, "external/cache")); }
    @Override public File getObbDir() { return mk(new File(data, "obb")); }
    @Override public File getDir(String name, int mode) { return mk(new File(data, "app_" + name)); }
    @Override public File getDatabasePath(String name) { return new File(mk(new File(data, "databases")), name); }
    @Override public FileInputStream openFileInput(String name) throws FileNotFoundException { return new FileInputStream(new File(getFilesDir(), name)); }
    @Override public FileOutputStream openFileOutput(String name, int mode) throws FileNotFoundException { return new FileOutputStream(new File(getFilesDir(), name), (mode & MODE_APPEND) != 0); }
    @Override public boolean deleteFile(String name) { return new File(getFilesDir(), name).delete(); }
    @Override public File getFileStreamPath(String name) { return new File(getFilesDir(), name); }
    @Override public String[] fileList() { String[] l = getFilesDir().list(); return l == null ? new String[0] : l; }

    @Override public void startActivity(Intent intent) { startActivity(intent, null); }
    @Override public void startActivity(Intent intent, Bundle options) { Launcher.get().startActivity(this, intent); }
    @Override public void sendBroadcast(Intent intent) {
        List<Map.Entry<BroadcastReceiver, IntentFilter>> l;
        synchronized (receivers) { l = new ArrayList<>(receivers.entrySet()); }
        for (Map.Entry<BroadcastReceiver, IntentFilter> e : l) if (e.getValue().matchAction(intent.getAction())) e.getKey().onReceive(this, intent);
    }
    @Override public Intent registerReceiver(BroadcastReceiver receiver, IntentFilter filter) { return registerReceiver(receiver, filter, 0); }
    @Override public Intent registerReceiver(BroadcastReceiver receiver, IntentFilter filter, int flags) {
        if (receiver != null) synchronized (receivers) { receivers.put(receiver, filter); }
        return Launcher.get().stickyBroadcast(filter);
    }
    @Override public void unregisterReceiver(BroadcastReceiver receiver) {
        synchronized (receivers) { if (receivers.remove(receiver) == null) throw new IllegalArgumentException("Receiver not registered: " + receiver); }
    }
    @Override public ComponentName startService(Intent service) { return Launcher.get().startService(this, service); }
    @Override public ComponentName startForegroundService(Intent service) { return startService(service); }
    @Override public boolean stopService(Intent service) { return Launcher.get().stopService(this, service); }
    @Override public boolean bindService(Intent service, ServiceConnection conn, int flags) { return false; }
    @Override public void unbindService(ServiceConnection conn) {}

    @Override public Object getSystemService(String name) {
        synchronized (services) {
            Object s = services.get(name);
            if (s == null) { s = Services.make(this, name); if (s != null) services.put(name, s); }
            return s;
        }
    }
    @Override public String getSystemServiceName(Class<?> c) { return Services.nameOf(c); }
    @Override public int checkSelfPermission(String permission) { return checkPermission(permission, 0, 0); }
    @Override public int checkPermission(String permission, int pid, int uid) {
        return granted.contains(permission) || Launcher.get().hasPermission(permission) ? PackageManager.PERMISSION_GRANTED : PackageManager.PERMISSION_DENIED;
    }
    @Override public Context createDisplayContext(Display d) { return this; }
    @Override public Context createConfigurationContext(Configuration c) { return this; }
    @Override public Resources.Theme getTheme() { return resources.newTheme(); }
    @Override public void setTheme(int resid) {}
    @Override public Display getDisplay() { return display; }
    public Display display() { return display; }

    private final List<ComponentCallbacks> callbacks = new ArrayList<>();
    @Override public void registerComponentCallbacks(ComponentCallbacks c) { Context a = getApplicationContext(); if (a != this) a.registerComponentCallbacks(c); else callbacks.add(c); }
    @Override public void unregisterComponentCallbacks(ComponentCallbacks c) { Context a = getApplicationContext(); if (a != this) a.unregisterComponentCallbacks(c); else callbacks.remove(c); }

    /** Android's PackageManager for this one app; other packages are not installed */
    private final class Pm extends PackageManager {
        @Override public PackageInfo getPackageInfo(String packageName, int flags) throws NameNotFoundException {
            if (!PACKAGE.equals(packageName)) throw new NameNotFoundException(packageName);
            PackageInfo p = new PackageInfo();
            p.packageName = PACKAGE; p.versionName = VERSION_NAME; p.setLongVersionCode(VERSION_CODE);
            p.applicationInfo = info;
            p.firstInstallTime = p.lastUpdateTime = data.lastModified();
            return p;
        }
        @Override public ApplicationInfo getApplicationInfo(String packageName, int flags) throws NameNotFoundException {
            if (!PACKAGE.equals(packageName)) throw new NameNotFoundException(packageName);
            return info;
        }
        @Override public CharSequence getApplicationLabel(ApplicationInfo i) { return "DS Forever"; }
        @Override public Intent getLaunchIntentForPackage(String packageName) {
            return PACKAGE.equals(packageName) ? new Intent(Intent.ACTION_MAIN).setPackage(PACKAGE) : Launcher.get().launchIntentFor(packageName);
        }
        @Override public boolean hasSystemFeature(String name) { return Launcher.get().hasFeature(name); }
        @Override public List<ResolveInfo> queryIntentServices(Intent intent, int flags) { return new ArrayList<>(); }
    }

    private static final class Resolver extends ContentResolver {
        Resolver() { super(); }
    }
}
