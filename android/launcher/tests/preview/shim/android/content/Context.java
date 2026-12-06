// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.content;
public class Context {
    /** the "system palette" (android.R.color.system_*_dark by index); null: none, as on a device before API 34 */
    public int[] palette;
    public int getColor(int id) {
        if (palette == null) throw new RuntimeException("no palette");
        return palette[id];
    }
}
