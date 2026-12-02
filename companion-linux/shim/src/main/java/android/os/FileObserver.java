package android.os;

import java.io.File;
import java.nio.file.*;

/** FileObserver on Java's WatchService (inotify on Linux): create / modify / delete of a directory's entries. */
public abstract class FileObserver {
    public static final int ACCESS = 1, MODIFY = 2, ATTRIB = 4, CLOSE_WRITE = 8, CLOSE_NOWRITE = 16, OPEN = 32, MOVED_FROM = 64, MOVED_TO = 128,
        CREATE = 256, DELETE = 512, DELETE_SELF = 1024, MOVE_SELF = 2048, ALL_EVENTS = 4095;
    private final File path;
    private final int mask;
    private volatile Thread thread;
    private volatile WatchService ws;

    public FileObserver(File file, int mask) { this.path = file; this.mask = mask; }
    public FileObserver(String path, int mask) { this(new File(path), mask); }
    public FileObserver(File file) { this(file, ALL_EVENTS); }

    public abstract void onEvent(int event, String path);

    public void startWatching() {
        if (thread != null) return;
        File dir = path.isDirectory() ? path : path.getParentFile();
        if (dir == null || !dir.isDirectory()) return;
        try { ws = FileSystems.getDefault().newWatchService(); dir.toPath().register(ws, StandardWatchEventKinds.ENTRY_CREATE, StandardWatchEventKinds.ENTRY_MODIFY, StandardWatchEventKinds.ENTRY_DELETE); }
        catch (Exception e) { return; }
        boolean single = !path.isDirectory();
        Thread t = new Thread(() -> {
            try {
                while (!Thread.currentThread().isInterrupted()) {
                    WatchKey key = ws.take();
                    for (WatchEvent<?> ev : key.pollEvents()) {
                        String name = String.valueOf(ev.context());
                        if (single && !name.equals(path.getName())) continue;
                        int code = ev.kind() == StandardWatchEventKinds.ENTRY_CREATE ? CREATE : ev.kind() == StandardWatchEventKinds.ENTRY_DELETE ? DELETE : (MODIFY | CLOSE_WRITE);
                        if ((code & mask) != 0) onEvent(code & mask, single ? null : name);
                    }
                    key.reset();
                }
            } catch (InterruptedException | ClosedWatchServiceException ignored) { }
        }, "FileObserver");
        t.setDaemon(true);
        thread = t;
        t.start();
    }

    public void stopWatching() {
        Thread t = thread; thread = null;
        if (t != null) t.interrupt();
        try { if (ws != null) ws.close(); } catch (Exception ignored) { }
    }
}
