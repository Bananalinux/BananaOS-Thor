package android.content.pm;

public class ApplicationInfo extends PackageItemInfo implements android.os.Parcelable {
    public static final int FLAG_SYSTEM = 1, FLAG_DEBUGGABLE = 2, FLAG_UPDATED_SYSTEM_APP = 128, FLAG_EXTERNAL_STORAGE = 262144, FLAG_LARGE_HEAP = 1 << 20;
    public int flags;
    public String nativeLibraryDir, dataDir, sourceDir, publicSourceDir, processName;
    public int targetSdkVersion, minSdkVersion, uid;
    public boolean enabled = true;
    public ApplicationInfo() {}
}
