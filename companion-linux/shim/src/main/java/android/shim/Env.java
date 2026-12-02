package android.shim;

import java.io.File;

/**
 * Where the Linux port keeps what Android keeps in the app's private storage and assets, and the display it pretends to be.
 *   dsf.data   ($DSF_DATA)   the app's data dir (files/, cache/, shared_prefs/): default $XDG_DATA_HOME/dsf-companion
 *   dsf.assets ($DSF_ASSETS) the APK's assets: default upstream/companion/app/src/main/assets
 *   dsf.width / dsf.height / dsf.density: the bottom display as DS-Forever sees it (default 1240x1080 at mdpi, as upstream's tests)
 */
public final class Env {
    private Env() {}

    private static volatile File dataOverride;

    static String prop(String key, String env, String def) {
        String v = System.getProperty(key);
        if (v == null && env != null) v = System.getenv(env);
        return v == null ? def : v;
    }

    /** test hook: a fresh data dir per test, as Robolectric gives each test a new app */
    public static void setDataDir(File dir) { dataOverride = dir; }

    public static File dataDir() {
        if (dataOverride != null) return dataOverride;
        String d = prop("dsf.data", "DSF_DATA", null);
        if (d != null) return new File(d);
        String xdg = System.getenv("XDG_DATA_HOME");
        File base = xdg != null ? new File(xdg) : new File(System.getProperty("user.home"), ".local/share");
        return new File(base, "dsf-companion");
    }

    public static File assetsDir() {
        String d = prop("dsf.assets", "DSF_ASSETS", null);
        if (d != null) return new File(d);
        for (String c : new String[]{"upstream/companion/app/src/main/assets", "companion-linux/upstream/companion/app/src/main/assets",
                "../companion/app/src/main/assets", "../../companion/app/src/main/assets", "../upstream/companion/app/src/main/assets"}) {
            File f = new File(c);
            if (f.isDirectory()) return f;
        }
        return new File("assets");
    }

    public static int width() { return Integer.parseInt(prop("dsf.width", "DSF_WIDTH", "1240")); }
    public static int height() { return Integer.parseInt(prop("dsf.height", "DSF_HEIGHT", "1080")); }
    public static float density() { return Float.parseFloat(prop("dsf.density", "DSF_DENSITY", "1.0")); }
    public static float refreshRate() { return Float.parseFloat(prop("dsf.refresh", "DSF_REFRESH", "60")); }
}
