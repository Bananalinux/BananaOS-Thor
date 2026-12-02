package android.graphics;

/** android.graphics.PathMeasure on SkContourMeasure (as Android's). */
public class PathMeasure {
    private final org.jetbrains.skia.PathMeasure skia = new org.jetbrains.skia.PathMeasure();

    public PathMeasure() {}
    public PathMeasure(Path path, boolean forceClosed) { setPath(path, forceClosed); }

    public void setPath(Path path, boolean forceClosed) { skia.setPath(path == null ? null : path.skia, forceClosed); }
    public float getLength() { return skia.getLength(); }
    public boolean getPosTan(float distance, float[] pos, float[] tan) {
        if ((pos != null && pos.length < 2) || (tan != null && tan.length < 2)) throw new ArrayIndexOutOfBoundsException();
        if (skia.getLength() == 0) return false;
        org.jetbrains.skia.Point p = skia.getPosition(distance), t = skia.getTangent(distance);
        if (p == null || t == null) return false;
        if (pos != null) { pos[0] = p.getX(); pos[1] = p.getY(); }
        if (tan != null) { tan[0] = t.getX(); tan[1] = t.getY(); }
        return true;
    }
    public boolean getSegment(float startD, float stopD, Path dst, boolean startWithMoveTo) {
        float length = getLength();
        if (startD < 0) startD = 0;
        if (stopD > length) stopD = length;
        if (startD >= stopD) return false;
        return skia.getSegment(startD, stopD, dst.skia, startWithMoveTo);
    }
    public boolean isClosed() { return skia.isClosed(); }
    public boolean nextContour() { return skia.nextContour(); }
}
