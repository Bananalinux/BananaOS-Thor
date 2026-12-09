// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.view;
public class View {
    private int w, h;
    public int invalidations, animationFrames;
    public View(android.content.Context c) {}
    public void hostLayout(int w, int h) { int ow = this.w, oh = this.h; this.w = w; this.h = h; onSizeChanged(w, h, ow, oh); }
    public final int getWidth() { return w; }
    public final int getHeight() { return h; }
    public void setFocusable(boolean f) {}
    public void setFocusableInTouchMode(boolean f) {}
    public void invalidate() { invalidations++; }
    public void postInvalidateOnAnimation() { animationFrames++; }
    public boolean post(Runnable r) { r.run(); return true; }
    // (delayed runnables: run by hostDraw once the host clock, SystemClock.now, has passed their time)
    private final java.util.List<Runnable> later = new java.util.ArrayList<>();
    private final java.util.List<Long> laterAt = new java.util.ArrayList<>();
    public boolean postDelayed(Runnable r, long ms) { later.add(r); laterAt.add(android.os.SystemClock.now + ms * 1_000_000L); return true; }
    public boolean removeCallbacks(Runnable r) {
        for (int i = later.size() - 1; i >= 0; i--) if (later.get(i) == r) { later.remove(i); laterAt.remove(i); }
        return true;
    }
    /** the delayed runnables due by now (the host's stand-in for the main thread's queue) */
    public void hostRunDue() {
        for (int i = 0; i < later.size(); i++) {
            if (laterAt.get(i) > android.os.SystemClock.now) continue;
            Runnable r = later.remove(i);
            laterAt.remove(i);
            r.run();
            i = -1;
        }
    }
    public boolean onKeyDown(int code, KeyEvent e) { return false; }
    public boolean onKeyUp(int code, KeyEvent e) { return false; }
    public boolean onTouchEvent(MotionEvent e) { return false; }
    protected void onSizeChanged(int w, int h, int ow, int oh) {}
    public void onWindowFocusChanged(boolean hasWindowFocus) {}
    protected void onDraw(android.graphics.Canvas c) {}
    public void hostDraw(android.graphics.Canvas c) { if (!later.isEmpty()) hostRunDue(); onDraw(c); }
}
