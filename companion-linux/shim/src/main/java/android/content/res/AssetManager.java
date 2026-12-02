package android.content.res;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.util.Arrays;

/** The APK's assets, read from a directory (upstream's companion/app/src/main/assets, see android.shim.Env). */
public final class AssetManager implements AutoCloseable {
    private final File root;

    public AssetManager(File root) { this.root = root; }

    public File root() { return root; }

    private File file(String path) {
        while (path.startsWith("/")) path = path.substring(1);
        return new File(root, path);
    }

    public InputStream open(String fileName) throws IOException {
        File f = file(fileName);
        if (!f.isFile()) throw new FileNotFoundException(fileName);
        return new FileInputStream(f);
    }
    public InputStream open(String fileName, int accessMode) throws IOException { return open(fileName); }

    public String[] list(String path) throws IOException {
        File d = file(path);
        String[] names = d.isDirectory() ? d.list() : null;
        if (names == null) return new String[0];
        Arrays.sort(names);
        return names;
    }

    public AssetFileDescriptor openFd(String fileName) throws IOException {
        File f = file(fileName);
        if (!f.isFile()) throw new FileNotFoundException(fileName);
        return new AssetFileDescriptor(f);
    }

    @Override public void close() {}
}
