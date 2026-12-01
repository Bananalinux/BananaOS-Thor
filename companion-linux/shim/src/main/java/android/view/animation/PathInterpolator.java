package android.view.animation;

/**
 * PathInterpolator for a cubic Bezier from (0,0) to (1,1), as AOSP's: the curve is flattened (precision 0.002) into points and
 * the output is interpolated linearly between the two points around x.
 */
public class PathInterpolator extends BaseInterpolator {
    private float[] xs, ys;

    public PathInterpolator(float controlX, float controlY) { build(2f / 3f * controlX, 2f / 3f * controlY, 1f / 3f + 2f / 3f * controlX, 1f / 3f + 2f / 3f * controlY); }
    public PathInterpolator(float x1, float y1, float x2, float y2) { build(x1, y1, x2, y2); }

    private void build(float x1, float y1, float x2, float y2) {
        int n = 500;
        xs = new float[n + 1]; ys = new float[n + 1];
        for (int i = 0; i <= n; i++) {
            double t = i / (double) n, u = 1 - t;
            xs[i] = (float) (3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t);
            ys[i] = (float) (3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t);
        }
    }

    @Override public float getInterpolation(float t) {
        if (t <= 0) return 0;
        if (t >= 1) return 1;
        int startIndex = 0, endIndex = xs.length - 1;
        while (endIndex - startIndex > 1) {
            int midIndex = (startIndex + endIndex) / 2;
            if (t < xs[midIndex]) endIndex = midIndex; else startIndex = midIndex;
        }
        float xRange = xs[endIndex] - xs[startIndex];
        if (xRange == 0) return ys[startIndex];
        float fraction = (t - xs[startIndex]) / xRange;
        return ys[startIndex] + fraction * (ys[endIndex] - ys[startIndex]);
    }
}
