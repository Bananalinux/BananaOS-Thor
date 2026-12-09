// Compile-only stand-in (tests/compile.sh; never packaged): frameworks/base core/java/android/os/storage/
// StorageManager.java. A public class whose disk and volume methods are hidden: this copy, first on the class path,
// holds only what FirstRunProvider calls (partitionPublic needs MOUNT_FORMAT_FILESYSTEMS; the platform signature
// grants it).
package android.os.storage;

import java.util.List;

public class StorageManager {
    public List<DiskInfo> getDisks() { throw new RuntimeException("stub"); }
    public List<VolumeInfo> getVolumes() { throw new RuntimeException("stub"); }
    public void partitionPublic(String diskId) { throw new RuntimeException("stub"); }
}
