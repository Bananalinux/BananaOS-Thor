// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics.drawable;
public abstract class Drawable {
    protected int l, t, r, b;
    public void setBounds(int l, int t, int r, int b) { this.l = l; this.t = t; this.r = r; this.b = b; }
    protected int alpha = 255;
    public void setAlpha(int a) { alpha = a; }
    public abstract void draw(android.graphics.Canvas c);
}
