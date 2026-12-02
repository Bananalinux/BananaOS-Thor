package android.os;

/** android.os.Message: what the shim's MessageQueue holds (a callback or a what/obj for a Handler's handleMessage). */
public final class Message implements Parcelable {
    public int what, arg1, arg2;
    public Object obj;
    long when;
    Handler target;
    Runnable callback;
    Object token;
    Message next;
    long seq;

    public Message() {}

    public static Message obtain() { return new Message(); }
    public static Message obtain(Handler h) { Message m = new Message(); m.target = h; return m; }
    public static Message obtain(Handler h, Runnable callback) { Message m = obtain(h); m.callback = callback; return m; }
    public static Message obtain(Handler h, int what) { Message m = obtain(h); m.what = what; return m; }
    public static Message obtain(Handler h, int what, Object obj) { Message m = obtain(h, what); m.obj = obj; return m; }
    public static Message obtain(Handler h, int what, int arg1, int arg2) { Message m = obtain(h, what); m.arg1 = arg1; m.arg2 = arg2; return m; }

    public long getWhen() { return when; }
    public Runnable getCallback() { return callback; }
    public Handler getTarget() { return target; }
    public void setTarget(Handler target) { this.target = target; }
    public void sendToTarget() { target.sendMessage(this); }
    public void recycle() {}
    public Bundle getData() { return new Bundle(); }
    @Override public String toString() { return "{ when=" + when + " what=" + what + (callback != null ? " callback=" + callback.getClass().getName() : "") + " }"; }
}
