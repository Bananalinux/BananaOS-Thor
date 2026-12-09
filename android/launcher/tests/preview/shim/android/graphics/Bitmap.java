// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.graphics;
import java.awt.image.BufferedImage;
public class Bitmap {
    public enum Config { ARGB_8888, HARDWARE }
    public final BufferedImage img;
    public Bitmap(BufferedImage img) { this.img = img; }
    public int getWidth() { return img.getWidth(); }
    public int getHeight() { return img.getHeight(); }
    public int getPixel(int x, int y) { return img.getRGB(x, y); }
    public Config getConfig() { return Config.ARGB_8888; }
    public boolean recycled;
    public void recycle() { recycled = true; }
}
