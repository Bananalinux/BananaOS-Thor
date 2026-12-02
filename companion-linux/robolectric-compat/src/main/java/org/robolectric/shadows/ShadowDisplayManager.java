package org.robolectric.shadows;

import android.content.Context;
import android.hardware.display.DisplayManager;
import android.util.DisplayMetrics;
import android.view.Display;
import org.robolectric.RuntimeEnvironment;

/** ShadowDisplayManager.addDisplay(qualifiers): another display (e.g. the top screen) the companion can find. */
public class ShadowDisplayManager {
    private static int nextId = 1;
    public static int addDisplay(String qualifiers) {
        float[] d = org.robolectric.RobolectricTestRunner.class == null ? null : displayOf(qualifiers);
        DisplayMetrics m = new DisplayMetrics();
        m.widthPixels = (int) d[0]; m.heightPixels = (int) d[1]; m.density = d[2]; m.densityDpi = Math.round(d[2] * 160);
        int id = nextId++;
        Display disp = new Display(id, "Display " + id, (int) d[0], (int) d[1], 60f, m);
        disp.setFlags(Display.FLAG_PRESENTATION);
        DisplayManager dm = (DisplayManager) RuntimeEnvironment.getApplication().getSystemService(Context.DISPLAY_SERVICE);
        dm.addDisplay(disp);
        return id;
    }
    static float[] displayOf(String q) {
        try {
            java.lang.reflect.Method m = org.robolectric.RobolectricTestRunner.class.getDeclaredMethod("display", String.class);
            m.setAccessible(true);
            return (float[]) m.invoke(null, q);
        } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
    }
}
