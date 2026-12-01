package android.graphics;

/** android.graphics.Outline: a rect, round rect or path (what clipToOutline clips to). */
public final class Outline {
    public final Rect mRect = new Rect();
    public float mRadius;
    public float mAlpha = 1f;
    public Path mPath;
    boolean empty = true;

    public Outline() {}
    public Outline(Outline src) { set(src); }
    public void set(Outline src) { mRect.set(src.mRect); mRadius = src.mRadius; mAlpha = src.mAlpha; mPath = src.mPath; empty = src.empty; }
    public void setEmpty() { empty = true; mPath = null; mRect.setEmpty(); mRadius = 0; }
    public boolean isEmpty() { return empty; }
    public boolean canClip() { return !empty; }
    public void setAlpha(float alpha) { mAlpha = alpha; }
    public float getAlpha() { return mAlpha; }
    public void setRect(int left, int top, int right, int bottom) { setRoundRect(left, top, right, bottom, 0f); }
    public void setRect(Rect rect) { setRect(rect.left, rect.top, rect.right, rect.bottom); }
    public void setRoundRect(int left, int top, int right, int bottom, float radius) {
        if (left >= right || top >= bottom) { setEmpty(); return; }
        mRect.set(left, top, right, bottom); mRadius = radius; mPath = null; empty = false;
    }
    public void setRoundRect(Rect rect, float radius) { setRoundRect(rect.left, rect.top, rect.right, rect.bottom, radius); }
    public void setOval(int left, int top, int right, int bottom) {
        Path p = new Path(); p.addOval(left, top, right, bottom, Path.Direction.CW); mPath = p; mRect.set(left, top, right, bottom); empty = false;
    }
    public void setOval(Rect rect) { setOval(rect.left, rect.top, rect.right, rect.bottom); }
    public void setPath(Path path) { mPath = new Path(path); empty = path.isEmpty(); }
    public void setConvexPath(Path path) { setPath(path); }
    public boolean getRect(Rect outRect) { if (empty || mPath != null) return false; outRect.set(mRect); return true; }
    public float getRadius() { return mRadius; }
    public void offset(int dx, int dy) { mRect.offset(dx, dy); if (mPath != null) mPath.offset(dx, dy); }

    /** the clip path of this outline */
    public Path toPath() {
        if (mPath != null) return mPath;
        Path p = new Path();
        if (mRadius > 0) p.addRoundRect(mRect.left, mRect.top, mRect.right, mRect.bottom, mRadius, mRadius, Path.Direction.CW);
        else p.addRect(mRect.left, mRect.top, mRect.right, mRect.bottom, Path.Direction.CW);
        return p;
    }
}
