// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.content;
public class Context {
    private final android.content.res.Resources res;
    public Context(float density) { res = new android.content.res.Resources(density); }
    public android.content.res.Resources getResources() { return res; }
}
