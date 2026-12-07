package org.hypnos.launcher;

/**
 * Which Thor tap a window chord swallows (docs/gaming-lineage/gestures.md, "Pad"): a Thor press that made a chord is
 * not a tap, so the launcher's tap of that press (ThorButton, heard through hypnos-hwd) must be dropped, and no other.
 *
 * ThorMenu's key handler says "thor_chord" when the press makes its first chord and "thor_chord_end" when that press
 * is let go. The swallow holds while the press is down, and for GRACE_MS after its release (hwd's tap of the same
 * release comes by another path and may arrive a little after). Without the end (a key handler that never says it),
 * it holds at most as long as a press can last and still be a tap (ThorButton.HOLD_MS) plus GRACE_MS. Either way a
 * later, separate press is never taken for the chord's. Pure Java: GestureTest covers it.
 */
final class ChordTap {
    static final long GRACE_MS = 600;

    private boolean on;
    private long at, until = -1;

    /** the press under way made a chord (now: uptime ms) */
    void chord(long now) { on = true; at = now; until = -1; }

    /** that press was let go */
    void released(long now) { if (on) until = now + GRACE_MS; }

    /** a tap of the Thor key at now, whose longest press is tapMs: true once if it is the chord's press (drop it) */
    boolean take(long now, long tapMs) {
        boolean was = on && (until >= 0 ? now <= until : now - at <= tapMs + GRACE_MS);
        on = false;
        return was;
    }
}
