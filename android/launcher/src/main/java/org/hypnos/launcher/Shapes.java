package org.hypnos.launcher;

import android.graphics.Path;

/**
 * Material 3's shapes as outlines for shape morphing, the expressive motion's signature. Each shape is its outline's
 * radius r(theta) on N angles (theta = 0 to the right, clockwise on screen, so with y down as on a canvas), its
 * largest radius 1. Two shapes morph radially: r = a + (b - a) * p, where p comes from a spring and may overshoot past
 * 1, the outline then going a little beyond b and coming back.
 *
 * The definitions are the boot animation's (android/homeboot/bootanimation/make-bootanimation.py, _shapes): the
 * 9-sided cookie is the HypnOS mark's own (branding/hypnos/make-logo.py, cookie_radius), the soft burst, pentagon and
 * sunny are rounded polygons and stars, the 4-sided cookie is the same lobe formula with four lobes; pill and oval
 * (diagonal, as Material's are) complete the loading indicator's set.
 *
 * Everything is computed once, when the class loads. Drawing a shape (morph) only refills a Path the caller owns and
 * keeps: nothing is allocated per frame, and there is no trigonometry per point (the angles' sines and cosines are
 * tables; a rotation is one sine and one cosine per call).
 */
final class Shapes {
    /** the outline's samples: 2 degrees apart */
    static final int N = 180;
    private static final float[] COS = new float[N], SIN = new float[N];
    static {
        for (int i = 0; i < N; i++) {
            double th = 2 * Math.PI * i / N;
            COS[i] = (float) Math.cos(th);
            SIN[i] = (float) Math.sin(th);
        }
    }

    static final float[] CIRCLE = normalised(new double[N]);
    /** the HypnOS mark: 9 lobes, a tip straight up (make-logo.py: LOBES 9, SCALLOP 0.11, VALLEY 0.06) */
    static final float[] COOKIE9 = lobes(9, 0.11, 0.06);
    static final float[] COOKIE4 = lobes(4, 0.17, 0.10);
    static final float[] SOFTBURST = rounded(polygon(10, 0.78), 0.10);
    static final float[] PENTAGON = rounded(polygon(5, 0), 0.16);
    static final float[] SUNNY = rounded(polygon(8, 0.86), 0.05);
    /** a five-pointed star, its points rounded (a favourite's mark) */
    static final float[] STAR = rounded(polygon(5, 0.5), 0.07);
    /** a capsule on the diagonal (up to the right), as thick as 0.58 of its half length */
    static final float[] PILL = pill(0.58, -45);
    /** an ellipse on the other diagonal, its short axis 0.64 of its long one */
    static final float[] OVAL = oval(0.64, 45);

    /** the loading indicator's sequence (Material 3's order), back to the first after the last */
    static final float[][] LOADING = { SOFTBURST, COOKIE9, PENTAGON, PILL, SUNNY, COOKIE4, OVAL };

    /**
     * The morph of a into b at p (any value: past 1 extrapolates) as a closed outline into out (reset first),
     * centred on (cx, cy), the shapes' largest radius `radius`, turned rot degrees clockwise.
     */
    static void morph(Path out, float[] a, float[] b, float p, float cx, float cy, float radius, float rot) {
        double rad = Math.toRadians(rot);
        float cr = (float) Math.cos(rad), sr = (float) Math.sin(rad);
        out.reset();
        for (int i = 0; i < N; i++) {
            float r = Math.max(0f, a[i] + (b[i] - a[i]) * p) * radius;
            float x = r * COS[i], y = r * SIN[i];
            float px = cx + x * cr - y * sr, py = cy + x * sr + y * cr;
            if (i == 0) out.moveTo(px, py); else out.lineTo(px, py);
        }
        out.close();
    }

    /**
     * Material 3's loading indicator, t seconds after it started (real time already divided by the animator duration
     * scale): a new shape every Tokens.MORPH_MS on the bouncy Tokens.MORPH spring, a quarter turn with each morph,
     * and one slow turn every Tokens.TURN_MS on top. Into out, as morph().
     */
    static void loading(Path out, float t, float cx, float cy, float radius) {
        float period = Tokens.MORPH_MS / 1000f;
        int m = (int) (t / period);
        float p = Spring.at(t - m * period, Tokens.MORPH);
        float rot = 90f * (m % 4 + p) + 360f * ((t * 1000f) % Tokens.TURN_MS) / Tokens.TURN_MS;
        morph(out, LOADING[m % LOADING.length], LOADING[(m + 1) % LOADING.length], p, cx, cy, radius, rot);
    }

    // ---- making the outlines (once) ----------------------------------------------------------------------------------

    private static double theta(int i) { return 2 * Math.PI * i / N; }

    /** n rounded lobes, a tip straight up: the cookies (make-logo.py's cookie_radius) */
    private static float[] lobes(int n, double depth, double valley) {
        double[] r = new double[N];
        for (int i = 0; i < N; i++) {
            double c = Math.cos(n * (theta(i) + Math.PI / 2) / 2);
            r[i] = 1 - depth * (1 - Math.sqrt((c * c + valley) / (1 + valley)));
        }
        return normalised(r);
    }

    /**
     * A regular polygon with a corner straight up, or (inner > 0) a star of 2n points alternating 1 and inner: its
     * outline's radius at each angle (where the ray from the centre leaves it).
     */
    private static double[] polygon(int n, double inner) {
        int k = inner > 0 ? 2 * n : n;
        double[] px = new double[k], py = new double[k];
        for (int i = 0; i < k; i++) {
            double a = -Math.PI / 2 + 2 * Math.PI * i / k, r = inner > 0 && i % 2 == 1 ? inner : 1;
            px[i] = r * Math.cos(a);
            py[i] = r * Math.sin(a);
        }
        double[] out = new double[N];
        for (int i = 0; i < N; i++) {
            double dx = Math.cos(theta(i)), dy = Math.sin(theta(i)), best = 2;
            for (int e = 0; e < k; e++) {
                double ax = px[e], ay = py[e], bx = px[(e + 1) % k] - ax, by = py[(e + 1) % k] - ay;
                double det = dx * -by + bx * dy;	// (t * d = a + s * b)
                if (Math.abs(det) < 1e-12) continue;
                double t = (ax * -by + bx * ay) / det, s = (dx * ay - dy * ax) / det;
                if (t > 0 && s >= -1e-9 && s <= 1 + 1e-9) best = Math.min(best, t);
            }
            out[i] = best;
        }
        return out;
    }

    /** corners rounded: the radius smoothed along the outline by a circular Gaussian `width` radians wide */
    private static float[] rounded(double[] r, double width) {
        double[] out = new double[N], k = new double[N];
        double sum = 0;
        for (int i = 0; i < N; i++) {
            double d = Math.min(theta(i), 2 * Math.PI - theta(i));
            k[i] = Math.exp(-0.5 * (d / width) * (d / width));
            sum += k[i];
        }
        for (int i = 0; i < N; i++) {
            double v = 0;
            for (int j = 0; j < N; j++) v += r[(i - j + N) % N] * k[j];
            out[i] = v / sum;
        }
        return normalised(out);
    }

    private static float[] pill(double thick, double axisDeg) {
        double ux = Math.cos(Math.toRadians(axisDeg)), uy = Math.sin(Math.toRadians(axisDeg)), half = 1 - thick;
        double[] r = new double[N];
        for (int i = 0; i < N; i++) {
            double dx = Math.cos(theta(i)), dy = Math.sin(theta(i)), lo = 0, hi = 2;
            for (int it = 0; it < 40; it++) {
                double m = (lo + hi) / 2, x = m * dx, y = m * dy;
                double along = Math.max(-half, Math.min(half, x * ux + y * uy));
                double ex = x - along * ux, ey = y - along * uy;
                if (ex * ex + ey * ey <= thick * thick) lo = m; else hi = m;
            }
            r[i] = lo;
        }
        return normalised(r);
    }

    private static float[] oval(double ratio, double axisDeg) {
        double[] r = new double[N];
        for (int i = 0; i < N; i++) {
            double phi = theta(i) - Math.toRadians(axisDeg), c = Math.cos(phi), s = Math.sin(phi) / ratio;
            r[i] = 1 / Math.sqrt(c * c + s * s);
        }
        return normalised(r);
    }

    /** the radii scaled so the largest is 1 (all zero: a circle) */
    private static float[] normalised(double[] r) {
        double max = 0;
        for (double v : r) max = Math.max(max, v);
        float[] out = new float[N];
        for (int i = 0; i < N; i++) out[i] = max == 0 ? 1f : (float) (r[i] / max);
        return out;
    }

    private Shapes() { }
}
