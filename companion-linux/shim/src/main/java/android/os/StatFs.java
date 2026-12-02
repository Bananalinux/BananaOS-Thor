package android.os;

import java.io.File;

public class StatFs {
    private final File f;
    public StatFs(String path) { f = new File(path); }
    public void restat(String path) {}
    public long getAvailableBytes() { return f.getUsableSpace(); }
    public long getFreeBytes() { return f.getFreeSpace(); }
    public long getTotalBytes() { return f.getTotalSpace(); }
    public long getBlockSizeLong() { return 4096; }
    public long getAvailableBlocksLong() { return getAvailableBytes() / 4096; }
}
