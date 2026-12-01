package android.graphics;

import java.util.Arrays;

/** android.graphics.ColorMatrix: 4x5, translation in 0..255 (AOSP semantics). */
public class ColorMatrix {
    private final float[] mArray = new float[20];

    public ColorMatrix() { reset(); }
    public ColorMatrix(float[] src) { System.arraycopy(src, 0, mArray, 0, 20); }
    public ColorMatrix(ColorMatrix src) { System.arraycopy(src.mArray, 0, mArray, 0, 20); }

    public final float[] getArray() { return mArray; }
    public void reset() { Arrays.fill(mArray, 0); mArray[0] = mArray[6] = mArray[12] = mArray[18] = 1; }
    public void set(ColorMatrix src) { System.arraycopy(src.mArray, 0, mArray, 0, 20); }
    public void set(float[] src) { System.arraycopy(src, 0, mArray, 0, 20); }

    public void setScale(float rScale, float gScale, float bScale, float aScale) {
        Arrays.fill(mArray, 0);
        mArray[0] = rScale; mArray[6] = gScale; mArray[12] = bScale; mArray[18] = aScale;
    }

    public void setRotate(int axis, float degrees) {
        reset();
        double radians = Math.toRadians(degrees);
        float cosine = (float) Math.cos(radians), sine = (float) Math.sin(radians);
        switch (axis) {
            case 0: mArray[6] = mArray[12] = cosine; mArray[7] = sine; mArray[11] = -sine; break;
            case 1: mArray[0] = mArray[12] = cosine; mArray[2] = -sine; mArray[10] = sine; break;
            case 2: mArray[0] = mArray[6] = cosine; mArray[1] = sine; mArray[5] = -sine; break;
            default: throw new RuntimeException();
        }
    }

    public void setConcat(ColorMatrix matA, ColorMatrix matB) {
        float[] tmp = (matA == this || matB == this) ? new float[20] : mArray;
        float[] a = matA.mArray, b = matB.mArray;
        int index = 0;
        for (int j = 0; j < 20; j += 5) {
            for (int i = 0; i < 4; i++) tmp[index++] = a[j] * b[i] + a[j + 1] * b[i + 5] + a[j + 2] * b[i + 10] + a[j + 3] * b[i + 15];
            tmp[index++] = a[j] * b[4] + a[j + 1] * b[9] + a[j + 2] * b[14] + a[j + 3] * b[19] + a[j + 4];
        }
        if (tmp != mArray) System.arraycopy(tmp, 0, mArray, 0, 20);
    }
    public void preConcat(ColorMatrix prematrix) { setConcat(this, prematrix); }
    public void postConcat(ColorMatrix postmatrix) { setConcat(postmatrix, this); }

    public void setSaturation(float sat) {
        reset();
        float[] m = mArray;
        final float invSat = 1 - sat;
        final float R = 0.213f * invSat, G = 0.715f * invSat, B = 0.072f * invSat;
        m[0] = R + sat; m[1] = G;       m[2] = B;
        m[5] = R;       m[6] = G + sat; m[7] = B;
        m[10] = R;      m[11] = G;      m[12] = B + sat;
    }

    public void setRGB2YUV() {
        reset(); float[] m = mArray;
        m[0] = 0.299f; m[1] = 0.587f; m[2] = 0.114f;
        m[5] = -0.16874f; m[6] = -0.33126f; m[7] = 0.5f;
        m[10] = 0.5f; m[11] = -0.41869f; m[12] = -0.08131f;
    }

    /** Skia's form: the translation column in 0..1 */
    org.jetbrains.skia.ColorMatrix toSkia() {
        float[] s = mArray.clone();
        s[4] /= 255f; s[9] /= 255f; s[14] /= 255f; s[19] /= 255f;
        return new org.jetbrains.skia.ColorMatrix(s);
    }

    @Override public boolean equals(Object o) { return o instanceof ColorMatrix c && Arrays.equals(mArray, c.mArray); }
    @Override public int hashCode() { return Arrays.hashCode(mArray); }
}
