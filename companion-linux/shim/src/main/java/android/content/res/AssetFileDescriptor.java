package android.content.res;

import java.io.Closeable;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;

public class AssetFileDescriptor implements Closeable, android.os.Parcelable {
    private final File file;
    AssetFileDescriptor(File f) { file = f; }
    public long getLength() { return file.length(); }
    public long getStartOffset() { return 0; }
    public long getDeclaredLength() { return file.length(); }
    public FileInputStream createInputStream() throws IOException { return new FileInputStream(file); }
    /** the asset's path on disk (Linux port: assets are plain files) */
    public File file() { return file; }
    @Override public void close() {}
}
