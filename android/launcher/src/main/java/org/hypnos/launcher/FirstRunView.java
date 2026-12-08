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
    /** the focused row is moving to its new place (reorder) and the focus pill goes with it, not ahead of it */
    private boolean pillRides;
    /** where the focus pill and the focused row were last drawn (px; the checks ask) */
    float pillDrawnY, rowDrawnY;
    private int newCount;
    private float rowsT = 10f;		// seconds since the rows changed (the new ones' stagger)
    /** reorders and the container's height: as fast as the spatial default, critically damped (rows never cross) */
    static final float[] SETTLE = { 1f, Tokens.SPATIAL_DEFAULT[1] };
    static final float ROW_STAGGER = 0.035f;
    private final Spring reorder = new Spring(1, SETTLE), boxB = new Spring(0, SETTLE), thumbIn = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private boolean boxPlaced;

    // touch
    private float downX, downY, downScroll;
    private boolean dragging, downInList;
    // the hit boxes of the foot's two buttons (px), set while drawing
    private float skipL, skipR, backL, backR;

    public FirstRunView(Context c, Tokens t, float density, FirstRun model) {
        super(c);
        d = new Draw(t, density, 1f);
        m = model;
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
        if (seen == m.version && !pageChanged) { aim(false); return; }
        seen = m.version;
        if (pageChanged && seenPage >= 0) keepOld();
        int n = m.rows();
        // each row by what it is: where it was before, or new
        String[] nk = new String[n];
        for (int i = 0; i < n; i++) nk[i] = m.row(i).id + "\u0000" + m.row(i).label;
        if (from.length < n) { from = new int[n + 8]; newAt = new int[n + 8]; }
        // the same rows as before (the focus moved, a value changed): they go on as they were moving
        boolean same = !pageChanged && seenPage >= 0 && java.util.Arrays.equals(nk, keys);
        if (same && pillRides && m.focus() != focusShown) {
            // the focus moved off the row it rode: the pill goes on from where it is drawn
            int of = focusShown;
            if (of >= 0 && of < from.length && from[of] >= 0) focusY.snap(focusY.value + (from[of] - of) * rowPitch() * (1f - reorder.value));
            pillRides = false;
        }
        if (!same && !pageChanged && seenPage >= 0) {
            newCount = 0;
            boolean moved = false;
            for (int i = 0; i < n; i++) {
                from[i] = -1;
                for (int j = 0; j < keys.length && from[i] < 0; j++) if (nk[i].equals(keys[j])) from[i] = j;
                if (from[i] < 0) newAt[i] = newCount++;
                moved |= from[i] != i;
            }
            keepGone(nk);
            if (moved) { reorder.snap(0); reorder.to(1); }
            // the focused row moved with the focus on it (the network joined goes first): the pill rides on it
            int nf = m.focus();
            pillRides = moved && nf >= 0 && from[nf] >= 0 && from[nf] != nf && from[nf] == focusShown;
            if (newCount > 0) rowsT = 0f;
        } else if (!same) {
            newCount = 0;
            for (int i = 0; i < n; i++) from[i] = i;
        }
        keys = nk;
        if (label.length < n) { label = new String[n + 8]; value = new String[n + 8]; levels = new int[n + 8]; }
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
                slide.snap(m.direction);
                slide.to(0);
                in.snap(0);
            }
            in.to(1);
            aim(true);
            pillRides = false;
        } else {
            aim(false);
            if (pillRides) focusY.snap(focusY.target);
        }
        skipTone.to(m.done() || m.page() == FirstRun.DONE ? 1 : 0);
        // the container holds its rows (no empty box under one row), its height on a spring
        float box = Math.min(listB(), listT() + content());
        if (!boxPlaced) { boxB.snap(box); boxPlaced = true; } else boxB.to(box);
        thumbIn.to(maxScroll() > 0 ? 1 : 0);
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
        out.snap(1);
        out.to(0);
    }

    /** the page shown until now, kept to be drawn going (before its text is made again for the new page) */
    private void keepOld() {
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
            | shapeT.step(dt) | skipTone.step(dt) | out.step(dt) | reorder.step(dt) | boxB.step(dt) | thumbIn.step(dt);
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
        float gone = out.value, come = in.value * through(oldWords ? gone : 0f);
        if (gone > 0.004f && oldWords) {
            float o = -oldDir * (1f - gone) * 40 * dp;
            d.fade = e * gone;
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
        c.clipRect(l, top, r, bottom);
        if (gone > 0.004f && oldRows > 0) {
            // the rows going: as they were (their focus pill, names and values), fading and sliding away
            float ob = top - oldScroll - oldDir * (1f - gone) * 40 * dp * 0.6f;
            d.fade = e * gone;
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
        // the other rows first, then the pill and its row over them: a row moving past others (the network joined going
        // first) passes over them, its pill hiding what it passes, never text through text
        for (int k = 0; k <= n; k++) {
            int i = k < n ? (k < f || f < 0 ? k : k + 1) : f;
            if (i >= n || i < 0) continue;
            if (i == f) {
                float sq = press.value * (1 - Tokens.PRESS_SCALE) * (r - l) / 2;
                float fy = base + focusY.value;
                if (pillRides && f < from.length && from[f] >= 0) fy += (from[f] - f) * rowPitch() * (1f - reorder.value);
                d.fade = e * come;
                pillDrawnY = fy;
                d.round(c, l + PAD * dp + sq, fy + sq * 0.2f, r - PAD * dp - sq, fy + ROW_H * dp - sq * 0.2f, Tokens.CORNER_LARGE_INCREASED * dp,
                    m.row(f).kind == FirstRun.DANGER ? dangerFill(t) : t.primaryContainer);
            }
            float ry = base + PAD * dp + i * rowPitch(), rowA = 1f;
            // a row that moved (one joined goes first): from its place before; a new one: in, one after another
            if (i < from.length && from[i] >= 0) ry += (from[i] - i) * rowPitch() * (1f - reorder.value);
            else if (i < from.length) {
                rowA = Spring.at(rowsT - newAt[i] * ROW_STAGGER, Tokens.EFFECTS_DEFAULT);
                ry += (1f - rowA) * 12 * dp;
            }
            if (i == f) rowDrawnY = ry;
            if (ry > bottom || ry + ROW_H * dp < top || rowA <= 0.004f) continue;
            d.fade = e * come * rowA;
            FirstRun.Row row = m.row(i);
            boolean foc = i == f;
            float cy = ry + ROW_H * dp / 2, x = l + PAD * dp + 20 * dp, rx = r - PAD * dp - 20 * dp;
            boolean danger = row.kind == FirstRun.DANGER;
            int ink = !row.enabled ? Draw.withAlpha(t.onSurface, 0.38f) : danger ? (foc ? ON_ERROR_CONTAINER : t.error)
                : foc ? t.onPrimaryContainer : t.onSurface;
            int soft = !row.enabled ? Draw.withAlpha(t.onSurface, 0.38f) : foc ? (danger ? ON_ERROR_CONTAINER : t.onPrimaryContainer)
                : row.failed ? t.error : t.onSurfaceVariant;
            if (row.level >= 0) {
                d.wifi(c, x + 11 * dp, cy + 9 * dp, 22 * dp, Math.min(3, row.level), ink);
                x += 36 * dp;
            }
            d.label(c, label[i], x, cy + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, ink);
            if (row.busy) {
                busy = true;
                d.loading(c, time, rx - 12 * dp, cy, 12 * dp, foc ? t.onPrimaryContainer : t.primary);
                rx -= 36 * dp;
            } else if (row.failed) {
                // an error mark: a disc with "!" (the value beside it says what went wrong; A tries again)
                d.fill.setColor(d.f(t.error));
                c.drawCircle(rx - 12 * dp, cy, 12 * dp, d.fill);
                d.line.setStrokeWidth(2.4f * dp);
                d.line.setColor(d.f(t.surface));
                c.drawLine(rx - 12 * dp, cy - 6 * dp, rx - 12 * dp, cy + 1.5f * dp, d.line);
                c.drawLine(rx - 12 * dp, cy + 5 * dp, rx - 12 * dp, cy + 5.4f * dp, d.line);
                rx -= 36 * dp;
            } else if (row.kind == FirstRun.TOGGLE) {
                // a switch: the track, the thumb at its side
                float tw = 52 * dp, th = 32 * dp;
                d.round(c, rx - tw, cy - th / 2, rx, cy + th / 2, Tokens.PILL, row.checked ? t.primary : t.surfaceContainerHighest);
                if (!row.checked) d.outline(c, rx - tw, cy - th / 2, rx, cy + th / 2, Tokens.PILL, 2 * dp, t.outline);
                float rad = (row.checked ? 12 : 8) * dp;
                d.fill.setColor(d.f(row.checked ? t.onPrimary : t.outline));
                c.drawCircle(row.checked ? rx - th / 2 : rx - tw + th / 2, cy, rad, d.fill);
                rx -= tw + 12 * dp;
            } else if (row.checked) {
                // a tick in a disc
                d.fill.setColor(d.f(t.primary));
                c.drawCircle(rx - 12 * dp, cy, 12 * dp, d.fill);
                d.line.setStrokeWidth(2.2f * dp);
                d.line.setColor(d.f(t.onPrimary));
                c.drawLine(rx - 17.5f * dp, cy + 0.5f * dp, rx - 13.5f * dp, cy + 4.5f * dp, d.line);
                c.drawLine(rx - 13.5f * dp, cy + 4.5f * dp, rx - 6.5f * dp, cy - 4 * dp, d.line);
                rx -= 36 * dp;
            } else if (row.kind == FirstRun.ACTION || row.kind == FirstRun.DANGER) {
                // a chevron: the row goes somewhere
                d.line.setStrokeWidth(2 * dp);
                d.line.setColor(d.f(soft));
                c.drawLine(rx - 9 * dp, cy - 6 * dp, rx - 3 * dp, cy, d.line);
                c.drawLine(rx - 3 * dp, cy, rx - 9 * dp, cy + 6 * dp, d.line);
                rx -= 24 * dp;
            }
            if (!value[i].isEmpty())
                d.label(c, value[i], rx - d.width(value[i], Tokens.LABEL_LARGE, d.medium), cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, soft);
        }
        d.fade = e;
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
        FirstRun.Row fr = f >= 0 ? m.row(f) : null;
        hx += d.hint(c, "A", "Select", hx, fy, fr != null && fr.enabled && !fr.busy) + 24 * dp;
        if (m.page() > 0 || m.asking()) {
            backL = hx - 12 * dp;
            hx += d.hint(c, "B", m.asking() ? "Cancel" : "Back", hx, fy, false) + 24 * dp;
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

    /** how much of a page is drawn now: the one going and the one coming (the checks ask: never near nothing) */
    float pageShown() { float g = oldWords ? out.value : 0f; return g + in.value * through(g); }

    /** how much of the new page may show while the old one is still at g (none above THROUGH, all of it at 0) */
    private static float through(float g) { return Math.max(0f, 1f - g / THROUGH); }
    static final float THROUGH = 0.6f;

    /** nothing moves (the preview's and the tests' question) */
    public boolean settled() { return !dirty && lastFrame == 0; }
}
