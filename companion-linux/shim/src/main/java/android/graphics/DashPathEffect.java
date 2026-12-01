package android.graphics;

public class DashPathEffect extends PathEffect {
    public DashPathEffect(float[] intervals, float phase) {
        if (intervals.length < 2) throw new ArrayIndexOutOfBoundsException();
        skia = org.jetbrains.skia.PathEffect.Companion.makeDash(intervals.clone(), phase);
    }
}
