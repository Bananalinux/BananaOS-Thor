package org.hypnos.thormenu;

/**
 * "Asks once": the first press of a closing button only asks ("Press again"); a second press on the same thing within
 * WINDOW_MS does it. One question at a time: asking about something else withdraws the last question. Used by Close
 * game (the bar's button, X from anywhere) and by X on an app's row of the Apps tab. Pure Java (host-tested); the
 * caller withdraws the question when the window passes or the menu closes (clear) and draws it while asking().
 */
final class Confirm {
    static final long WINDOW_MS = 3000;

    private Object what;
    private long at;

    /** a press on what at now (uptime ms): true, do it (the second press in time); false, the question is asked now */
    boolean press(Object what, long now) {
        if (this.what != null && this.what.equals(what) && now - at <= WINDOW_MS) { clear(); return true; }
        this.what = what;
        at = now;
        return false;
    }

    /** is the question about what still open at now */
    boolean asking(Object what, long now) { return this.what != null && this.what.equals(what) && now - at <= WINDOW_MS; }

    /** what is being asked about, or null */
    Object subject() { return what; }

    void clear() { what = null; at = 0; }
}
