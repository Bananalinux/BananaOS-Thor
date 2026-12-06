// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.view;
public class View {
    private int w, h;
    public int invalidations, animationFrames;
    public View(android.content.Context c) {}
    public void hostLayout(int w, int h) { this.w = w; this.h = h; }
    public final int getWidth() { return w; }
    public final int getHeight() { return h; }
    public void setFocusable(boolean f) {}
    public void setFocusableInTouchMode(boolean f) {}
    public void invalidate() { invalidations++; }
    public void postInvalidateOnAnimation() { animationFrames++; }
    public boolean post(Runnable r) { r.run(); return true; }
    /** (the host never runs delayed work: the preview drives frames by hand) */
    public boolean postDelayed(Runnable r, long ms) { return true; }
    public boolean removeCallbacks(Runnable r) { return true; }
    public boolean dispatchKeyEvent(KeyEvent e) { return false; }
    public boolean onTouchEvent(MotionEvent e) { return false; }
    protected void onDraw(android.graphics.Canvas c) {}
    public void hostDraw(android.graphics.Canvas c) { onDraw(c); }
}
