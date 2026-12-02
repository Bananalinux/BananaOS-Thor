package android.graphics;

import org.jetbrains.skia.PathDirection;
import org.jetbrains.skia.PathFillMode;
import org.jetbrains.skia.RRect;

/** android.graphics.Path on SkPath (Android's Path is SkPath too). */
public class Path {
    public enum Direction {
        CW(PathDirection.CLOCKWISE), CCW(PathDirection.COUNTER_CLOCKWISE);
        final PathDirection skia;
        Direction(PathDirection d) { skia = d; }
    }

    public enum FillType {
        WINDING(PathFillMode.WINDING), EVEN_ODD(PathFillMode.EVEN_ODD), INVERSE_WINDING(PathFillMode.INVERSE_WINDING), INVERSE_EVEN_ODD(PathFillMode.INVERSE_EVEN_ODD);
        final PathFillMode skia;
        FillType(PathFillMode m) { skia = m; }
        public boolean isInverse() { return this == INVERSE_WINDING || this == INVERSE_EVEN_ODD; }
    }

    public enum Op { DIFFERENCE, INTERSECT, UNION, XOR, REVERSE_DIFFERENCE }

    final org.jetbrains.skia.Path skia;

    public Path() { skia = new org.jetbrains.skia.Path(); }
    public Path(Path src) { skia = new org.jetbrains.skia.Path(); if (src != null) skia.addPath(src.skia, false); setFillType(src == null ? FillType.WINDING : src.getFillType()); }

    public org.jetbrains.skia.Path toSkia() { return skia; }

    public void reset() { FillType f = getFillType(); skia.reset(); setFillType(f == FillType.WINDING ? f : FillType.WINDING); }
    public void rewind() { skia.rewind(); }
    public void set(Path src) { if (src == this) return; skia.reset(); skia.addPath(src.skia, false); setFillType(src.getFillType()); }
    public boolean isEmpty() { return skia.isEmpty(); }
    public boolean isRect(RectF rect) {
        org.jetbrains.skia.Rect r = skia.isRect();
        if (r == null) return false;
        if (rect != null) rect.set(r.getLeft(), r.getTop(), r.getRight(), r.getBottom());
        return true;
    }
    public boolean isConvex() { return skia.isConvex(); }
    public FillType getFillType() {
        PathFillMode m = skia.getFillMode();
        for (FillType f : FillType.values()) if (f.skia == m) return f;
        return FillType.WINDING;
    }
    public void setFillType(FillType ft) { skia.setFillMode(ft.skia); }
    public boolean isInverseFillType() { return getFillType().isInverse(); }
    public void toggleInverseFillType() {
        FillType f = getFillType();
        setFillType(switch (f) { case WINDING -> FillType.INVERSE_WINDING; case EVEN_ODD -> FillType.INVERSE_EVEN_ODD;
            case INVERSE_WINDING -> FillType.WINDING; case INVERSE_EVEN_ODD -> FillType.EVEN_ODD; });
    }

    public void computeBounds(RectF bounds, boolean exact) {
        org.jetbrains.skia.Rect r = skia.getBounds();
        bounds.set(r.getLeft(), r.getTop(), r.getRight(), r.getBottom());
    }

    public void incReserve(int extraPtCount) {}
    public void moveTo(float x, float y) { skia.moveTo(x, y); }
    public void rMoveTo(float dx, float dy) { skia.rMoveTo(dx, dy); }
    public void lineTo(float x, float y) { skia.lineTo(x, y); }
    public void rLineTo(float dx, float dy) { skia.rLineTo(dx, dy); }
    public void quadTo(float x1, float y1, float x2, float y2) { skia.quadTo(x1, y1, x2, y2); }
    public void rQuadTo(float dx1, float dy1, float dx2, float dy2) { skia.rQuadTo(dx1, dy1, dx2, dy2); }
    public void cubicTo(float x1, float y1, float x2, float y2, float x3, float y3) { skia.cubicTo(x1, y1, x2, y2, x3, y3); }
    public void rCubicTo(float x1, float y1, float x2, float y2, float x3, float y3) { skia.rCubicTo(x1, y1, x2, y2, x3, y3); }
    public void arcTo(RectF oval, float startAngle, float sweepAngle, boolean forceMoveTo) { arcTo(oval.left, oval.top, oval.right, oval.bottom, startAngle, sweepAngle, forceMoveTo); }
    public void arcTo(RectF oval, float startAngle, float sweepAngle) { arcTo(oval, startAngle, sweepAngle, false); }
    public void arcTo(float left, float top, float right, float bottom, float startAngle, float sweepAngle, boolean forceMoveTo) {
        skia.arcTo(org.jetbrains.skia.Rect.Companion.makeLTRB(left, top, right, bottom), startAngle, sweepAngle, forceMoveTo);
    }
    public void close() { skia.closePath(); }

    private static org.jetbrains.skia.Rect r(float l, float t, float rr, float b) { return org.jetbrains.skia.Rect.Companion.makeLTRB(l, t, rr, b); }

    public void addRect(RectF rect, Direction dir) { addRect(rect.left, rect.top, rect.right, rect.bottom, dir); }
    public void addRect(float left, float top, float right, float bottom, Direction dir) { skia.addRect(r(left, top, right, bottom), dir.skia, 0); }
    public void addOval(RectF oval, Direction dir) { addOval(oval.left, oval.top, oval.right, oval.bottom, dir); }
    public void addOval(float left, float top, float right, float bottom, Direction dir) { skia.addOval(r(left, top, right, bottom), dir.skia, 1); }
    public void addCircle(float x, float y, float radius, Direction dir) { skia.addCircle(x, y, radius, dir.skia); }
    public void addArc(RectF oval, float startAngle, float sweepAngle) { addArc(oval.left, oval.top, oval.right, oval.bottom, startAngle, sweepAngle); }
    public void addArc(float left, float top, float right, float bottom, float startAngle, float sweepAngle) { skia.addArc(r(left, top, right, bottom), startAngle, sweepAngle); }
    public void addRoundRect(RectF rect, float rx, float ry, Direction dir) { addRoundRect(rect.left, rect.top, rect.right, rect.bottom, rx, ry, dir); }
    public void addRoundRect(float left, float top, float right, float bottom, float rx, float ry, Direction dir) {
        skia.addRRect(RRect.Companion.makeLTRB(left, top, right, bottom, rx, ry), dir.skia, 0);
    }
    public void addRoundRect(RectF rect, float[] radii, Direction dir) { addRoundRect(rect.left, rect.top, rect.right, rect.bottom, radii, dir); }
    public void addRoundRect(float left, float top, float right, float bottom, float[] radii, Direction dir) {
        if (radii.length < 8) throw new ArrayIndexOutOfBoundsException("radii[] needs 8 values");
        skia.addRRect(RRect.Companion.makeComplexLTRB(left, top, right, bottom, radii.clone()), dir.skia, 0);
    }
    public void addPath(Path src, float dx, float dy) { skia.addPath(src.skia, dx, dy, false); }
    public void addPath(Path src) { skia.addPath(src.skia, false); }
    public void addPath(Path src, Matrix matrix) { skia.addPath(src.skia, matrix.toSkia(), false); }
    public void offset(float dx, float dy, Path dst) { if (dst != null) { dst.set(this); dst.offset(dx, dy); } else offset(dx, dy); }
    public void offset(float dx, float dy) { skia.offset(dx, dy, null); }
    public void setLastPoint(float dx, float dy) { skia.setLastPt(dx, dy); }
    public void transform(Matrix matrix, Path dst) { if (dst != null) { dst.set(this); dst.transform(matrix); } else transform(matrix); }
    public void transform(Matrix matrix) { skia.transform(matrix.toSkia(), false); }

    public boolean op(Path path, Op op) { return op(this, path, op); }
    public boolean op(Path path1, Path path2, Op op) {
        org.jetbrains.skia.PathOp o = switch (op) {
            case DIFFERENCE -> org.jetbrains.skia.PathOp.DIFFERENCE; case INTERSECT -> org.jetbrains.skia.PathOp.INTERSECT;
            case UNION -> org.jetbrains.skia.PathOp.UNION; case XOR -> org.jetbrains.skia.PathOp.XOR;
            case REVERSE_DIFFERENCE -> org.jetbrains.skia.PathOp.REVERSE_DIFFERENCE; };
        org.jetbrains.skia.Path r = org.jetbrains.skia.Path.Companion.makeCombining(path1.skia, path2.skia, o);
        if (r == null) return false;
        skia.reset(); skia.addPath(r, false); skia.setFillMode(r.getFillMode());
        return true;
    }
}
