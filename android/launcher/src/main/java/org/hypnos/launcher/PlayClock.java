package org.hypnos.launcher;

/**
 * A game's play time as Games counts it: in stretches, each from the start (or from the game being brought back) to
 * the launcher coming back, recorded once. Times are on the monotonic clock (SystemClock.elapsedRealtime: a network
 * time sync never moves them). Also says whether a game "closed as it started": the launcher back soon after a real
 * start (not a resume), before anything was recorded. Plain Java, used on the main thread, host-tested (tests/java).
 */
final class PlayClock {
    /** the launcher back this soon after a start, with the game's task gone: the game closed as it started */
    static final long EARLY_EXIT_MS = 5000;

    private long started;
    /** told: this stretch is recorded (or there is none); fresh: it began with a start, not a resume */
    private boolean told = true, fresh;
    private int starts;

    /** a game started at now */
    void start(long now) {
        started = now;
        told = false;
        fresh = true;
        starts++;
    }

    /** the launcher is back at now: this stretch's seconds to record, once (-1: recorded already, or none) */
    long back(long now) {
        if (told) return -1;
        told = true;
        return Math.max(0, (now - started) / 1000);
    }

    /**
     * the game brought back at now: a new stretch, but only once the last one was recorded (brought forward from the
     * bottom screen while it played all along on the top one, its time so far is still to be counted)
     */
    void resumed(long now) {
        if (!told) return;
        started = now;
        told = false;
        fresh = false;
    }

    /** started (not brought back) at most EARLY_EXIT_MS before now, and nothing recorded since */
    boolean justStarted(long now) { return fresh && !told && now - started <= EARLY_EXIT_MS; }

    /** the game closed as it started: nothing to record */
    void dropped() { told = true; }

    /** how many starts so far: a check made for one start never acts on the next */
    int starts() { return starts; }
}
