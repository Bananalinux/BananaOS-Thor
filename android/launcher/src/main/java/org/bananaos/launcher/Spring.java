package org.bananaos.launcher;

/**
 * One animated value moved by a damped spring (Material 3 Expressive motion: Tokens.SPATIAL_*, EFFECTS_*). No
 * allocation per step, no Animator objects: the view that owns it calls step() from onDraw with the frame's time and
 * asks for the next frame only while some spring is still moving, so a settled screen draws nothing.
 *
 * The time is multiplied by the system's animator duration scale (Developer options), like platform animations:
 * a scale of 0 jumps straight to the target.
 */
public final class Spring {
    public float value, velocity, target;
    private float damping, stiffness;

    /** set by the views from ValueAnimator.getDurationScale() (1 on the host) */
    public static float durationScale = 1f;

    public Spring(float v, float[] params) { value = target = v; set(params); }

    public void set(float[] params) { damping = params[0]; stiffness = params[1]; }

    public void to(float t) { target = t; }

    public void snap(float v) { value = target = v; velocity = 0; }

    public boolean moving() { return value != target || velocity != 0; }

    /**
     * Advance by dt seconds (clamped: a dropped frame doesn't make the spring jump). Semi-implicit Euler in fixed
     * 4 ms sub-steps, stable for the stiffest token (3800) at 120 Hz. Returns true while still moving.
     */
    public boolean step(float dt) {
        if (!moving()) return false;
        if (durationScale <= 0f) { snap(target); return false; }
        dt = Math.min(dt, 0.064f) / durationScale;
        float k = stiffness, c = 2f * damping * (float) Math.sqrt(stiffness);
        while (dt > 0f) {
            float h = Math.min(dt, 0.004f);
            float a = -k * (value - target) - c * velocity;
            velocity += a * h;
            value += velocity * h;
            dt -= h;
        }
        // settled: within a hundredth of a pixel (or of a unit for scales) and nearly still
        float scale = Math.max(1f, Math.abs(target)) * 1e-4f;
        if (Math.abs(value - target) < Math.max(scale, 0.01f) && Math.abs(velocity) < 0.5f) snap(target);
        return moving();
    }
}
