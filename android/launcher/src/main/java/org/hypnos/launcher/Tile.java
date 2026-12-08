package org.hypnos.launcher;

import android.graphics.Bitmap;

/**
 * One thing on a screen: a game, an app, a running task. The views draw only these (no model classes), which keeps
 * them renderable on a PC (tests/preview: the same onDraw on Java2D stand-ins).
 */
public final class Tile {
    public String title, subtitle;
    /** a second fact for the hero's chips ("3 h played", "New"); null: none */
    public String meta;
    /** box art, an app's icon or a task's thumbnail; null: a tonal plate with the title */
    public Bitmap image;
    /** 0, 1, 2: which tonal container a plate without art takes (primary, secondary, tertiary) */
    public int tone;
    /** what pressing it does: a Library.Game, an Apps entry, a Switcher task id... (the activity knows) */
    public Object payload;
    /** the average color of the image (stick lights in mode "screen"), 0 until computed */
    public int average;
    /** the title's first letter, upper case (an icon's stand-in until the picture comes) */
    public final String initial;
    /** the title cut to the width it was last drawn at (cached: no measuring or allocation per frame) */
    String cut;
    float cutFor = -1;
    /** the title on two lines (line2 null: it fits on one) at a width, and in the hero at a width and the size it fits */
    String line1, line2, hero;
    float linesFor = -1, heroFor = -1, heroSize;
    /** the dark tone of the picture's color that a card shows around a cover it does not crop (0 until asked for) */
    int around;
    /** a game the player marked as a favourite (a star on its tile, the Favourites tab) */
    public boolean favourite;
    /** a game among the bottom screen's search results (a cover in the grid; A starts it on the top screen) */
    public boolean game;
    /** the hero's second line, for a name too long for one; the system's short code, accent and glyph, from the subtitle (Systems; kind -1 until asked for) */
    String hero2, code;
    int accent, kind = -1;
    /**
     * where it was in its list before the list last changed (a search narrowing the apps, a task closed), -1: it
     * was not there; a view moves it from there to its new place on a spring (BottomView's reflow)
     */
    int was = -1;

    public Tile(String title, String subtitle, Object payload) {
        this.title = title;
        this.subtitle = subtitle;
        this.payload = payload;
        this.tone = title == null ? 0 : (title.hashCode() & 0x7fffffff) % 3;
        this.initial = title == null || title.isEmpty() ? "?" : title.substring(0, 1).toUpperCase(java.util.Locale.ROOT);
    }

    /** the same game, app or task in two lists (each reload makes new tiles): the same title and subtitle */
    static boolean same(Tile a, Tile b) {
        return a == b || (a != null && b != null && a.title != null && a.title.equals(b.title)
                && java.util.Objects.equals(a.subtitle, b.subtitle));
    }
}
