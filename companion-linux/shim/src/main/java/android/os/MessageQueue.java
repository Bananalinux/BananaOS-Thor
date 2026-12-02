package android.os;

import java.util.ArrayList;
import java.util.List;
import java.util.PriorityQueue;

/**
 * The messages of one Looper, by time (FIFO among equal times). A Looper thread blocks in next(); a test drives the main queue
 * with runDue() (Robolectric's paused looper: only what is due at the manual clock's now runs).
 */
public final class MessageQueue {
    public interface IdleHandler { boolean queueIdle(); }

    private final PriorityQueue<Message> queue = new PriorityQueue<>((a, b) -> a.when != b.when ? Long.compare(a.when, b.when) : Long.compare(a.seq, b.seq));
    private final List<IdleHandler> idle = new ArrayList<>();
    private long seq;
    private boolean quitting;

    MessageQueue() {}

    synchronized boolean enqueue(Message m, long when) {
        if (quitting) return false;
        m.when = when;
        m.seq = seq++;
        queue.add(m);
        notifyAll();
        return true;
    }

    public synchronized void addIdleHandler(IdleHandler h) { idle.add(h); }
    public synchronized void removeIdleHandler(IdleHandler h) { idle.remove(h); }
    public synchronized boolean isIdle() { Message m = queue.peek(); return m == null || SystemClock.uptimeMillis() < m.when; }

    synchronized boolean has(Handler h, Runnable r, Object token) {
        for (Message m : queue) if (m.target == h && (r == null || m.callback == r) && (token == null || m.obj == token || m.token == token)) return true;
        return false;
    }

    synchronized boolean hasWhat(Handler h, int what) {
        for (Message m : queue) if (m.target == h && m.callback == null && m.what == what) return true;
        return false;
    }

    synchronized void remove(Handler h, Runnable r, Object token) {
        queue.removeIf(m -> m.target == h && (r == null || m.callback == r) && (token == null || m.obj == token || m.token == token));
    }

    synchronized void removeWhat(Handler h, int what, Object obj) {
        queue.removeIf(m -> m.target == h && m.callback == null && m.what == what && (obj == null || m.obj == obj));
    }

    /** the earliest message's time, or -1 */
    public synchronized long nextWhen() { Message m = queue.peek(); return m == null ? -1 : m.when; }
    public synchronized int size() { return queue.size(); }

    /** the next message due by now, or null */
    synchronized Message pollDue(long now) {
        Message m = queue.peek();
        if (m == null || m.when > now) return null;
        return queue.poll();
    }

    /** blocks for the next due message (real clock); null once quit */
    synchronized Message next() {
        while (true) {
            if (quitting) return null;
            long now = SystemClock.uptimeMillis();
            Message m = queue.peek();
            if (m != null && m.when <= now) return queue.poll();
            if (m == null) runIdle();
            try {
                if (m == null) wait(); else wait(Math.max(1, m.when - now));
            } catch (InterruptedException e) { return null; }
        }
    }

    private void runIdle() {
        for (IdleHandler h : new ArrayList<>(idle)) if (!h.queueIdle()) idle.remove(h);
    }

    synchronized void quit(boolean safe) {
        quitting = true;
        if (!safe) queue.clear();
        notifyAll();
    }

    synchronized void clear() { queue.clear(); quitting = false; }
}
