package org.hypnos.thormenu;

/**
 * The Thor key (the AYN button under the bottom screen, KEY_F24 on gpio-keys) as presses: a tap and a hold.
 *
 *   tap   released before the hold time: the menu opens; with the menu open, it closes and play goes on
 *   hold  still down at the hold time (fired then, while held, not at release): the bottom screen off, or on again
 *
 * Its edges come from two places (docs/gaming-lineage/thormenu.md, "How the key reaches ThorMenu"):
 *   KEY_HANDLER  our DeviceKeyHandler in system_server (KeyHandler.java): the key is consumed there, so the game
 *                never sees KEYCODE_F24
 *   HWD          hypnos-hwd's "EVENT home down/tap/release" (android/system/hwd/PROTOCOL.md), which reads the input
 *                device itself: the route when the ROM's overlay doesn't load our key handler
 * Both report the same press. Once the key handler has spoken it is the only source (a late hwd edge can otherwise
 * arrive after the key handler's release and look like a second press); before that, whichever comes first wins and a
 * down while down or an up while up is the other source's echo and is dropped.
 *
 * Pure logic: the clock and the timer are given (Scheduler), so tests/host drives it without Android.
 */
public final class ThorKey {
    public static final int KEY_HANDLER = 0, HWD = 1;

    public interface Scheduler {
        /** run r after ms; a later cancel(r) stops it */
        void schedule(Runnable r, long ms);
        void cancel(Runnable r);
    }

    public interface Listener {
        void onTap();
        void onHold();
    }

    private final Scheduler scheduler;
    private final Listener listener;
    private final long holdMs;
    private boolean down, held, keyHandlerSeen, asleepPress;
    private final Runnable hold = this::fireHold;

    public ThorKey(Scheduler scheduler, Listener listener, long holdMs) {
        this.scheduler = scheduler;
        this.listener = listener;
        this.holdMs = holdMs;
    }

    /** an edge of the key; returns whether it was taken (false: an echo, or hwd after the key handler) */
    public boolean edge(boolean isDown, int source) {
        if (source == KEY_HANDLER) keyHandlerSeen = true;
        else if (keyHandlerSeen) return false;
        if (isDown == down) return false;
        down = isDown;
        if (isDown) {
            held = false;
            scheduler.schedule(hold, holdMs);
            return true;
        }
        scheduler.cancel(hold);
        if (!held) listener.onTap();
        return true;
    }

    /**
     * hypnos-hwd's line while the screen is on or off. The daemon reads the key whatever the screen does, so a press
     * that wakes the Thor arrives here too: one that went down with the screen off is not a press of the menu's (its
     * release neither, though the screen is on by then), or waking would open the menu.
     */
    public boolean hwdLine(String line, boolean screenOn) {
        switch (line.trim()) {
            case "EVENT home down":
                if (!screenOn && !keyHandlerSeen) { asleepPress = true; return false; }
                asleepPress = false;
                break;
            case "EVENT home tap":
            case "EVENT home release":
                if (asleepPress) { asleepPress = false; return false; }
                break;
            default:
                break;
        }
        return hwdLine(line);
    }

    /** hypnos-hwd's line, as PROTOCOL.md's events table; other lines are not the key's */
    public boolean hwdLine(String line) {
        switch (line.trim()) {
            case "EVENT home down": return edge(true, HWD);
            case "EVENT home tap":
            case "EVENT home release": return edge(false, HWD);
            default: return false; // ("EVENT home hold" is the daemon's own 3 s timer: ours decides)
        }
    }

    /**
     * The press under way made a window chord (KeyHandler, Chords; gestures.md): neither its tap nor its hold may
     * happen. Its release still arrives and is then taken without effect.
     */
    public void cancel() {
        if (!down) return;
        scheduler.cancel(hold);
        held = true;
    }

    /**
     * A press that ends without being one, where the key handler isn't loaded: hypnos-hwd's connection ended (the
     * daemon restarted: the press it saw go down won't be seen going up), or Android cancelled the key in the menu's
     * window (the focus gone mid-press). Forgotten, without a tap, and its hold not fired (the bottom screen would go
     * off for a key let go long ago); the next press is then not taken for an echo. A press from the key handler is
     * left alone.
     */
    public void forget() {
        if (keyHandlerSeen || !down) return;
        down = false;
        scheduler.cancel(hold);
    }

    public boolean isDown() { return down; }

    public boolean keyHandlerSeen() { return keyHandlerSeen; }

    private void fireHold() {
        if (!down || held) return;
        held = true;
        listener.onHold();
    }
}
