package android.graphics;

import java.util.Arrays;

/**
 * android.graphics.Matrix: a 3x3 float matrix in Skia's (and Android's) row-major layout
 * [scaleX, skewX, transX, skewY, scaleY, transY, persp0, persp1, persp2]. pre* multiplies on the right, post* on the left.
 */
public class Matrix {
    public static final int MSCALE_X = 0, MSKEW_X = 1, MTRANS_X = 2, MSKEW_Y = 3, MSCALE_Y = 4, MTRANS_Y = 5, MPERSP_0 = 6, MPERSP_1 = 7, MPERSP_2 = 8;
    public static final Matrix IDENTITY_MATRIX = new Matrix() {
        @Override void changed() { throw new IllegalStateException("Matrix can not be modified"); }
    };

    public enum ScaleToFit { FILL, START, CENTER, END }

    final float[] m = {1, 0, 0, 0, 1, 0, 0, 0, 1};

    public Matrix() {}
    public Matrix(Matrix src) { if (src != null) set(src); }

    void changed() {}

    public boolean isIdentity() { return m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 0 && m[4] == 1 && m[5] == 0 && m[6] == 0 && m[7] == 0 && m[8] == 1; }
    public boolean isAffine() { return m[6] == 0 && m[7] == 0 && m[8] == 1; }
    public boolean rectStaysRect() {
        if (!isAffine()) return false;
        return (m[1] == 0 && m[3] == 0 && m[0] != 0 && m[4] != 0) || (m[0] == 0 && m[4] == 0 && m[1] != 0 && m[3] != 0);
    }

    public void set(Matrix src) { changed(); if (src == null) reset(); else System.arraycopy(src.m, 0, m, 0, 9); }
    public void reset() { changed(); setIdentity(m); }
    private static void setIdentity(float[] a) { Arrays.fill(a, 0); a[0] = a[4] = a[8] = 1; }

    public void getValues(float[] values) { System.arraycopy(m, 0, values, 0, 9); }
    public void setValues(float[] values) { changed(); System.arraycopy(values, 0, m, 0, 9); }

    // ---- setters
    public void setTranslate(float dx, float dy) { changed(); setIdentity(m); m[2] = dx; m[5] = dy; }
    public void setScale(float sx, float sy) { changed(); setIdentity(m); m[0] = sx; m[4] = sy; }
    public void setScale(float sx, float sy, float px, float py) { changed(); setIdentity(m); m[0] = sx; m[4] = sy; m[2] = px - sx * px; m[5] = py - sy * py; }
    public void setRotate(float degrees) { setRotate(degrees, 0, 0); }
    public void setRotate(float degrees, float px, float py) {
        double r = Math.toRadians(degrees);
        float s = snap((float) Math.sin(r)), c = snap((float) Math.cos(r));
        setSinCos(s, c, px, py);
    }
    /** Skia's SkScalarSinSnapToZero / CosSnapToZero */
    private static float snap(float v) { return Math.abs(v) <= 1.0f / (1 << 12) ? 0f : v; }
    public void setSinCos(float sin, float cos) { setSinCos(sin, cos, 0, 0); }
    public void setSinCos(float sin, float cos, float px, float py) {
        changed(); setIdentity(m);
        m[0] = cos; m[1] = -sin; m[3] = sin; m[4] = cos;
        float oneMinusCos = 1 - cos;
        m[2] = sin * py + oneMinusCos * px;
        m[5] = -sin * px + oneMinusCos * py;
    }
    public void setSkew(float kx, float ky) { changed(); setIdentity(m); m[1] = kx; m[3] = ky; }
    public void setSkew(float kx, float ky, float px, float py) { changed(); setIdentity(m); m[1] = kx; m[3] = ky; m[2] = -kx * py; m[5] = -ky * px; }
    public boolean setConcat(Matrix a, Matrix b) { changed(); float[] r = mul(a.m, b.m); System.arraycopy(r, 0, m, 0, 9); return true; }

    // ---- pre / post
    private static float[] mul(float[] a, float[] b) {
        float[] r = new float[9];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
            r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
        if (r[6] == 0 && r[7] == 0 && a[6] == 0 && a[7] == 0 && b[6] == 0 && b[7] == 0) r[8] = 1;
        return r;
    }
    private boolean pre(Matrix other) { changed(); float[] r = mul(m, other.m); System.arraycopy(r, 0, m, 0, 9); return true; }
    private boolean post(Matrix other) { changed(); float[] r = mul(other.m, m); System.arraycopy(r, 0, m, 0, 9); return true; }
    private static Matrix t(float dx, float dy) { Matrix x = new Matrix(); x.setTranslate(dx, dy); return x; }
    private static Matrix s(float sx, float sy) { Matrix x = new Matrix(); x.setScale(sx, sy); return x; }
    private static Matrix s(float sx, float sy, float px, float py) { Matrix x = new Matrix(); x.setScale(sx, sy, px, py); return x; }
    private static Matrix r(float d) { Matrix x = new Matrix(); x.setRotate(d); return x; }
    private static Matrix r(float d, float px, float py) { Matrix x = new Matrix(); x.setRotate(d, px, py); return x; }
    private static Matrix k(float kx, float ky) { Matrix x = new Matrix(); x.setSkew(kx, ky); return x; }

    public boolean preTranslate(float dx, float dy) { return pre(t(dx, dy)); }
    public boolean preScale(float sx, float sy) { return pre(s(sx, sy)); }
    public boolean preScale(float sx, float sy, float px, float py) { return pre(s(sx, sy, px, py)); }
    public boolean preRotate(float degrees) { return pre(r(degrees)); }
    public boolean preRotate(float degrees, float px, float py) { return pre(r(degrees, px, py)); }
    public boolean preSkew(float kx, float ky) { return pre(k(kx, ky)); }
    public boolean preConcat(Matrix other) { return pre(other); }
    public boolean postTranslate(float dx, float dy) { return post(t(dx, dy)); }
    public boolean postScale(float sx, float sy) { return post(s(sx, sy)); }
    public boolean postScale(float sx, float sy, float px, float py) { return post(s(sx, sy, px, py)); }
    public boolean postRotate(float degrees) { return post(r(degrees)); }
    public boolean postRotate(float degrees, float px, float py) { return post(r(degrees, px, py)); }
    public boolean postSkew(float kx, float ky) { return post(k(kx, ky)); }
    public boolean postConcat(Matrix other) { return post(other); }

    // ---- inverse and mapping
    public boolean invert(Matrix inverse) {
        double a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5], g = m[6], h = m[7], i = m[8];
        double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
        double det = a * A + b * B + c * C;
        if (det == 0 || Double.isNaN(det) || Math.abs(det) < 1e-30) return false;
        if (inverse == null) return true;
        double inv = 1.0 / det;
        float[] r = {
            (float) (A * inv), (float) (-(b * i - c * h) * inv), (float) ((b * f - c * e) * inv),
            (float) (B * inv), (float) ((a * i - c * g) * inv), (float) (-(a * f - c * d) * inv),
            (float) (C * inv), (float) (-(a * h - b * g) * inv), (float) ((a * e - b * d) * inv)};
        if (isAffine()) { r[6] = 0; r[7] = 0; r[8] = 1; }
        inverse.changed();
        System.arraycopy(r, 0, inverse.m, 0, 9);
        return true;
    }

    private void map(float x, float y, float[] out, int o) {
        float X = m[0] * x + m[1] * y + m[2], Y = m[3] * x + m[4] * y + m[5];
        if (!isAffine()) {
            float W = m[6] * x + m[7] * y + m[8];
            if (W != 0) W = 1 / W;
            X *= W; Y *= W;
        }
        out[o] = X; out[o + 1] = Y;
    }

    public void mapPoints(float[] dst, int dstIndex, float[] src, int srcIndex, int pointCount) {
        float[] tmp = new float[2];
        float[] copy = Arrays.copyOfRange(src, srcIndex, srcIndex + pointCount * 2);
        for (int i = 0; i < pointCount; i++) { map(copy[i * 2], copy[i * 2 + 1], tmp, 0); dst[dstIndex + i * 2] = tmp[0]; dst[dstIndex + i * 2 + 1] = tmp[1]; }
    }
    public void mapPoints(float[] dst, float[] src) { mapPoints(dst, 0, src, 0, src.length >> 1); }
    public void mapPoints(float[] pts) { mapPoints(pts, 0, pts, 0, pts.length >> 1); }
    public void mapVectors(float[] dst, int dstIndex, float[] src, int srcIndex, int vectorCount) {
        for (int i = 0; i < vectorCount; i++) {
            float x = src[srcIndex + i * 2], y = src[srcIndex + i * 2 + 1];
            dst[dstIndex + i * 2] = m[0] * x + m[1] * y;
            dst[dstIndex + i * 2 + 1] = m[3] * x + m[4] * y;
        }
    }
    public void mapVectors(float[] vecs) { mapVectors(vecs, 0, vecs, 0, vecs.length >> 1); }
    public boolean mapRect(RectF dst, RectF src) {
        float[] p = {src.left, src.top, src.right, src.top, src.right, src.bottom, src.left, src.bottom};
        mapPoints(p);
        float l = Math.min(Math.min(p[0], p[2]), Math.min(p[4], p[6])), r = Math.max(Math.max(p[0], p[2]), Math.max(p[4], p[6]));
        float t = Math.min(Math.min(p[1], p[3]), Math.min(p[5], p[7])), b = Math.max(Math.max(p[1], p[3]), Math.max(p[5], p[7]));
        dst.set(l, t, r, b);
        return rectStaysRect();
    }
    public boolean mapRect(RectF rect) { return mapRect(rect, rect); }
    public float mapRadius(float radius) {
        float[] v = {radius, 0, 0, radius};
        mapVectors(v);
        float d0 = (float) Math.hypot(v[0], v[1]), d1 = (float) Math.hypot(v[2], v[3]);
        return (float) Math.sqrt(d0 * d1);
    }

    public boolean setRectToRect(RectF src, RectF dst, ScaleToFit stf) {
        changed();
        if (src.isEmpty()) { setIdentity(m); m[0] = 0; m[4] = 0; return false; }
        float sx = dst.width() / src.width(), sy = dst.height() / src.height();
        boolean xLarger = false;
        if (stf != ScaleToFit.FILL) { if (sx > sy) { xLarger = true; sx = sy; } else sy = sx; }
        float tx = dst.left - src.left * sx, ty = dst.top - src.top * sy;
        if (stf == ScaleToFit.CENTER || stf == ScaleToFit.END) {
            float diff = xLarger ? dst.width() - src.width() * sy : dst.height() - src.height() * sy;
            if (stf == ScaleToFit.CENTER) diff = diff / 2;
            if (xLarger) tx += diff; else ty += diff;
        }
        setIdentity(m); m[0] = sx; m[4] = sy; m[2] = tx; m[5] = ty;
        return true;
    }

    /** SkMatrix::setPolyToPoly for 0..4 points */
    public boolean setPolyToPoly(float[] src, int srcIndex, float[] dst, int dstIndex, int pointCount) {
        if (pointCount > 4) throw new IllegalArgumentException();
        changed();
        if (pointCount == 0) { setIdentity(m); return true; }
        if (pointCount == 1) { setTranslate(dst[dstIndex] - src[srcIndex], dst[dstIndex + 1] - src[srcIndex + 1]); return true; }
        float[] s = Arrays.copyOfRange(src, srcIndex, srcIndex + pointCount * 2), d = Arrays.copyOfRange(dst, dstIndex, dstIndex + pointCount * 2);
        float[] ms = polyMatrix(s, pointCount), md = polyMatrix(d, pointCount);
        if (ms == null || md == null) return false;
        Matrix a = new Matrix(); System.arraycopy(ms, 0, a.m, 0, 9);
        Matrix inv = new Matrix();
        if (!a.invert(inv)) return false;
        float[] r = mul(md, inv.m);
        System.arraycopy(r, 0, m, 0, 9);
        return true;
    }

    /** Skia's Poly2/3/4Proc: the matrix taking the unit square's corners to the points */
    private static float[] polyMatrix(float[] p, int count) {
        float[] r = new float[9];
        if (count == 2) {   // Poly2Proc
            r[0] = p[3] - p[1]; r[3] = p[0] - p[2]; r[1] = p[2] - p[0]; r[4] = p[3] - p[1]; r[2] = p[0]; r[5] = p[1]; r[8] = 1;
            return r;
        }
        if (count == 3) {   // Poly3Proc
            r[0] = p[4] - p[0]; r[3] = p[5] - p[1]; r[1] = p[2] - p[0]; r[4] = p[3] - p[1]; r[2] = p[0]; r[5] = p[1]; r[8] = 1;
            return r;
        }
        // 4 points: the unit square's corners (0,0) (1,0) (1,1) (0,1) to p0..p3 (Heckbert); src and dst use the same corners, so
        // dst * inverse(src) is Skia's result
        double px0 = p[0], py0 = p[1], px1 = p[2], py1 = p[3], px2 = p[4], py2 = p[5], px3 = p[6], py3 = p[7];
        double sx = px0 - px1 + px2 - px3, sy = py0 - py1 + py2 - py3;
        double g, h, A, B, C, D, E, F;
        if (sx == 0 && sy == 0) {
            A = px1 - px0; B = px2 - px1; C = px0; D = py1 - py0; E = py2 - py1; F = py0; g = 0; h = 0;
        } else {
            double dx1 = px1 - px2, dx2 = px3 - px2, dy1 = py1 - py2, dy2 = py3 - py2;
            double det = dx1 * dy2 - dx2 * dy1;
            if (det == 0) return null;
            g = (sx * dy2 - dx2 * sy) / det; h = (dx1 * sy - sx * dy1) / det;
            A = px1 - px0 + g * px1; B = px3 - px0 + h * px3; C = px0;
            D = py1 - py0 + g * py1; E = py3 - py0 + h * py3; F = py0;
        }
        return new float[]{(float) A, (float) B, (float) C, (float) D, (float) E, (float) F, (float) g, (float) h, 1};
    }

    /** this matrix as Skia's Matrix33 */
    public org.jetbrains.skia.Matrix33 toSkia() { return new org.jetbrains.skia.Matrix33(m.clone()); }
    /** from Skia's Matrix33 */
    public void setFromSkia(org.jetbrains.skia.Matrix33 s) { changed(); System.arraycopy(s.getMat(), 0, m, 0, 9); }

    @Override public boolean equals(Object o) { return o instanceof Matrix x && Arrays.equals(m, x.m); }
    @Override public int hashCode() { return Arrays.hashCode(m); }
    @Override public String toString() { return "Matrix{" + toShortString() + "}"; }
    public String toShortString() {
        return "[" + m[0] + ", " + m[1] + ", " + m[2] + "][" + m[3] + ", " + m[4] + ", " + m[5] + "][" + m[6] + ", " + m[7] + ", " + m[8] + "]";
    }
}
