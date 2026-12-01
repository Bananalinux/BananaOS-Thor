package android.os;

import java.io.File;

/**
 * Shared storage ("/storage/emulated/0" on the Thor's Android): on Linux a folder of the user's (-Ddsf.external / $DSF_EXTERNAL,
 * default <data>/storage), mounted and fully accessible.
 */
public class Environment {
    public static final String MEDIA_MOUNTED = "mounted", MEDIA_UNMOUNTED = "unmounted", MEDIA_REMOVED = "removed", MEDIA_MOUNTED_READ_ONLY = "mounted_ro";
    public static String DIRECTORY_DOWNLOADS = "Download", DIRECTORY_DOCUMENTS = "Documents", DIRECTORY_PICTURES = "Pictures", DIRECTORY_MUSIC = "Music",
        DIRECTORY_MOVIES = "Movies", DIRECTORY_DCIM = "DCIM";

    public Environment() {}

    public static File getExternalStorageDirectory() {
        String p = System.getProperty("dsf.external");
        if (p == null) p = System.getenv("DSF_EXTERNAL");
        File f = p != null ? new File(p) : new File(android.shim.Env.dataDir(), "storage");
        f.mkdirs();
        return f;
    }
    public static File getExternalStoragePublicDirectory(String type) { return new File(getExternalStorageDirectory(), type); }
    public static String getExternalStorageState() { return System.getProperty("dsf.external.state", MEDIA_MOUNTED); }
    public static String getExternalStorageState(File path) { return getExternalStorageState(); }
    public static boolean isExternalStorageManager() { return true; }
    public static boolean isExternalStorageManager(File path) { return true; }
    public static boolean isExternalStorageEmulated() { return true; }
    public static boolean isExternalStorageRemovable() { return false; }
    public static File getDataDirectory() { return android.shim.Env.dataDir(); }
    public static File getRootDirectory() { return new File("/"); }
    public static File getDownloadCacheDirectory() { return new File(android.shim.Env.dataDir(), "cache"); }
}
