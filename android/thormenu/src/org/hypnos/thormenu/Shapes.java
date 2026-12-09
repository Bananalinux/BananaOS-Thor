package org.hypnos.thormenu;

import android.graphics.Path;

/**
 * Material 3 Expressive's shapes, and their morphs, the way the launcher draws them (its Shapes.java has the same
 * design) and the boot animation renders them (android/homeboot/bootanimation/make-bootanimation.py, _shapes).
 *
 * Each shape is an outline radius r(theta), sampled at N angles and normalised so its largest radius is 1 (theta in
 * screen coordinates, y down, so -90 degrees points up). A morph mixes two shapes' radii at each angle:
 * r = a + (b - a) * p, with p the morph's progress, which may pass 1 (a spatial spring overshooting) and come back.
 * Everything is worked out once, when the class loads; drawing writes into a Path the caller keeps (rewound first,
 * so its storage is reused), so a frame allocates nothing once the path has held one outline (MenuView draws one
 * when it is made).
 *
 * The shapes: CIRCLE; COOKIE9, the HypnOS mark's 9-sided cookie (branding/hypnos/make-logo.py, cookie_radius);
 * SOFTBURST, PENTAGON, SUNNY, COOKIE4 (as make-bootanimation.py); PILL and OVAL (the loading indicator's other two,
 * on the diagonal as Material's are). LOADING is the loading indicator's sequence.
 *
 * Drawing is for the UI thread only (one scratch outline, shared).
 */
public final class Shapes {
    /** samples per outline */
    public static final int N = 180;
    public static final int CIRCLE = 0, COOKIE9 = 1, SOFTBURST = 2, PENTAGON = 3, PILL = 4, SUNNY = 5, COOKIE4 = 6,
        OVAL = 7;
    public static final String[] NAMES = { "circle", "cookie9", "softburst", "pentagon", "pill", "sunny", "cookie4", "oval" };
    /** Material 3's loading indicator, in order (LoadingIndicator: soft burst, 9-sided cookie, pentagon, pill,
     *  sunny, 4-sided cookie, oval), then round again */
    public static final int[] LOADING = { SOFTBURST, COOKIE9, PENTAGON, PILL, SUNNY, COOKIE4, OVAL };

    /** R[shape][i]: the radius at angle 2 pi i / N, the largest 1 */
    private static final float[][] R = new float[NAMES.length][];
    private static final float[] COS = new float[N], SIN = new float[N];
    private static final float[] X = new float[N], Y = new float[N];

    static {
        final int fine = N * 4; // (worked out finer, then sampled: the rounding is narrower than N's spacing)
        double[][] raw = new double[NAMES.length][];
        raw[CIRCLE] = new double[fine];
        java.util.Arrays.fill(raw[CIRCLE], 1);
        raw[COOKIE9] = lobes(fine, 9, 0.11, 0.06);
        raw[SOFTBURST] = round(radial(fine, star(10, 0.78)), 0.10);
        raw[PENTAGON] = round(radial(fine, star(5, 0)), 0.16);
        raw[SUNNY] = round(radial(fine, star(8, 0.86)), 0.05);
        raw[COOKIE4] = lobes(fine, 4, 0.17, 0.10);
        raw[PILL] = radial(fine, (x, y) -> { // a stadium, 1 long and 0.6 high (half-sizes), on the diagonal
            double u = (x - y) * Math.sqrt(0.5), v = (x + y) * Math.sqrt(0.5), h = 0.6;
            double d = Math.max(0, Math.abs(u) - (1 - h));
            return d * d + v * v <= h * h;
        });
        raw[OVAL] = radial(fine, (x, y) -> { // an ellipse, 1 by 0.72, on the other diagonal
            double u = (x + y) * Math.sqrt(0.5), v = (y - x) * Math.sqrt(0.5);
            return u * u + v * v / (0.72 * 0.72) <= 1;
        });
        for (int s = 0; s < NAMES.length; s++) {
            double max = 0;
            for (int i = 0; i < N; i++) max = Math.max(max, raw[s][i * (fine / N)]);
            R[s] = new float[N];
            for (int i = 0; i < N; i++) R[s][i] = (float) (raw[s][i * (fine / N)] / max);
        }
        for (int i = 0; i < N; i++) {
            double th = 2 * Math.PI * i / N;
            COS[i] = (float) Math.cos(th);
            SIN[i] = (float) Math.sin(th);
        }
    }

    private Shapes() { }

    /** shape s's radius at sample i (angle 2 pi i / N) */
    public static float radius(int s, int i) { return R[s][i]; }

    /** the morph from a to b at progress p (past 1 allowed), at sample i */
    public static float mix(int a, int b, float p, int i) { return R[a][i] + (R[b][i] - R[a][i]) * p; }

    /**
     * The outline of the morph from a to b at progress p into path (reset first): centred on (cx, cy), its largest
     * radius `radius` (px), turned by rot degrees (clockwise on screen). A smooth closed curve (quadratics through
     * the samples' midpoints).
     */
    public static void outline(Path path, int a, int b, float p, float cx, float cy, float radius, float rot) {
        final float[] ra = R[a], rb = R[b];
        final double rr = Math.toRadians(rot);
        final float cr = (float) Math.cos(rr), sr = (float) Math.sin(rr);
        for (int i = 0; i < N; i++) {
            float r = radius * (ra[i] + (rb[i] - ra[i]) * p);
            X[i] = cx + r * (COS[i] * cr - SIN[i] * sr);
            Y[i] = cy + r * (SIN[i] * cr + COS[i] * sr);
        }
        path.rewind(); // (keeps its storage: no allocation once the path has held an outline)
        path.moveTo((X[N - 1] + X[0]) / 2, (Y[N - 1] + Y[0]) / 2);
        for (int i = 0; i < N; i++) {
            int j = i + 1 == N ? 0 : i + 1;
            path.quadTo(X[i], Y[i], (X[i] + X[j]) / 2, (Y[i] + Y[j]) / 2);
        }
        path.close();
    }

    /**
     * Material 3's loading indicator at ms (animator time) since it started, into path: a morph through LOADING
     * every Theme17.MORPH_MS on the morph spring (0.6, 200), a quarter turn with each morph, and the whole turning
     * once every Theme17.TURN_MS.
     */
    public static void loading(Path path, float ms, float cx, float cy, float radius) {
        final int m = (int) (ms / Theme17.MORPH_MS);
        final float p = Theme17.MORPH.value(ms - m * (float) Theme17.MORPH_MS);
        final float rot = 90f * ((m & 3) + p) + 360f * ((ms % Theme17.TURN_MS) / Theme17.TURN_MS);
        outline(path, LOADING[m % LOADING.length], LOADING[(m + 1) % LOADING.length], p, cx, cy, radius, rot);
    }

    // ---- building the tables (once) -------------------------------------------------------------------------------
    private interface Inside { boolean at(double x, double y); }

    /** n rounded lobes (make-bootanimation.py's lobes; make-logo.py's cookie_radius for n = 9): a tip points up */
    private static double[] lobes(int fine, int n, double depth, double valley) {
        double[] r = new double[fine];
        for (int i = 0; i < fine; i++) {
            double th = 2 * Math.PI * i / fine, c = Math.cos(n * (th + Math.PI / 2) / 2);
            r[i] = 1 - depth * (1 - Math.sqrt((c * c + valley) / (1 + valley)));
        }
        return r;
    }

    /** a regular n-gon (inner 0) or a star of 2n points alternating 1 and inner, a point up */
    private static Inside star(int n, double inner) {
        final int k = inner > 0 ? 2 * n : n;
        final double[] px = new double[k], py = new double[k];
        for (int i = 0; i < k; i++) {
            double a = -Math.PI / 2 + (inner > 0 ? Math.PI * i / n : 2 * Math.PI * i / n);
            double r = inner > 0 && i % 2 == 1 ? inner : 1;
            px[i] = r * Math.cos(a);
            py[i] = r * Math.sin(a);
        }
        return (x, y) -> {
            boolean in = false;
            for (int i = 0, j = k - 1; i < k; j = i++) {
                if ((py[i] > y) != (py[j] > y) && x < (px[j] - px[i]) * (y - py[i]) / (py[j] - py[i]) + px[i]) in = !in;
            }
            return in;
        };
    }

    /** a star-shaped region's outline as its radius at each angle (bisection along the ray) */
    private static double[] radial(int fine, Inside in) {
        double[] r = new double[fine];
        for (int i = 0; i < fine; i++) {
            double th = 2 * Math.PI * i / fine, lo = 0, hi = 2;
            for (int k = 0; k < 30; k++) {
                double m = (lo + hi) / 2;
                if (in.at(m * Math.cos(th), m * Math.sin(th))) lo = m; else hi = m;
            }
            r[i] = lo;
        }
        return r;
    }

    /** corners rounded: the radius smoothed along the outline by a circular Gaussian `width` radians wide */
    private static double[] round(double[] r, double width) {
        final int n = r.length;
        double[] k = new double[n];
        double sum = 0;
        for (int i = 0; i < n; i++) {
            double d = 2 * Math.PI * Math.min(i, n - i) / n;
            k[i] = Math.exp(-0.5 * (d / width) * (d / width));
            sum += k[i];
        }
        double[] out = new double[n];
        for (int i = 0; i < n; i++) {
            double v = 0;
            for (int j = 0; j < n; j++) {
                if (k[j] < 1e-9 * sum) continue;
                v += r[(i - j + n) % n] * k[j];
            }
            out[i] = v / sum;
        }
        return out;
    }
}
