package org.hypnos.launcher;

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
    // how close to its target it counts as settled, in its own unit (and a fiftieth of that per second of speed)
    private float precision = 0.01f;

    /** set by the views from ValueAnimator.getDurationScale() (1 on the host) */
    public static float durationScale = 1f;

    public Spring(float v, float[] params) { value = target = v; set(params); }

    /**
     * A spring {damping ratio, stiffness} released at rest from 0 towards 1, t seconds after its release: the closed
     * form of what step() integrates. For motion that is a pure function of time (staggered entrances, the loading
     * indicator's morphs), so that a group of items each on its own spring needs no object per item. t is real time:
     * the caller divides it by durationScale. Before the release (t <= 0) it is 0.
     */
    public static float at(float t, float[] params) {
        if (t <= 0f) return 0f;
        double z = params[0], w = Math.sqrt(params[1]);
        if (z >= 1) return (float) (1 - Math.exp(-w * t) * (1 + w * t));
        double wd = w * Math.sqrt(1 - z * z);
        return (float) (1 - Math.exp(-z * w * t) * (Math.cos(wd * t) + z * w / wd * Math.sin(wd * t)));
    }

    public void set(float[] params) { damping = params[0]; stiffness = params[1]; }

    /**
     * How close to its target the spring counts as settled (default a hundredth of its unit). A spring whose unit is
     * large on screen (a tile's step, a size) is given a finer one, so its settling snap stays under a pixel.
     */
    public Spring precision(float p) { precision = p; return this; }

    /** a new target; the value and the velocity carry on from where they are (see retarget) */
    public void to(float t) { target = t; }

    /**
     * A new target mid-flight, the motion carried on: the value and the velocity stay as they are, so a key that
     * interrupts a moving highlight bends its path towards the new place without a frame of hesitation (Material's
     * spring interruption). This is what to() has always done; retarget names it for callers that rely on it. Never
     * write snap(value) before it: snap zeroes the velocity, and the motion would stop for a frame and start again.
     */
    public void retarget(float t) { target = t; }

    /** at v at once, still (the velocity dropped): for a new start, never for a change of target mid-flight */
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
        // settled: within its precision (or a ten-thousandth of a large target) and nearly still
        float scale = Math.max(1f, Math.abs(target)) * 1e-4f;
        if (Math.abs(value - target) < Math.max(scale, precision) && Math.abs(velocity) < 50f * precision) snap(target);
        return moving();
    }
}
