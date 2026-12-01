package android.shim;

import android.content.Context;
import android.view.Display;
import android.view.WindowManager;

/** Context.getSystemService: the services the companion asks for, Linux-backed where it matters. */
public final class Services {
    private Services() {}

    static Object make(AppContext ctx, String name) {
        switch (name) {
            case Context.WINDOW_SERVICE: return (WindowManager) ctx::display;
            case Context.ACTIVITY_SERVICE: return new android.app.ActivityManager();
            case Context.INPUT_METHOD_SERVICE: return new android.view.inputmethod.InputMethodManager();
            case Context.POWER_SERVICE: return new android.os.PowerManager();
            case Context.DISPLAY_SERVICE: return new android.hardware.display.DisplayManager(ctx.display());
            case Context.BATTERY_SERVICE: return new android.os.BatteryManager();
            case Context.CONNECTIVITY_SERVICE: return new android.net.ConnectivityManager() {};
            case Context.WIFI_SERVICE: return new android.net.wifi.WifiManager() {};
            default: return null;
        }
    }

    static String nameOf(Class<?> c) {
        if (c == android.app.ActivityManager.class) return Context.ACTIVITY_SERVICE;
        if (c == WindowManager.class) return Context.WINDOW_SERVICE;
        if (c == android.view.inputmethod.InputMethodManager.class) return Context.INPUT_METHOD_SERVICE;
        if (c == android.os.PowerManager.class) return Context.POWER_SERVICE;
        if (c == android.hardware.display.DisplayManager.class) return Context.DISPLAY_SERVICE;
        if (c == android.os.BatteryManager.class) return Context.BATTERY_SERVICE;
        if (c == android.net.ConnectivityManager.class) return Context.CONNECTIVITY_SERVICE;
        if (c == android.net.wifi.WifiManager.class) return Context.WIFI_SERVICE;
        return null;
    }

    /** the display a View reaches through its context */
    public static Display display(Context c) { return c.getDisplay(); }
}
