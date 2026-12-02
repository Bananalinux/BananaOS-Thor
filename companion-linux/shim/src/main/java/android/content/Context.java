package android.content;

import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.content.res.Resources;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;

import java.io.File;

/** android.content.Context (abstract, as Android's); android.shim.AppContext is the base context the Linux host provides. */
public abstract class Context {
    public static final int MODE_PRIVATE = 0, MODE_APPEND = 0x8000, MODE_WORLD_READABLE = 1, MODE_WORLD_WRITEABLE = 2;
    public static final int RECEIVER_EXPORTED = 0x2, RECEIVER_NOT_EXPORTED = 0x4, RECEIVER_VISIBLE_TO_INSTANT_APPS = 0x1;
    public static final int BIND_AUTO_CREATE = 0x1;
    public static final String ACTIVITY_SERVICE = "activity";
    public static final String WINDOW_SERVICE = "window";
    public static final String INPUT_METHOD_SERVICE = "input_method";
    public static final String POWER_SERVICE = "power";
    public static final String CONNECTIVITY_SERVICE = "connectivity";
    public static final String WIFI_SERVICE = "wifi";
    public static final String DISPLAY_SERVICE = "display";
    public static final String AUDIO_SERVICE = "audio";
    public static final String BATTERY_SERVICE = "batterymanager";
    public static final String VIBRATOR_SERVICE = "vibrator";
    public static final String INPUT_SERVICE = "input";
    public static final String NSD_SERVICE = "servicediscovery";
    public static final String LAYOUT_INFLATER_SERVICE = "layout_inflater";
    public static final String CLIPBOARD_SERVICE = "clipboard";
    public static final String NOTIFICATION_SERVICE = "notification";
    public static final String STORAGE_SERVICE = "storage";
    public static final String USB_SERVICE = "usb";

    public Context() {}

    public abstract AssetManager getAssets();
    public abstract Resources getResources();
    public abstract PackageManager getPackageManager();
    public abstract ContentResolver getContentResolver();
    public abstract Looper getMainLooper();
    public java.util.concurrent.Executor getMainExecutor() { Handler h = new Handler(getMainLooper()); return h::post; }
    public abstract Context getApplicationContext();
    public abstract ApplicationInfo getApplicationInfo();
    public abstract String getPackageName();
    public abstract String getPackageCodePath();
    public abstract SharedPreferences getSharedPreferences(String name, int mode);
    public abstract boolean deleteSharedPreferences(String name);
    public abstract File getDataDir();
    public abstract File getFilesDir();
    public abstract File getNoBackupFilesDir();
    public abstract File getCacheDir();
    public abstract File getCodeCacheDir();
    public abstract File getExternalFilesDir(String type);
    public abstract File[] getExternalFilesDirs(String type);
    public abstract File getExternalCacheDir();
    public abstract File getObbDir();
    public abstract File getDir(String name, int mode);
    public abstract File getDatabasePath(String name);
    public abstract java.io.FileInputStream openFileInput(String name) throws java.io.FileNotFoundException;
    public abstract java.io.FileOutputStream openFileOutput(String name, int mode) throws java.io.FileNotFoundException;
    public abstract boolean deleteFile(String name);
    public abstract File getFileStreamPath(String name);
    public abstract String[] fileList();
    public abstract void startActivity(Intent intent);
    public abstract void startActivity(Intent intent, Bundle options);
    public abstract void sendBroadcast(Intent intent);
    public abstract Intent registerReceiver(BroadcastReceiver receiver, IntentFilter filter);
    public abstract Intent registerReceiver(BroadcastReceiver receiver, IntentFilter filter, int flags);
    public abstract void unregisterReceiver(BroadcastReceiver receiver);
    public abstract ComponentName startService(Intent service);
    public abstract ComponentName startForegroundService(Intent service);
    public abstract boolean stopService(Intent service);
    public abstract boolean bindService(Intent service, ServiceConnection conn, int flags);
    public abstract void unbindService(ServiceConnection conn);
    public abstract Object getSystemService(String name);
    public abstract String getSystemServiceName(Class<?> serviceClass);
    public abstract int checkSelfPermission(String permission);
    public abstract int checkPermission(String permission, int pid, int uid);
    public abstract Context createDisplayContext(Display display);
    public abstract Context createConfigurationContext(android.content.res.Configuration overrideConfiguration);
    public abstract Resources.Theme getTheme();
    public abstract void setTheme(int resid);

    public Display getDisplay() { throw new UnsupportedOperationException("Tried to obtain display from a Context not associated with one."); }
    public final String getString(int resId) { return getResources().getString(resId); }
    public final CharSequence getText(int resId) { return getResources().getText(resId); }

    @SuppressWarnings("unchecked")
    public final <T> T getSystemService(Class<T> serviceClass) {
        String name = getSystemServiceName(serviceClass);
        return name == null ? null : (T) getSystemService(name);
    }

    public void registerComponentCallbacks(ComponentCallbacks callback) { getApplicationContext().registerComponentCallbacks(callback); }
    public void unregisterComponentCallbacks(ComponentCallbacks callback) { getApplicationContext().unregisterComponentCallbacks(callback); }
}
