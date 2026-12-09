package org.hypnos.thormenu;

/**
 * The button guide (HypnOS settings > Help): what each button does at Home, in a game and in the Thor menu. The words
 * are docs/gaming-lineage/structure.md's section 3.2, "The buttons, everywhere", cut to what fits beside a drawing of
 * the pad; a button with no job in a place has no label there. Pure data: constants made once, drawn by PadArt.
 */
final class Guide {
    private Guide() { }

    /** a label beside the drawing: the control it names, the badge's text, what it does, and a second line or "" */
    static final class Label {
        final int control;
        final String key, title, sub;
        final boolean left;

        Label(int control, String key, String title, String sub, boolean left) {
            this.control = control; this.key = key; this.title = title; this.sub = sub; this.left = left;
        }
    }

    static final String[] TABS = { "At Home", "In a game", "In the Thor menu" };
    /** what isn't on the drawing, said in the chip under each page's tabs */
    static final String[] NOTE = {
        "Power or lid: sleep · Hold Power: the power menu",
        "HypnOS never takes Start or Select in a game",
        "The Thor button opens it over anything, on this screen",
    };

    private static Label l(int control, String key, String title, String sub) { return new Label(control, key, title, sub, true); }
    private static Label r(int control, String key, String title, String sub) { return new Label(control, key, title, sub, false); }

    // (each side from the top of the pad down, so the lines to the controls don't cross)
    static final Label[][] PAGES = {
        { // At Home
            l(PadArt.L2, "L2", "Page back", ""),
            l(PadArt.L1, "L1", "Previous tab", ""),
            l(PadArt.DPAD, "D-pad", "Move", "Up, down: by letter"),
            l(PadArt.LSTICK, "L", "Move", ""),
            l(PadArt.SELECT, "Select", "Other screen", ""),
            l(PadArt.HOME, "Home", "Back to the game", "Hold: the app before"),
            l(PadArt.THOR, "Thor", "Quick menu", "Hold: this screen off"),
            r(PadArt.R2, "R2", "Page forward", ""),
            r(PadArt.R1, "R1", "Next tab", ""),
            r(PadArt.Y, "Y", "Favourite", "Apps: search"),
            r(PadArt.X, "X", "Details", "Pin app · close task"),
            r(PadArt.B, "B", "Back", ""),
            r(PadArt.A, "A", "Play or open", ""),
            r(PadArt.START, "Start", "Options", "Running: close all"),
        },
        { // In a game
            l(PadArt.L2, "L2", "The game's", ""),
            l(PadArt.L1, "L1", "The game's", ""),
            l(PadArt.DPAD, "D-pad", "The game's", ""),
            l(PadArt.LSTICK, "L", "The game's", ""),
            l(PadArt.SELECT, "Select", "The game's", ""),
            l(PadArt.HOME, "Home", "Home", "Again: back to it"),
            l(PadArt.THOR, "Thor", "Quick menu", "Hold: this screen off"),
            r(PadArt.R2, "R2", "The game's", ""),
            r(PadArt.R1, "R1", "The game's", ""),
            r(PadArt.Y, "Y", "The game's", ""),
            r(PadArt.X, "X", "The game's", ""),
            r(PadArt.B, "B", "The game's", ""),
            r(PadArt.A, "A", "The game's", ""),
            r(PadArt.RSTICK, "R", "The game's", ""),
            r(PadArt.START, "Start", "The game's", ""),
        },
        { // In the Thor menu
            l(PadArt.L1, "L1", "Previous tab", ""),
            l(PadArt.DPAD, "D-pad", "Up, down: move", "Left, right: change"),
            l(PadArt.LSTICK, "L", "As the D-pad", ""),
            l(PadArt.HOME, "Home", "Home", "The game stays open"),
            l(PadArt.THOR, "Thor", "Close the menu", ""),
            r(PadArt.R1, "R1", "Next tab", ""),
            r(PadArt.Y, "Y", "Screenshot", ""),
            r(PadArt.X, "X", "Close game", "Asks once"),
            r(PadArt.B, "B", "Back to the game", ""),
            r(PadArt.A, "A", "Select, on or off", ""),
        },
    };
}
