package org.hypnos.launcher;

/**
 * The launcher's entrance: the choreography of its first appearance after the process starts (at a boot, once the
 * boot animation has faded to black). Groups of things come in one after another, each on its own spring released
 * after a small delay (staggered): opacity on an effects spring, never overshooting, and a rise into place on a
 * standard spatial one. The springs are closed forms of time (Spring.at), so a shelf of cards each on its own spring
 * needs no object per card and nothing is allocated per frame.
 *
 * States: off (drawn as usual), waiting (drawn black, as the boot animation ended, and asking for no frame: the view
 * waits for play()), playing (frame() gives the time; once the last spring has settled it is off again).
 */
final class Entrance {
    private static final int OFF = 0, WAITING = 1, PLAYING = 2;
    private int state = OFF;
    private long start;
    private float t, end;

    /** drawn black until play(): the first frame the system sees is the boot animation's last one */
    void await() { state = WAITING; }

    /** starts with the next frame; end: when the last spring has settled (s, its delay plus its settling) */
    void play(float end) {
        this.end = end;
        state = PLAYING;
        start = 0;
    }

    boolean waiting() { return state == WAITING; }

    boolean playing() { return state == PLAYING; }

    /** a frame at now (ns): true while the entrance still moves (the view asks for the next frame) */
    boolean frame(long now) {
        if (state != PLAYING) return false;
        if (start == 0) start = now;
        t = Spring.durationScale <= 0f ? Float.MAX_VALUE : (now - start) / 1e9f / Spring.durationScale;
        if (t >= end) { state = OFF; return false; }
        return true;
    }

    /** the opacity of a thing released `delay` seconds in (an effects spring: 0 to 1, no overshoot); 1 when off */
    float alpha(float delay) { return state == PLAYING ? Spring.at(t - delay, Tokens.EFFECTS_DEFAULT) : state == WAITING ? 0f : 1f; }

    /** how much of its rise a thing released `delay` s in has left (standard spatial: 1 to 0, a hair of overshoot) */
    float rise(float delay) { return state == PLAYING ? 1f - Spring.at(t - delay, Tokens.STANDARD_DEFAULT) : state == WAITING ? 1f : 0f; }

    /** the background's opacity over black (the slow effects spring: the first thing in, the last to finish) */
    float background() { return state == PLAYING ? Spring.at(t, Tokens.EFFECTS_SLOW) : state == WAITING ? 0f : 1f; }

    /** a spring {damping, stiffness} released `delay` s in: 0 to 1 (a spatial one may overshoot); 1 when off */
    float at(float delay, float[] spring) { return state == PLAYING ? Spring.at(t - delay, spring) : state == WAITING ? 0f : 1f; }
}
