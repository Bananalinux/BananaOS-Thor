package org.hypnos.thormenu;

/**
 * One line of the menu: a slider, a choice, a switch or an action. Plain data the view draws; the text it shows
 * (valueText) is made when the value changes, never while drawing (no allocations per frame). Pure Java: the
 * stepping rules are tested on the host.
 */
public final class Row {
    public static final int SLIDER = 0, CHOICE = 1, TOGGLE = 2, ACTION = 3;

    /** applies the row's new value (called on the worker thread); false: it didn't take */
    public interface Apply { boolean apply(Row r); }

    public final int kind;
    public final String key, label;
    public String[] choices;
    public int index = -1;          // CHOICE
    public float value = -1, step = 0.05f; // SLIDER: 0..1, -1 unknown
    public boolean on;              // TOGGLE
    public boolean enabled = true;
    public String valueText = "", hint = "";
    /** a heading drawn above this row: it opens a group ("Controller", "Display", ...); "" none */
    public String section = "";
    /** one plain line on what the row does, shown at the foot of the menu while it has the focus; "" none */
    public String help = "";
    /** why the row is dimmed (shown at the foot instead of help while !enabled); "" none */
    public String off = "";
    /** off's short form, drawn under the label of the dimmed row (Options.offShort); "" none */
    public String offShort = "";
    /** X closes what this row stands for (an app on the Apps tab): the foot shows X beside A */
    public boolean closable;
    /** X's question on this row ("Press X again"): drawn in place of the value, in the error color; "" none */
    public String asking = "";
    /** the foot line while it asks */
    public String askingHelp = "";

    /** the line at the foot for this row: its question, why it is off (when it is and that is known), else its help */
    public String footLine() { return !asking.isEmpty() ? askingHelp : !enabled && !off.isEmpty() ? off : help; }
    /** the line under the label: why the row is dimmed, short; "" none */
    public String subLine() { return enabled ? "" : offShort; }
    public Apply apply;
    public Object tag;              // (the task of a switcher row)
    /** the question is a prompt, not a warning (the remap flow's "Press the button to change"): primary, not error */
    public boolean prompt;
    /** an action row that only shows a fact (a version, a folder): A does nothing on it and the foot offers nothing */
    public boolean info;
    /** a slider's text: textMin at 0 and textMax at 1, then unit ("12%", "1200 px/s") */
    public int textMin = 0, textMax = 100;
    public String unit = "%";
    /** the pad's controls this row is about (PadArt's bits): lit on the drawing while the row has the focus */
    public int lit;

    // motion (uptime ms, UI thread; -1: none). MenuView springs from these; nothing here is per frame.
    /** a switch flipped by hand at flipAt: its thumb moves and morphs (circle off, the 9-sided cookie on) */
    public long flipAt = -1;
    /** a slider or choice stepped at movedAt, in direction dir; a slider's handle springs on from `from` */
    public long movedAt = -1;
    public int dir;
    public float from;
    /** the handle's speed (values/s) when it was stepped again mid-spring: the new spring starts with it */
    public float fromV;
    /** waiting on its backend since busyAt (a loading indicator once it lasts), done at idleAt */
    public long busyAt = -1, idleAt = -1;
    /** a switch's thumb as drawn when it was last flipped (position, color, shape: 0 off .. 1 on): the next flip
     *  springs on from there, so a switch flipped back mid-motion turns round where it is */
    public float flipQ, flipE, flipM;
    /** the row moved in its list (a row above it came or went) at shiftAt: drawn shiftFrom px off its place, springing
     *  back; bornAt: a row new to a list already shown (it fades in) */
    public long shiftAt = -1, bornAt = -1;
    public float shiftFrom;
    /** (MenuView's, while drawing) the row's place in its list (px) as last drawn */
    public float lastY;
    /** X's question as last drawn (asking, kept while it fades out) and since when it changed */
    public String askShown = "";
    public long askAt = -1;
    public boolean askWas;
    /** the row stands for an app: its icon goes before the label (a placeholder until the icon arrives) */
    public boolean app;
    /** a slider's widest value text (its value column keeps this width: the track never changes length) */
    public String widest = "";

    public boolean busy() { return busyAt >= 0 && idleAt < busyAt; }

    public Row(int kind, String key, String label) {
        this.kind = kind;
        this.key = key;
        this.label = label;
    }

    public static Row slider(String key, String label, float value, float step) {
        Row r = new Row(SLIDER, key, label);
        r.value = value;
        r.step = step;
        r.enabled = value >= 0;
        r.text();
        return r;
    }

    public static Row choice(String key, String label, String[] choices, int index) {
        Row r = new Row(CHOICE, key, label);
        r.choices = choices;
        r.index = index;
        r.enabled = choices.length > 0;
        r.text();
        return r;
    }

    public static Row toggle(String key, String label, Boolean on) {
        Row r = new Row(TOGGLE, key, label);
        r.on = on != null && on;
        r.enabled = on != null;
        r.text();
        return r;
    }

    public static Row action(String key, String label, String valueText) {
        Row r = new Row(ACTION, key, label);
        r.valueText = valueText == null ? "" : valueText;
        return r;
    }

    /** left (-1) or right (+1); returns whether the value changed */
    public boolean nudge(int dir) {
        if (!enabled) return false;
        switch (kind) {
            case SLIDER: {
                float v = value < 0 ? 0.5f : value;
                float n = Math.max(0f, Math.min(1f, Math.round((v + dir * step) / step) * step));
                if (n == value) return false;
                value = n;
                break;
            }
            case CHOICE: {
                int n = Options.step(index, dir, choices.length);
                if (n == index) return false;
                index = n;
                break;
            }
            case TOGGLE:
                on = !on;
                break;
            default:
                return false;
        }
        text();
        return true;
    }

    /** A pressed: a choice moves on, a switch flips, an action runs (the caller runs it); true if the value changed */
    public boolean press() {
        return kind == CHOICE || kind == TOGGLE ? nudge(1) : false;
    }

    /** a slider set by touch: x as 0..1 of its track */
    public boolean setFraction(float f) {
        if (kind != SLIDER || !enabled) return false;
        float n = Math.max(0f, Math.min(1f, Math.round(f / step) * step));
        if (n == value) return false;
        value = n;
        text();
        return true;
    }

    private int widestOf = Integer.MIN_VALUE;

    public void text() {
        switch (kind) {
            case SLIDER:
                valueText = value < 0 ? "—" : Math.round(textMin + Math.max(0f, Math.min(1f, value)) * (textMax - textMin)) + unit;
                if (widestOf != textMin * 31 + textMax + unit.hashCode()) {
                    final String lo = textMin + unit, hi = textMax + unit;
                    widest = hi.length() >= lo.length() ? hi : lo;
                    widestOf = textMin * 31 + textMax + unit.hashCode();
                }
                break;
            case CHOICE: valueText = index >= 0 && index < choices.length ? choices[index] : "—"; break;
            case TOGGLE: valueText = !enabled ? "—" : on ? "On" : "Off"; break;
            default: break;
        }
    }
}
