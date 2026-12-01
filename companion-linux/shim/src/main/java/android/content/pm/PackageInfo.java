package android.content.pm;

public class PackageInfo implements android.os.Parcelable {
    public String packageName;
    public String versionName;
    public int versionCode;
    private long longVersionCode;
    public long firstInstallTime;
    public long lastUpdateTime;
    public ApplicationInfo applicationInfo;
    public PackageInfo() {}
    public long getLongVersionCode() { return longVersionCode != 0 ? longVersionCode : versionCode; }
    public void setLongVersionCode(long v) { longVersionCode = v; versionCode = (int) v; }
}
