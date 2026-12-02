package android.os;

/**
 * android.os.Looper. The main looper belongs to the thread that first asks for it (the app's UI thread, or the test thread under
 * robolectric-compat). runDue() is the paused-looper drive: run everything due at the clock's now, including what that posts.
 */
public final class Looper {
    private static final ThreadLocal<Looper> current = new ThreadLocal<>();
    private static volatile Looper main;

    final MessageQueue queue = new MessageQueue();
    private final Thread thread;

    private Looper(Thread t) { thread = t; }

    public static void prepare() {
        if (current.get() != null) throw new RuntimeException("Only one Looper may be created per thread");
        current.set(new Looper(Thread.currentThread()));
    }

    public static synchronized void prepareMainLooper() {
        if (main != null && main.thread == Thread.currentThread()) return;
        if (current.get() == null) prepare();
        main = current.get();
    }

    /** the main looper; made for the calling thread if there is none yet */
    public static Looper getMainLooper() {
        Looper m = main;
        if (m == null) synchronized (Looper.class) { if (main == null) prepareMainLooper(); m = main; }
        return m;
    }

    /** test hook (robolectric-compat): make the calling thread the main thread, with an empty queue */
    public static synchronized void resetMainLooperForTest() {
        Looper l = current.get();
        if (l == null) { prepare(); l = current.get(); }
        l.queue.clear();
        main = l;
    }

    public static Looper myLooper() {
        Looper l = current.get();
        if (l == null && main != null && main.thread == Thread.currentThread()) return main;
        return l;
    }

    public static MessageQueue myQueue() { return myLooper().queue; }

    public MessageQueue getQueue() { return queue; }
    public Thread getThread() { return thread; }
    public boolean isCurrentThread() { return thread == Thread.currentThread(); }

    public static void loop() {
        Looper me = myLooper();
        if (me == null) throw new RuntimeException("No Looper; Looper.prepare() wasn't called on this thread.");
        while (true) {
            Message m = me.queue.next();
            if (m == null) return;
            dispatch(m);
        }
    }

    static void dispatch(Message m) {
        if (m.target != null) m.target.dispatchMessage(m);
        else if (m.callback != null) m.callback.run();
    }

    /** runs every message due at the clock's current time; returns how many ran */
    public int runDue() {
        int n = 0;
        Message m;
        while ((m = queue.pollDue(SystemClock.uptimeMillis())) != null) { dispatch(m); n++; }
        return n;
    }

    /** runs the next message whatever its time (advancing nothing); false if there is none */
    public boolean runOne() {
        Message m = queue.pollDue(Long.MAX_VALUE);
        if (m == null) return false;
        dispatch(m);
        return true;
    }

    public void quit() { queue.quit(false); }
    public void quitSafely() { queue.quit(true); }

    @Override public String toString() { return "Looper (" + thread.getName() + ")"; }
}
