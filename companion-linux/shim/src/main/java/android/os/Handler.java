package android.os;

/** android.os.Handler on the shim's MessageQueue. */
public class Handler {
    public interface Callback { boolean handleMessage(Message msg); }

    private final Looper looper;
    private final Callback callback;

    public Handler() { this(Looper.myLooper(), null); }
    public Handler(Callback callback) { this(Looper.myLooper(), callback); }
    public Handler(Looper looper) { this(looper, null); }
    public Handler(Looper looper, Callback callback) {
        if (looper == null) throw new RuntimeException("Can't create handler inside thread " + Thread.currentThread() + " that has not called Looper.prepare()");
        this.looper = looper; this.callback = callback;
    }

    public static Handler createAsync(Looper looper) { return new Handler(looper); }

    public final Looper getLooper() { return looper; }

    public void handleMessage(Message msg) {}

    public void dispatchMessage(Message msg) {
        if (msg.callback != null) msg.callback.run();
        else if (callback == null || !callback.handleMessage(msg)) handleMessage(msg);
    }

    private boolean enqueue(Message m, long when) { m.target = this; return looper.queue.enqueue(m, when); }

    public final boolean post(Runnable r) { return postAtTime(r, SystemClock.uptimeMillis()); }
    public final boolean postAtTime(Runnable r, long uptimeMillis) { return enqueue(Message.obtain(this, r), uptimeMillis); }
    public final boolean postAtTime(Runnable r, Object token, long uptimeMillis) { Message m = Message.obtain(this, r); m.token = token; return enqueue(m, uptimeMillis); }
    public final boolean postDelayed(Runnable r, long delayMillis) { return postAtTime(r, SystemClock.uptimeMillis() + Math.max(0, delayMillis)); }
    public final boolean postDelayed(Runnable r, Object token, long delayMillis) { return postAtTime(r, token, SystemClock.uptimeMillis() + Math.max(0, delayMillis)); }
    public final boolean postAtFrontOfQueue(Runnable r) { return enqueue(Message.obtain(this, r), Long.MIN_VALUE / 2); }

    public final boolean sendMessage(Message msg) { return sendMessageDelayed(msg, 0); }
    public final boolean sendEmptyMessage(int what) { return sendMessage(Message.obtain(this, what)); }
    public final boolean sendEmptyMessageDelayed(int what, long delayMillis) { return sendMessageDelayed(Message.obtain(this, what), delayMillis); }
    public final boolean sendEmptyMessageAtTime(int what, long uptimeMillis) { return sendMessageAtTime(Message.obtain(this, what), uptimeMillis); }
    public final boolean sendMessageDelayed(Message msg, long delayMillis) { return sendMessageAtTime(msg, SystemClock.uptimeMillis() + Math.max(0, delayMillis)); }
    public boolean sendMessageAtTime(Message msg, long uptimeMillis) { return enqueue(msg, uptimeMillis); }
    public final boolean sendMessageAtFrontOfQueue(Message msg) { return enqueue(msg, Long.MIN_VALUE / 2); }

    public final Message obtainMessage() { return Message.obtain(this); }
    public final Message obtainMessage(int what) { return Message.obtain(this, what); }
    public final Message obtainMessage(int what, Object obj) { return Message.obtain(this, what, obj); }
    public final Message obtainMessage(int what, int arg1, int arg2) { return Message.obtain(this, what, arg1, arg2); }

    public final boolean hasCallbacks(Runnable r) { return looper.queue.has(this, r, null); }
    public final boolean hasMessages(int what) { return looper.queue.hasWhat(this, what); }
    public final void removeCallbacks(Runnable r) { looper.queue.remove(this, r, null); }
    public final void removeCallbacks(Runnable r, Object token) { looper.queue.remove(this, r, token); }
    public final void removeMessages(int what) { looper.queue.removeWhat(this, what, null); }
    public final void removeMessages(int what, Object obj) { looper.queue.removeWhat(this, what, obj); }
    public final void removeCallbacksAndMessages(Object token) { looper.queue.remove(this, null, token); }
}
