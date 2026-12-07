// Compile-only stand-in (tests/compile.sh; never packaged): frameworks/base core/java/android/os/storage/
// VolumeInfo.java (hidden class): the members FirstRunProvider reads, with the framework's values
package android.os.storage;

public class VolumeInfo {
    public static final int TYPE_PUBLIC = 0;
    public static final int STATE_UNMOUNTED = 0;
    public static final int STATE_CHECKING = 1;
    public static final int STATE_MOUNTED = 2;
    public static final int STATE_MOUNTED_READ_ONLY = 3;
    public static final int STATE_FORMATTING = 4;

    public String fsType, fsUuid, fsLabel;
    public int getType() { throw new RuntimeException("stub"); }
    public String getDiskId() { throw new RuntimeException("stub"); }
    public int getState() { throw new RuntimeException("stub"); }
    public java.io.File getPath() { throw new RuntimeException("stub"); }
}
