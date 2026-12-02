package android.view.animation;

public class AccelerateInterpolator extends BaseInterpolator {
    private final float factor;
    public AccelerateInterpolator() { this(1.0f); }
    public AccelerateInterpolator(float factor) { this.factor = factor; }
    @Override public float getInterpolation(float input) { return factor == 1.0f ? input * input : (float) Math.pow(input, 2 * factor); }
}
