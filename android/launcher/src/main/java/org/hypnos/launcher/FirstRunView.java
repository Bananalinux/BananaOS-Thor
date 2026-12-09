package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

/**
 * The first run's pages on one screen (docs/gaming-lineage/firstrun.md), drawn with the launcher's own kit (Draw,
 * Tokens, Shapes, Spring): at the left the HypnOS mark, the step, the page's title and what it is for over a large
 * shape that morphs into another with each page; at the right the page's rows in a container; at the foot the pad's
 * hints and the Skip button every page has. Pad and touch both: up and down (L1 and R1 a screenful), A, B back a page,
 * Y skip; a tap on a row, on Skip, on Back; a drag scrolls the rows.
 *
 * Motion is Material 3 Expressive springs only, stepped in onDraw: the focus pill follows the focus and squeezes when
 * pressed, the rows scroll, a page's content slides in from the side it comes from, the step's pill widens, the shape
 * morphs. Frames are asked for only while one of them moves (a busy row's indicator counts as moving). Nothing is
 * allocated per frame: the text is cut and wrapped when the model's version changes (sync(), from input and from the
 * activity), never in onDraw.
 */
public final class FirstRunView extends View {
    static final float MARGIN = 48, LEFT_W = 352, ROW_H = 56, ROW_GAP = 4, PAD = 12, FOOT = 72, PILL_H = 40, SHAPE_R = 164;

    /**
     * The focused erase row: Material's error container and its ink (dark scheme; the error palette is the same
     * whatever the wallpaper's colours), not a grey tint of the error colour
     */
    static final int ERROR_CONTAINER = 0xFF93000A, ON_ERROR_CONTAINER = 0xFFFFDAD6;
    static int dangerFill(Tokens t) { return ERROR_CONTAINER; }
    private static final int MAX_LINES = 5;

    final Draw d;
    private final FirstRun m;
    private int seen = -1, seenPage = -1;
    private long lastFrame;
    private boolean dirty = true;       // something changed since the last frame drawn
    private float time;                 // seconds of animation, for the busy indicator

    // text, made in sync() (and what the rows were then: the page going is drawn from it)
    private String[] label = new String[0], value = new String[0];
    private int[] levels = new int[0];
    private int rowsShown, focusShown = -1;
    private boolean dangerShown;
    private final String[] body = new String[MAX_LINES];
    private int bodyLines;
    private String skip = "", step = "";
    private float skipW;

    // motion
    private final Spring focusY = new Spring(0, Tokens.SPATIAL_FAST), scroll = new Spring(0, Tokens.SPATIAL_DEFAULT),
        slide = new Spring(0, Tokens.SPATIAL_DEFAULT), in = new Spring(0, Tokens.EFFECTS_DEFAULT),
        press = new Spring(0, Tokens.SPATIAL_FAST), enter = new Spring(0, Tokens.EFFECTS_SLOW),
        shapeT = new Spring(0, Tokens.EFFECTS_SLOW), skipTone = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private final Spring[] dot = new Spring[FirstRun.PAGES];
    // the page before, going (a page change crossfades, never a frame with neither): its words and rows as they were,
    // fading out (out: effects, fast) and sliding the other way while the new page comes in under it
    private final Spring out = new Spring(0, Tokens.EFFECTS_FAST);
    private String oldStep = "", oldTitle = "";
    private final String[] oldBody = new String[MAX_LINES];
    private String[] oldLabel = new String[0], oldValue = new String[0];
    private int[] oldLevel = new int[0];
    private int oldLines, oldRows, oldFocus = -1, oldDir = 1;
    private float oldScroll, oldFocusY;
    private boolean oldDanger;
    // the rows changing on a page (the networks coming, one joined moving to the top, Wi-Fi off): each row's identity
    // (keys), where each was (from: its index before, -1 new), the new ones' order (newAt, for their stagger), the
    // rows that went (oldGoing, drawn fading from the kept arrays above); oldWords: the page's words are going too
    private String[] keys = new String[0];
    private int[] from = new int[0], newAt = new int[0];
    private boolean[] oldGoing = new boolean[0];
    private boolean oldWords;
    // a page change overtaking the one before: the page going fades from how opaque it is drawn and from where it is
    // slid to (oldFrom, oldOff, in 40dp); the page coming back, if it was the one going, starts from how it is drawn
    private float oldFrom = 1f, oldOff = 0f, backFrom = 0f, backOff = 0f;
    private int oldPage = -1;
    /** the focused row is moving to its new place (reorder) and the focus pill goes with it, not ahead of it */
    private boolean pillRides;
    /** where the focus pill and the focused row were last drawn (px; the checks ask) */
    float pillDrawnY, rowDrawnY;

    /** where row i is drawn, in rows (host checks: a reorder in flight) */
    float rowAt(int i) { return i < from.length && from[i] >= 0 ? i + (fromPos[i] - i) * (1f - reorder.value) : i; }
    private int newCount;
    private float rowsT = 10f;		// seconds since the rows changed (the new ones' stagger)
    /** reorders and the container's height: as fast as the spatial default, critically damped (rows never cross) */
    static final float[] SETTLE = { 1f, Tokens.SPATIAL_DEFAULT[1] };
    static final float ROW_STAGGER = 0.035f;
    private final Spring reorder = new Spring(1, SETTLE).precision(0.0005f), boxB = new Spring(0, SETTLE), thumbIn = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private boolean boxPlaced;
    /** where each row was drawn when the rows changed, in rows (a reorder in flight goes on from there, no jump) */
    private float[] fromPos = new float[0];
    // (the reorder before this one, read while from/fromPos are written again)
    private int[] fromWas = new int[0];
    private float[] fromPosWas = new float[0];
    // a row that stays but says something else ("Open" to "Connecting", the erase asked): its words before (swapLabel,
    // swapValue) and what was at its end (swapTrail: TRAIL_*) fade through to the new on the swap spring; a switch's
    // thumb slides across on it
    private final Spring swap = new Spring(1, Tokens.EFFECTS_DEFAULT);
    private String[] swapLabel = new String[0], swapValue = new String[0], prevLabel = new String[0], prevValue = new String[0];
    private int[] trail = new int[0], swapTrail = new int[0], prevTrail = new int[0];
    private boolean[] swapping = new boolean[0];
    static final int TRAIL_NONE = 0, TRAIL_BUSY = 1, TRAIL_FAILED = 2, TRAIL_OFF = 3, TRAIL_ON = 4, TRAIL_TICK = 5, TRAIL_CHEVRON = 6;
    /** the focus pill's tone: 0 the primary container, 1 the error container (on the erase row), on an effects spring */
    private final Spring danger = new Spring(0, Tokens.EFFECTS_DEFAULT);
    /** the foot: A's disc lit (1) or grey, B's word Cancel (1) or Back */
    private final Spring aTone = new Spring(1, Tokens.EFFECTS_DEFAULT), cancelT = new Spring(0, Tokens.EFFECTS_DEFAULT);

    /** the rows' container from clear to solid: a list that goes on past its box fades out at that edge */
    private final android.graphics.Paint edge;
    static final float EDGE = 32;

    // touch
    private float downX, downY, downScroll;
    private boolean dragging, downInList;
    // the hit boxes of the foot's two buttons (px), set while drawing
    private float skipL, skipR, backL, backR;

    public FirstRunView(Context c, Tokens t, float density, FirstRun model) {
        super(c);
        d = new Draw(t, density, 1f);
        m = model;
        edge = Draw.gradient(0, 1, new int[] { Draw.withAlpha(t.surfaceContainerLow, 0f), t.surfaceContainerLow }, new float[] { 0f, 1f });
        for (int i = 0; i < dot.length; i++) dot[i] = new Spring(i == m.page() ? 1 : 0, Tokens.SPATIAL_DEFAULT);
        shapeT.snap(shapeAt(m.page()));
        enter.to(1);
        setFocusable(true);
        setFocusableInTouchMode(true);
        sync();
    }

    /** the model changed (the activity's reports): the text is laid out again and a frame drawn */
    public void changed() { sync(); dirty = true; invalidate(); }

    /** the loading shapes' clock at which a page's shape has settled (one shape per page) */
    private static float shapeAt(int page) { return (page + 0.999f) * Tokens.MORPH_MS / 1000f; }

    // ---- layout (px) ------------------------------------------------------------------------------------------------
    private float listL() { return (MARGIN + LEFT_W + 32) * d.dp; }
    private float listR() { return getWidth() - MARGIN * d.dp; }
    private float listT() { return MARGIN * d.dp; }
    private float listB() { return getHeight() - (FOOT + 16) * d.dp; }
    private float rowPitch() { return (ROW_H + ROW_GAP) * d.dp; }
    private float content() { return m.rows() * rowPitch() - ROW_GAP * d.dp + 2 * PAD * d.dp; }
    private float maxScroll() { return Math.max(0, content() - (listB() - listT())); }
    /** how many rows a screenful is (L1/R1) */
    int screenful() { return Math.max(1, (int) ((listB() - listT() - 2 * PAD * d.dp) / rowPitch()) - 1); }

    /** the text of the page as it is now: cut and wrapped once per change, and the springs' targets */
    private void sync() {
        if (getWidth() == 0) return;
        boolean pageChanged = seenPage != m.page();
        if (seen == m.version && !pageChanged) { aim(false); dangerTo(); return; }
        seen = m.version;
        if (pageChanged && seenPage >= 0) {
            // (the page going back to is the one still going: it comes in from how it is drawn, not from nothing)
            float g = oldWords ? out.value * oldFrom : 0f;
            boolean back = oldWords && oldPage == m.page() && g > 0.004f;
            backFrom = back ? g : 0f;
            backOff = back ? oldOff - oldDir * (1f - out.value) : 0f;
            keepOld();
        }
        int n = m.rows();
        // each row by what it is: where it was before, or new
        String[] nk = new String[n];
        // (a row is what it is for: its id and argument (the network, the zone), not its words, which may change in place)
        for (int i = 0; i < n; i++) {
            FirstRun.Row r = m.row(i);
            String k = r.id + "\u0000" + (r.arg != null ? r.arg : "");
            for (int j = 0; j < i; j++) if (k.equals(nk[j])) { k = k + "\u0000" + i; break; }
            nk[i] = k;
        }
        if (from.length < n) {
            // (grown keeping what is there: a reorder in flight reads where its rows were coming from)
            int had = from.length;
            from = java.util.Arrays.copyOf(from, n + 8); fromPos = java.util.Arrays.copyOf(fromPos, n + 8); newAt = new int[n + 8];
            for (int i = had; i < from.length; i++) from[i] = -1;
        }
        // the same rows as before (the focus moved, a value changed): they go on as they were moving
        boolean same = !pageChanged && seenPage >= 0 && java.util.Arrays.equals(nk, keys);
        if (same && pillRides && m.focus() != focusShown) {
            // the focus moved off the row it rode: the pill goes on from where it is drawn
            int of = focusShown;
            // (from where it is drawn, keeping its speed: Spring.to keeps the velocity; value moved, target unchanged)
            if (of >= 0 && of < from.length && from[of] >= 0) focusY.value += (fromPos[of] - of) * rowPitch() * (1f - reorder.value);
            pillRides = false;
        }
        if (!same && !pageChanged && seenPage >= 0) {
            newCount = 0;
            boolean moved = false;
            float r0 = 1f - reorder.value, rv = reorder.velocity;
            if (fromWas.length < from.length) { fromWas = new int[from.length]; fromPosWas = new float[from.length]; }
            System.arraycopy(from, 0, fromWas, 0, from.length);
            System.arraycopy(fromPos, 0, fromPosWas, 0, from.length);
            float num = 0f, den = 0f;
            for (int i = 0; i < n; i++) {
                int was = -1;
                for (int j = 0; j < keys.length && was < 0; j++) if (nk[i].equals(keys[j])) was = j;
                // (where it is drawn now: a reorder still in flight goes on from there, not from its row's old index)
                boolean flying = was >= 0 && was < fromWas.length && fromWas[was] >= 0;
                float pos = flying ? was + (fromPosWas[was] - was) * r0 : was;
                // (and at the speed it is drawn moving: the new reorder starts with the speed that fits them best)
                float speed = flying ? (was - fromPosWas[was]) * rv : 0f;
                num += speed * (i - pos);
                den += (i - pos) * (i - pos);
                from[i] = was;
                fromPos[i] = pos;
                if (was < 0) newAt[i] = newCount++;
                moved |= was != i || Math.abs(pos - i) > 0.001f;
            }
            keepGone(nk);
            if (moved) { reorder.snap(0); reorder.velocity = den > 1e-6f ? Math.max(0f, num / den) : 0f; reorder.to(1); }
            // the focused row moved with the focus on it (the network joined goes first): the pill rides on it
            int nf = m.focus();
            pillRides = moved && nf >= 0 && from[nf] >= 0 && from[nf] != nf && from[nf] == focusShown;
            if (newCount > 0) rowsT = 0f;
        } else if (!same) {
            newCount = 0;
            for (int i = 0; i < n; i++) { from[i] = i; fromPos[i] = i; }
        }
        // what each row said and showed at its end before (a row that stays and changes them fades through)
        int had = Math.min(rowsShown, label.length);
        if (prevLabel.length < had) { prevLabel = new String[had + 8]; prevValue = new String[had + 8]; prevTrail = new int[had + 8]; }
        for (int i = 0; i < had; i++) { prevLabel[i] = label[i]; prevValue[i] = value[i]; prevTrail[i] = trail[i]; }
        keys = nk;
        if (label.length < n) {
            label = new String[n + 8]; value = new String[n + 8]; levels = new int[n + 8]; trail = new int[n + 8];
            swapLabel = new String[n + 8]; swapValue = new String[n + 8]; swapTrail = new int[n + 8]; swapping = new boolean[n + 8];
        }
        rowsShown = n;
        focusShown = m.focus();
        dangerShown = focusShown >= 0 && m.row(focusShown).kind == FirstRun.DANGER;
        float w = listR() - listL() - 2 * PAD * d.dp - 2 * 20 * d.dp;
        for (int i = 0; i < n; i++) {
            FirstRun.Row r = m.row(i);
            d.text.setTypeface(d.medium);
            d.text.setTextSize(Tokens.LABEL_LARGE * d.sp);
            value[i] = d.cut(r.value, w * 0.45f);
            float vw = value[i].isEmpty() ? 0 : d.text.measureText(value[i]) + 16 * d.dp;
            d.text.setTextSize(Tokens.TITLE_MEDIUM * d.sp);
            label[i] = d.cut(r.label, w - vw - 56 * d.dp - (r.level >= 0 ? 36 * d.dp : 0));
            levels[i] = r.level;
            trail[i] = trailOf(r);
        }
        // the rows that stay and say or show something else: a fade through on the swap spring (a page change: none)
        boolean anySwap = false;
        for (int i = 0; i < n; i++) {
            int j = pageChanged || seenPage < 0 ? -1 : same ? i : i < from.length ? from[i] : -1;
            boolean sw = j >= 0 && j < had && (!label[i].equals(prevLabel[j]) || !value[i].equals(prevValue[j]) || trail[i] != prevTrail[j]);
            if (sw) {
                // (a swap still in flight on this row: it goes on from the words shown most)
                boolean wasSwapping = swap.value < 1f && j < swapping.length && swapping[j];
                swapLabel[i] = wasSwapping && swap.value < 0.5f ? swapLabel[j] : prevLabel[j];
                swapValue[i] = wasSwapping && swap.value < 0.5f ? swapValue[j] : prevValue[j];
                swapTrail[i] = wasSwapping && swap.value < 0.5f ? swapTrail[j] : prevTrail[j];
            }
            anySwap |= sw;
        }
        if (anySwap) {
            for (int i = 0; i < n; i++) {
                int j = pageChanged ? -1 : same ? i : i < from.length ? from[i] : -1;
                swapping[i] = j >= 0 && j < had && (!label[i].equals(prevLabel[j]) || !value[i].equals(prevValue[j]) || trail[i] != prevTrail[j]);
            }
            swap.snap(0);
            swap.to(1);
        } else if (pageChanged || n != had) {
            for (int i = 0; i < n; i++) swapping[i] = false;
            swap.snap(1);
        }
        wrap(m.body(), LEFT_W * d.dp);
        skip = m.skipLabel();
        skipW = d.width(skip, Tokens.LABEL_LARGE, d.medium);
        step = m.page() < FirstRun.DONE ? "Step " + (m.page() + 1) + " of " + FirstRun.DONE : "Done";
        if (pageChanged) {
            boolean first = seenPage < 0;
            seenPage = m.page();
            for (int i = 0; i < dot.length; i++) dot[i].to(i == seenPage ? 1 : 0);
            shapeT.to(shapeAt(seenPage));
            if (!first) {
                slide.snap(backFrom > 0f ? backOff : m.direction);
                slide.to(0);
                in.snap(backFrom);
            }
            in.to(1);
            aim(true);
            pillRides = false;
            danger.snap(dangerShown ? 1 : 0);
        } else {
            aim(false);
            if (pillRides) focusY.snap(focusY.target);
        }
        skipTone.to(m.done() || m.page() == FirstRun.DONE ? 1 : 0);
        dangerTo();
        // the container holds its rows (no empty box under one row), its height on a spring
        float box = Math.min(listB(), listT() + content());
        if (!boxPlaced) { boxB.snap(box); boxPlaced = true; } else boxB.to(box);
        thumbIn.to(maxScroll() > 0 ? 1 : 0);
    }

    /** the tones go to the focused row's: the pill's (the error container on the erase row), the foot's A and B */
    private void dangerTo() {
        int f = m.focus();
        FirstRun.Row r = f >= 0 && f < m.rows() ? m.row(f) : null;
        danger.to(r != null && r.kind == FirstRun.DANGER ? 1 : 0);
        aTone.to(r != null && r.enabled && !r.busy ? 1 : 0);
        cancelT.to(m.asking() ? 1 : 0);
    }

    /** the rows that went from the page (their names as they were), kept to be drawn fading where they were */
    private void keepGone(String[] nk) {
        int n = Math.min(label.length, rowsShown);
        boolean any = false;
        if (oldGoing.length < n) oldGoing = new boolean[n + 8];
        for (int j = 0; j < n; j++) {
            boolean stays = false;
            for (int i = 0; i < nk.length && !stays; i++) stays = j < keys.length && nk[i].equals(keys[j]);
            oldGoing[j] = !stays;
            any |= !stays;
        }
        if (!any) return;
        if (oldLabel.length < n) { oldLabel = new String[n + 8]; oldValue = new String[n + 8]; oldLevel = new int[n + 8]; }
        for (int i = 0; i < n; i++) { oldLabel[i] = label[i]; oldValue[i] = value[i]; oldLevel[i] = levels[i]; }
        oldRows = n;
        oldFocus = -1;
        oldWords = false;
        oldScroll = scroll.value;
        oldDir = 0;
        oldFrom = 1f;
        oldOff = 0f;
        out.snap(1);
        out.to(0);
    }

    /** the page shown until now, kept to be drawn going (before its text is made again for the new page) */
    private void keepOld() {
        // (how it is drawn now: its fade in, held back while the one before it still goes)
        oldFrom = Math.min(1f, in.value * through(oldWords ? out.value * oldFrom : 0f));
        oldOff = slide.value;
        oldPage = seenPage;
        oldWords = true;
        if (oldGoing.length < rowsShown) oldGoing = new boolean[rowsShown + 8];
        for (int i = 0; i < rowsShown; i++) oldGoing[i] = true;
        oldStep = step;
        oldTitle = FirstRun.TITLES[seenPage];
        oldLines = bodyLines;
        System.arraycopy(body, 0, oldBody, 0, MAX_LINES);
        int n = Math.min(label.length, rowsShown);
        if (oldLabel.length < n) { oldLabel = new String[n + 8]; oldValue = new String[n + 8]; oldLevel = new int[n + 8]; }
        for (int i = 0; i < n; i++) { oldLabel[i] = label[i]; oldValue[i] = value[i]; oldLevel[i] = levels[i]; }
        oldRows = n;
        oldFocus = focusShown;
        oldDanger = dangerShown;
        oldScroll = scroll.value;
        oldFocusY = focusY.value;
        oldDir = m.direction;
        out.snap(1);
        out.to(0);
    }

    /** the focus pill and the scroll go to the focused row; jump: without moving there (a new page) */
    private void aim(boolean jump) {
        int f = Math.max(0, m.focus());
        float y = PAD * d.dp + f * rowPitch();
        float view = listB() - listT(), s = scroll.target;
        float lead = rowPitch();        // (a row beyond the focus stays in view, so the list reads as longer)
        if (y - lead < s) s = y - lead;
        if (y + ROW_H * d.dp + lead > s + view) s = y + ROW_H * d.dp + lead - view;
        s = Math.max(0, Math.min(maxScroll(), s));
        if (jump) { focusY.snap(y); scroll.snap(s); } else { focusY.to(y); scroll.to(s); }
    }

    private void wrap(String s, float width) {
        d.text.setTypeface(d.regular);
        d.text.setTextSize(Tokens.BODY_LARGE * d.sp);
        bodyLines = 0;
        String rest = s;
        while (!rest.isEmpty() && bodyLines < MAX_LINES) {
            if (d.text.measureText(rest) <= width) { body[bodyLines++] = rest; break; }
            int n = Math.max(1, d.text.breakText(rest, true, width, null));
            int space = rest.lastIndexOf(' ', n);
            int at = space > 0 ? space : n;
            boolean last = bodyLines == MAX_LINES - 1;
            body[bodyLines++] = last ? d.cut(rest, width) : rest.substring(0, at).trim();
            rest = rest.substring(at).trim();
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        seen = -1;
        sync();
        aim(true);
    }

    // ---- input -------------------------------------------------------------------------------------------------------
    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        boolean took = true;
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP: m.move(-1); break;
            case KeyEvent.KEYCODE_DPAD_DOWN: m.move(1); break;
            case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_L2: case KeyEvent.KEYCODE_PAGE_UP: m.move(-screenful()); break;
            case KeyEvent.KEYCODE_BUTTON_R1: case KeyEvent.KEYCODE_BUTTON_R2: case KeyEvent.KEYCODE_PAGE_DOWN: m.move(screenful()); break;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_DPAD_CENTER: case KeyEvent.KEYCODE_ENTER:
                if (e.getRepeatCount() == 0 && m.press()) squeeze();
                break;
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK: case KeyEvent.KEYCODE_ESCAPE:
                if (e.getRepeatCount() == 0) m.back();
                break;
            case KeyEvent.KEYCODE_BUTTON_Y:
                if (e.getRepeatCount() == 0) m.skip();
                break;
            default: took = false;
        }
        if (took) changed();
        return took;
    }

    /** Skip from a key the view does not know by its code (Start: the activity's) */
    public void skip() { m.skip(); changed(); }

    /** the pill squeezes in and springs back out (both on the spring: never a step to the squeezed size) */
    private void squeeze() { press.to(1); }
    /** how far a row's words have gone over to the new (1: no swap on; the checks ask), the pill's error tone */
    float swapShown() { return swap.value; }
    float dangerShown() { return danger.value; }
    /** how far the pill is squeezed now (0..1; the checks ask) */
    float pressShown() { return press.value; }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = x; downY = y; downScroll = scroll.target; dragging = false;
                downInList = x >= listL() && x <= listR() && y >= listT() && y <= listB();
                return true;
            case MotionEvent.ACTION_MOVE:
                if (!downInList) return true;
                if (!dragging && Math.abs(y - downY) > 12 * d.dp) dragging = true;
                if (dragging) {
                    scroll.snap(Math.max(0, Math.min(maxScroll(), downScroll - (y - downY))));
                    invalidate();
                }
                return true;
            case MotionEvent.ACTION_UP:
                if (dragging) { dragging = false; return true; }
                if (Math.abs(x - downX) > 16 * d.dp || Math.abs(y - downY) > 16 * d.dp) return true;
                if (downInList) {
                    float in = y - listT() + scroll.value - PAD * d.dp;
                    int i = (int) Math.floor(in / rowPitch());
                    if (in >= 0 && i < m.rows() && in - i * rowPitch() <= ROW_H * d.dp && m.tap(i)) squeeze();
                } else if (y >= getHeight() - FOOT * d.dp) {
                    if (x >= skipL && x <= skipR) m.skip();
                    else if (x >= backL && x <= backR) m.back();
                }
                changed();
                return true;
            default:
                return false;
        }
    }

    // ---- drawing -----------------------------------------------------------------------------------------------------
    @Override
    protected void onDraw(Canvas c) {
        dirty = false;
        long now = SystemClock.elapsedRealtimeNanos();
        float dt = lastFrame == 0 ? 0 : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = focusY.step(dt) | scroll.step(dt) | slide.step(dt) | in.step(dt) | press.step(dt) | enter.step(dt)
            | shapeT.step(dt) | skipTone.step(dt) | out.step(dt) | reorder.step(dt) | boxB.step(dt) | thumbIn.step(dt)
            | swap.step(dt) | danger.step(dt) | aTone.step(dt) | cancelT.step(dt);
        if (press.target == 1 && press.value >= 0.8f) { press.to(0); moving = true; }	// (the squeeze's bottom: it springs back out)
        if (newCount > 0 && rowsT < newCount * ROW_STAGGER + 0.5f) {
            rowsT += dt / Math.max(0.01f, Spring.durationScale <= 0 ? 1f : Spring.durationScale);
            if (Spring.durationScale <= 0) rowsT = 10f;
            moving = true;
        }
        for (int i = 0; i < dot.length; i++) moving |= dot[i].step(dt);
        Tokens t = d.t;
        float dp = d.dp, w = getWidth(), h = getHeight();
        float e = enter.value;

        // the ground: black at first (the launcher fades under it), then the surface
        c.drawColor(Draw.mix(0xFF000000, t.surface, e));
        d.fade = e;

        // the shape: one per page, morphing on (Material's loading shapes, held still at each page's)
        // (whole above the foot: its lobes never reach the hints or the screen's edge)
        float sx = (MARGIN + 200) * dp, sy = h - (FOOT + 24 + SHAPE_R) * dp;
        d.loading(c, shapeT.value, sx, sy, SHAPE_R * dp, Draw.mix(t.surface, t.primaryContainer, 0.55f));

        // the mark and the name
        d.mark(c, (MARGIN + 16) * dp, (MARGIN + 16) * dp, 16 * dp);
        d.label(c, "HypnOS", (MARGIN + 44) * dp, (MARGIN + 23) * dp, Tokens.TITLE_LARGE, d.medium, t.onSurface);

        // the page going: its words fade out fast, sliding away the other way; the new one's come in as they go (a fade
        // through: the new page waits for the old to be mostly gone, so text never sits over text at like strength)
        float gone = out.value, g = gone * oldFrom, come = in.value * through(oldWords ? g : 0f);
        if (g > 0.004f && oldWords) {
            float o = (oldOff - oldDir * (1f - gone)) * 40 * dp;
            d.fade = e * g;
            float ty = 168 * dp;
            d.label(c, oldStep, MARGIN * dp + o, ty, Tokens.LABEL_LARGE, d.medium, t.primary);
            d.label(c, oldTitle, MARGIN * dp + o, ty + 52 * dp, Tokens.DISPLAY_SMALL, d.medium, t.onSurface);
            for (int i = 0; i < oldLines; i++)
                d.label(c, oldBody[i], MARGIN * dp + o, ty + 92 * dp + i * 24 * dp, Tokens.BODY_LARGE, d.regular, t.onSurfaceVariant);
        }
        // the page's words slide in with the page
        float off = slide.value * 40 * dp;
        d.fade = e * come;
        float ty = 168 * dp;
        d.label(c, step, MARGIN * dp + off, ty, Tokens.LABEL_LARGE, d.medium, t.primary);
        d.label(c, m.title(), MARGIN * dp + off, ty + 52 * dp, Tokens.DISPLAY_SMALL, d.medium, t.onSurface);
        for (int i = 0; i < bodyLines; i++)
            d.label(c, body[i], MARGIN * dp + off, ty + 92 * dp + i * 24 * dp, Tokens.BODY_LARGE, d.regular, t.onSurfaceVariant);
        d.fade = e;

        // the steps: a pill for the page, dots for the others (four: "You're set" is not a step, all four done there)
        float dx = MARGIN * dp, dy = ty + 92 * dp + MAX_LINES * 24 * dp;
        for (int i = 0; i < FirstRun.DONE; i++) {
            float dw = (8 + 24 * dot[i].value) * dp;
            d.round(c, dx, dy, dx + Math.max(8 * dp, dw), dy + 8 * dp, Tokens.PILL,
                Draw.mix(i < m.page() ? t.primary : t.outlineVariant, t.primary, Math.max(0, Math.min(1, dot[i].value))));
            dx += Math.max(8 * dp, dw) + 8 * dp;
        }

        // the rows
        float l = listL(), r = listR(), top = listT(), bottom = Math.max(top + 2 * Tokens.CONTAINER * dp, boxB.value);
        d.round(c, l, top, r, bottom, Tokens.CONTAINER * dp, t.surfaceContainerLow);
        int save = c.save();
        // (a list longer than its box: its rows end at the box's padding, where they fade out; not in its corners)
        boolean longer = maxScroll() > 0;
        c.clipRect(l, longer ? top + PAD * dp : top, r, longer ? bottom - PAD * dp : bottom);
        if (g > 0.004f && oldRows > 0) {
            // the rows going: as they were (their focus pill, names and values), fading and sliding away
            float ob = top - oldScroll + (oldOff - oldDir * (1f - gone)) * 40 * dp * 0.6f;
            d.fade = e * g;
            if (oldFocus >= 0 && oldWords)
                d.round(c, l + PAD * dp, ob + oldFocusY, r - PAD * dp, ob + oldFocusY + ROW_H * dp, Tokens.CORNER_LARGE_INCREASED * dp,
                    oldDanger ? dangerFill(t) : t.primaryContainer);
            for (int i = 0; i < oldRows; i++) {
                if (!oldGoing[i]) continue;
                float ry = ob + PAD * dp + i * rowPitch();
                if (ry > bottom || ry + ROW_H * dp < top) continue;
                boolean foc = i == oldFocus;
                float cy = ry + ROW_H * dp / 2, x = l + PAD * dp + 20 * dp, rx = r - PAD * dp - 20 * dp;
                int fi = oldDanger ? ON_ERROR_CONTAINER : t.onPrimaryContainer;
                int ink = foc ? fi : t.onSurface, soft = foc ? fi : t.onSurfaceVariant;
                if (oldLevel[i] >= 0) { d.wifi(c, x + 11 * dp, cy + 9 * dp, 22 * dp, Math.min(3, oldLevel[i]), ink); x += 36 * dp; }
                d.label(c, oldLabel[i], x, cy + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, ink);
                if (!oldValue[i].isEmpty())
                    d.label(c, oldValue[i], rx - 36 * dp - d.width(oldValue[i], Tokens.LABEL_LARGE, d.medium), cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, soft);
            }
        }
        float base = top - scroll.value + off * 0.6f;
        d.fade = e * come;
        int f = m.focus();
        int n = m.rows();
        boolean busy = false;
        // where the pill is (the rows' ink follows it)
        if (f >= 0) {
            float py = base + focusY.value;
            if (pillRides && f < from.length && from[f] >= 0) py += (fromPos[f] - f) * rowPitch() * (1f - reorder.value);
            pillDrawnY = py;
        }
        // the other rows first, then the pill and its row over them: a row moving past others (the network joined going
        // first) passes over them, its pill hiding what it passes, never text through text
        for (int k = 0; k <= n; k++) {
            int i = k < n ? (k < f || f < 0 ? k : k + 1) : f;
            if (i >= n || i < 0) continue;
            if (i == f) {
                float sq = press.value * (1 - Tokens.PRESS_SCALE) * (r - l) / 2;
                float fy = pillDrawnY;
                d.fade = e * come;
                d.round(c, l + PAD * dp + sq, fy + sq * 0.2f, r - PAD * dp - sq, fy + ROW_H * dp - sq * 0.2f, Tokens.CORNER_LARGE_INCREASED * dp,
                    Draw.mix(t.primaryContainer, dangerFill(t), danger.value));
            }
            float ry = base + PAD * dp + i * rowPitch(), rowA = 1f;
            // a row that moved (one joined goes first): from where it was drawn; a new one: in, one after another
            if (i < from.length && from[i] >= 0) ry += (fromPos[i] - i) * rowPitch() * (1f - reorder.value);
            else if (i < from.length) {
                rowA = Spring.at(rowsT - newAt[i] * ROW_STAGGER, Tokens.EFFECTS_DEFAULT);
                ry += (1f - rowA) * 12 * dp;
            }
            if (i == f) rowDrawnY = ry;
            if (ry > bottom || ry + ROW_H * dp < top || rowA <= 0.004f) continue;
            float a = e * come * rowA;
            d.fade = a;
            FirstRun.Row row = m.row(i);
            // the ink follows the pill: a row's words take the pill's ink as much as the pill covers the row (the pill
            // gliding from one row to the next carries its ink along, never a colour switched ahead of it)
            float cover = f < 0 ? 0f : Math.max(0f, Math.min(1f, 1f - Math.abs(pillDrawnY - ry) / rowPitch()));
            boolean danger = row.kind == FirstRun.DANGER;
            int focInk = Draw.mix(t.onPrimaryContainer, ON_ERROR_CONTAINER, this.danger.value);
            int ink = !row.enabled ? Draw.withAlpha(t.onSurface, 0.38f) : Draw.mix(danger ? t.error : t.onSurface, focInk, cover);
            int soft = !row.enabled ? Draw.withAlpha(t.onSurface, 0.38f) : Draw.mix(row.failed ? t.error : t.onSurfaceVariant, focInk, cover);
            float cy = ry + ROW_H * dp / 2, x = l + PAD * dp + 20 * dp, rx = r - PAD * dp - 20 * dp;
            if (row.level >= 0) {
                d.wifi(c, x + 11 * dp, cy + 9 * dp, 22 * dp, Math.min(3, row.level), ink);
                x += 36 * dp;
            }
            // what it said before and what it says now: a fade through (the old out first, the new in after it)
            boolean sw = i < swapping.length && swapping[i] && swap.value < 1f;
            float p = swap.value, outA = sw ? Math.max(0f, 1f - p / SWAP_OUT) : 0f, inA = sw ? Math.max(0f, Math.min(1f, (p - SWAP_IN) / (1f - SWAP_IN))) : 1f;
            boolean labelSw = sw && !label[i].equals(swapLabel[i]), valueSw = sw && !value[i].equals(swapValue[i]);
            boolean thumb = sw && (trail[i] == TRAIL_ON || trail[i] == TRAIL_OFF) && (swapTrail[i] == TRAIL_ON || swapTrail[i] == TRAIL_OFF);
            boolean trailSw = sw && !thumb && trail[i] != swapTrail[i];
            if (labelSw && outA > 0.004f) { d.fade = a * outA; d.label(c, swapLabel[i], x, cy + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, ink); }
            d.fade = a * (labelSw ? inA : 1f);
            d.label(c, label[i], x, cy + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, ink);
            float vx = rx;
            if (trailSw && outA > 0.004f) {
                d.fade = a * outA;
                float ox = rx - trailW(swapTrail[i]);
                trail(c, swapTrail[i], 1f, rx, cy, ink, soft, cover);
                if (valueSw) {
                    d.label(c, swapValue[i], ox - d.width(swapValue[i], Tokens.LABEL_LARGE, d.medium), cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, soft);
                }
            }
            d.fade = a * (trailSw ? inA : 1f);
            if (trail[i] == TRAIL_BUSY) busy = true;
            trail(c, trail[i], thumb ? (trail[i] == TRAIL_ON ? p : 1f - p) : trail[i] == TRAIL_ON ? 1f : 0f, rx, cy, ink, soft, cover);
            vx = rx - trailW(trail[i]);
            if (valueSw && !trailSw && outA > 0.004f) {
                d.fade = a * outA;
                d.label(c, swapValue[i], vx - d.width(swapValue[i], Tokens.LABEL_LARGE, d.medium), cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, soft);
            }
            d.fade = a * (valueSw ? inA : 1f);
            if (!value[i].isEmpty())
                d.label(c, value[i], vx - d.width(value[i], Tokens.LABEL_LARGE, d.medium), cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, soft);
        }
        d.fade = e;
        if (longer) {
            // (each edge as strong as there is list beyond it, up to EDGE dp: none at the list's own ends)
            float max = maxScroll(), fl = l + PAD * dp, fr = r - PAD * dp, fh = EDGE * dp;
            float below = Math.max(0f, Math.min(1f, (max - scroll.value) / fh)), above = Math.max(0f, Math.min(1f, scroll.value / fh));
            if (below > 0.004f) { edge.setAlpha(Math.round(255 * e * below)); d.unit(c, edge, fl, bottom - PAD * dp - fh, fr, bottom - PAD * dp); }
            if (above > 0.004f) { edge.setAlpha(Math.round(255 * e * above)); d.unit(c, edge, fl, top + PAD * dp + fh, fr, top + PAD * dp); }
        }
        c.restoreToCount(save);
        // more rows than fit: a thumb at the container's right
        float max = maxScroll();
        if (max > 0 && thumbIn.value > 0.004f) {
            // (it comes and goes with the rows that make the list longer than its box)
            d.fade = e * Math.min(1f, thumbIn.value);
            float track = bottom - top - 2 * Tokens.CONTAINER * dp, th = Math.max(24 * dp, track * (bottom - top) / content());
            float y0 = top + Tokens.CONTAINER * dp + (track - th) * Math.max(0, Math.min(1, scroll.value / max));
            d.round(c, r - 8 * dp, y0, r - 4 * dp, y0 + th, Tokens.PILL, t.outlineVariant);
            d.fade = e;
        }

        // the foot: what the pad does, and the Skip button every page has
        float fy = h - FOOT * dp / 2 - 4 * dp, hx = MARGIN * dp;
        hx += d.updown(c, "Choose", hx, fy) + 24 * dp;
        // (A on a row that is working or dimmed does nothing: its disc goes grey; B takes an erase question back)
        // (A's disc goes grey on a row it can't act on, and B's word between Back and Cancel, each on an effects
        // spring: never a colour or a word cut in a frame)
        float aw = d.button(c, "A", hx, fy, 24 * dp, Draw.mix(t.surfaceContainerHighest, t.primary, aTone.value),
            Draw.mix(t.onSurface, t.onPrimary, aTone.value));
        d.label(c, "Select", hx + aw + 8 * dp, fy + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        hx += aw + 8 * dp + d.width("Select", Tokens.LABEL_LARGE, d.medium) + 24 * dp;
        if (m.page() > 0 || m.asking()) {
            backL = hx - 12 * dp;
            float bw = d.button(c, "B", hx, fy, 24 * dp, t.surfaceContainerHighest, t.onSurface), k = cancelT.value;
            float wx = hx + bw + 8 * dp;
            if (k < 0.999f) { d.fade = e * Math.max(0f, 1f - k / SWAP_OUT); d.label(c, "Back", wx, fy + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface); }
            if (k > 0.001f) { d.fade = e * Math.max(0f, Math.min(1f, (k - SWAP_IN) / (1f - SWAP_IN))); d.label(c, "Cancel", wx, fy + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface); }
            d.fade = e;
            hx += bw + 8 * dp + d.width(k > 0.5f ? "Cancel" : "Back", Tokens.LABEL_LARGE, d.medium) + 24 * dp;
            backR = hx - 12 * dp;
        } else backL = backR = -1;
        float bw = skipW + 24 * dp + 8 * dp + 2 * 20 * dp;
        skipR = r;
        skipL = r - bw;
        float tone = skipTone.value;
        d.round(c, skipL, fy - PILL_H * dp / 2, skipR, fy + PILL_H * dp / 2, Tokens.PILL, Draw.mix(t.secondaryContainer, t.primary, tone));
        int on = Draw.mix(t.onSecondaryContainer, t.onPrimary, tone);
        d.button(c, "Y", skipL + 20 * dp, fy, 24 * dp, Draw.withAlpha(on, 0.16f), on);
        d.label(c, skip, skipL + 20 * dp + 24 * dp + 8 * dp, fy + 5 * dp, Tokens.LABEL_LARGE, d.medium, on);
        d.fade = 1f;

        if (busy) time += dt / Math.max(0.01f, Spring.durationScale <= 0 ? 1f : Spring.durationScale);
        if (moving || busy) postInvalidateOnAnimation(); else lastFrame = 0;
    }

    /** a row's swap: the old words are gone by SWAP_OUT of it, the new come from SWAP_IN (a fade through) */
    static final float SWAP_OUT = 0.45f, SWAP_IN = 0.3f;

    /** what is drawn at a row's end */
    private static int trailOf(FirstRun.Row r) {
        if (r.busy) return TRAIL_BUSY;
        if (r.failed) return TRAIL_FAILED;
        if (r.kind == FirstRun.TOGGLE) return r.checked ? TRAIL_ON : TRAIL_OFF;
        if (r.checked) return TRAIL_TICK;
        if (r.kind == FirstRun.ACTION || r.kind == FirstRun.DANGER) return TRAIL_CHEVRON;
        return TRAIL_NONE;
    }

    /** how much room a row's end takes from its right (px, the gap before the value included) */
    private float trailW(int kind) {
        float dp = d.dp;
        switch (kind) {
            case TRAIL_BUSY: case TRAIL_FAILED: case TRAIL_TICK: return 36 * dp;
            case TRAIL_ON: case TRAIL_OFF: return 52 * dp + 12 * dp;
            case TRAIL_CHEVRON: return 24 * dp;
            default: return 0;
        }
    }

    /** a row's end at rx (its right), centred on cy: the busy indicator, the error mark, a switch (on: 0..1), a tick, a chevron */
    private void trail(Canvas c, int kind, float on, float rx, float cy, int ink, int soft, float cover) {
        Tokens t = d.t;
        float dp = d.dp;
        switch (kind) {
            case TRAIL_BUSY:
                d.loading(c, time, rx - 12 * dp, cy, 12 * dp, Draw.mix(t.primary, t.onPrimaryContainer, cover));
                break;
            case TRAIL_FAILED:
                // an error mark: a disc with "!" (the value beside it says what went wrong; A tries again)
                d.fill.setColor(d.f(t.error));
                c.drawCircle(rx - 12 * dp, cy, 12 * dp, d.fill);
                d.line.setStrokeWidth(2.4f * dp);
                d.line.setColor(d.f(t.surface));
                c.drawLine(rx - 12 * dp, cy - 6 * dp, rx - 12 * dp, cy + 1.5f * dp, d.line);
                c.drawLine(rx - 12 * dp, cy + 5 * dp, rx - 12 * dp, cy + 5.4f * dp, d.line);
                break;
            case TRAIL_ON: case TRAIL_OFF: {
                // a switch: the track filling with primary, its outline going, the thumb sliding across and growing
                float tw = 52 * dp, th = 32 * dp;
                d.round(c, rx - tw, cy - th / 2, rx, cy + th / 2, Tokens.PILL, Draw.mix(t.surfaceContainerHighest, t.primary, on));
                if (on < 1f) {
                    float keep = d.fade;
                    d.fade = keep * (1f - on);
                    d.outline(c, rx - tw, cy - th / 2, rx, cy + th / 2, Tokens.PILL, 2 * dp, t.outline);
                    d.fade = keep;
                }
                float rad = (8 + 4 * on) * dp;
                d.fill.setColor(d.f(Draw.mix(t.outline, t.onPrimary, on)));
                c.drawCircle(rx - tw + th / 2 + (tw - th) * on, cy, rad, d.fill);
                break;
            }
            case TRAIL_TICK:
                // a tick in a disc
                d.fill.setColor(d.f(t.primary));
                c.drawCircle(rx - 12 * dp, cy, 12 * dp, d.fill);
                d.line.setStrokeWidth(2.2f * dp);
                d.line.setColor(d.f(t.onPrimary));
                c.drawLine(rx - 17.5f * dp, cy + 0.5f * dp, rx - 13.5f * dp, cy + 4.5f * dp, d.line);
                c.drawLine(rx - 13.5f * dp, cy + 4.5f * dp, rx - 6.5f * dp, cy - 4 * dp, d.line);
                break;
            case TRAIL_CHEVRON:
                // a chevron: the row goes somewhere
                d.line.setStrokeWidth(2 * dp);
                d.line.setColor(d.f(soft));
                c.drawLine(rx - 9 * dp, cy - 6 * dp, rx - 3 * dp, cy, d.line);
                c.drawLine(rx - 3 * dp, cy, rx - 9 * dp, cy + 6 * dp, d.line);
                break;
            default:
        }
    }

    /** how much of a page is drawn now: the one going and the one coming (the checks ask: never near nothing) */
    float pageShown() { float g = oldWords ? out.value * oldFrom : 0f; return g + in.value * through(g); }
    /** how opaque the page coming and the page going are drawn now (the checks ask) */
    float pageIn() { return in.value * through(oldWords ? out.value * oldFrom : 0f); }
    float pageOut() { return oldWords ? out.value * oldFrom : 0f; }
    /** how opaque page p's words are drawn now, whether coming or going */
    float pageOf(int p) { return p == seenPage ? pageIn() : p == oldPage ? pageOut() : 0f; }

    /** how much of the new page may show while the old one is still at g (none above THROUGH, all of it at 0) */
    private static float through(float g) { return Math.max(0f, 1f - g / THROUGH); }
    static final float THROUGH = 0.6f;

    /** nothing moves (the preview's and the tests' question) */
    public boolean settled() { return !dirty && lastFrame == 0; }
}
