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
    public boolean onKeyDown(int code, KeyEvent e) { return false; }
    public boolean onTouchEvent(MotionEvent e) { return false; }
    protected void onSizeChanged(int w, int h, int ow, int oh) {}
    protected void onDraw(android.graphics.Canvas c) {}
    public void hostDraw(android.graphics.Canvas c) { onDraw(c); }
}
