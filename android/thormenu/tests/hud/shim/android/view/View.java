// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with Java2D,
// so its onDraw runs unchanged on the host (the renders and the allocation check). g == null: nothing is drawn.
package android.view;
public class View {
    private int w, h;
    public int invalidations, animationFrames;
    public View(android.content.Context c) { }
    public void hostLayout(int w, int h) { this.w = w; this.h = h; }
    public final int getWidth() { return w; }
    public final int getHeight() { return h; }
    public void invalidate() { invalidations++; }
    public void postInvalidateOnAnimation() { animationFrames++; }
    public boolean post(Runnable r) { r.run(); return true; }
    protected void onDraw(android.graphics.Canvas c) { }
    public void hostDraw(android.graphics.Canvas c) { onDraw(c); }
}
