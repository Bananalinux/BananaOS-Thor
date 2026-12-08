package org.hypnos.launcher;

import java.util.Locale;

/**
 * What the views show for a system besides its name: a short code for its badge ("GBA"), one of a few generic glyphs
 * (Draw.sys: our own shapes, no maker's mark) and an accent. All from the system's name as systems.conf has it, so
 * the views need nothing from the library; a system this does not know gets a code made from its name's initials and
 * the home console's glyph. Plain Java, no Android classes. Never called while drawing a frame: the views keep what
 * it returns (in the tile, in the row).
 */
final class Systems {
    /** the glyphs (Draw.sys) */
    static final int HANDHELD = 0, DISC = 1, CUBE = 2, DUAL = 3, CONSOLE = 4, RECENT = 5, APPS = 6, RUNNING = 7, SETTINGS = 8,
            FAVOURITE = 9, ARCADE = 10, COMPUTER = 11, NEW = 12;

    /** the tabs that are no system */
    static final String RECENTS = "Jump back in", FAVOURITES = "Favourites", DOCK = "Dock", ADDED = "Recently added",
            LIBRARY = "Games";	// (the tab where "No games yet" is said)

    /** name (lower case), code, glyph */
    private static final Object[][] KNOWN = {
        { "jump back in", "", RECENT }, { "favourites", "", FAVOURITE }, { "dock", "", APPS }, { "recently added", "", NEW },
        { "games", "", CONSOLE },
        { "nintendo entertainment system", "NES", CONSOLE }, { "super nintendo", "SNES", CONSOLE }, { "nintendo 64", "N64", CONSOLE },
        { "gamecube", "GC", CUBE }, { "wii", "WII", DISC }, { "game boy", "GB", HANDHELD }, { "game boy color", "GBC", HANDHELD },
        { "game boy advance", "GBA", HANDHELD }, { "virtual boy", "VB", HANDHELD }, { "nintendo ds", "NDS", DUAL },
        { "nintendo 3ds", "3DS", DUAL }, { "pokémon mini", "PM", HANDHELD }, { "game & watch", "G&W", HANDHELD },
        { "playstation", "PS", DISC }, { "playstation 2", "PS2", DISC }, { "psp", "PSP", HANDHELD }, { "ps vita", "VITA", HANDHELD },
        { "master system", "SMS", CONSOLE }, { "mega drive", "MD", CONSOLE }, { "mega-cd", "MCD", DISC }, { "32x", "32X", CONSOLE },
        { "saturn", "SAT", DISC }, { "dreamcast", "DC", DISC }, { "game gear", "GG", HANDHELD }, { "atari 2600", "2600", CONSOLE },
        { "atari 5200", "5200", CONSOLE }, { "atari 7800", "7800", CONSOLE }, { "atari lynx", "LYNX", HANDHELD },
        { "atari jaguar", "JAG", CONSOLE }, { "pc engine", "PCE", CONSOLE }, { "pc engine cd", "PCD", DISC }, { "pc-fx", "PCFX", DISC },
        { "neo geo", "NEO", ARCADE }, { "neo geo cd", "NCD", DISC }, { "neo geo pocket color", "NGPC", HANDHELD },
        { "wonderswan color", "WSC", HANDHELD }, { "3do", "3DO", DISC }, { "arcade", "ARC", ARCADE }, { "naomi", "NAO", ARCADE },
        { "atomiswave", "AW", ARCADE }, { "colecovision", "COL", CONSOLE }, { "intellivision", "INTV", CONSOLE },
        { "vectrex", "VEC", ARCADE }, { "odyssey²", "O2", CONSOLE }, { "cd-i", "CDI", DISC }, { "msx", "MSX", COMPUTER },
        { "commodore 64", "C64", COMPUTER }, { "amiga", "AMI", COMPUTER }, { "zx spectrum", "ZX", COMPUTER },
        { "amstrad cpc", "CPC", COMPUTER }, { "x68000", "X68K", COMPUTER }, { "dos", "DOS", COMPUTER }, { "pico-8", "P8", HANDHELD },
        { "scummvm", "SVM", COMPUTER }, { "pc games", "PC", COMPUTER }, { "ports", "PORT", CONSOLE } };

    private static Object[] known(String name) {
        if (name == null) return null;
        String n = name.trim().toLowerCase(Locale.ROOT);
        for (Object[] k : KNOWN) if (k[0].equals(n)) return k;
        return null;
    }

    /** the short code of a system's badge: the known one, or its name's initials (one word: its first letters) */
    static String code(String name) {
        Object[] k = known(name);
        if (k != null) return (String) k[1];
        if (name == null || name.trim().isEmpty()) return "";
        String n = name.trim();
        if (n.length() <= 4) return n.toUpperCase(Locale.ROOT);
        StringBuilder b = new StringBuilder();
        for (String w : n.split("[^\\p{L}\\p{N}]+")) {
            if (w.isEmpty() || b.length() >= 4) continue;
            // (a number is kept whole when it fits: "Super 16" is S16)
            if (Character.isDigit(w.charAt(0)) && b.length() + w.length() <= 4) b.append(w);
            else b.append(w.charAt(0));
        }
        if (b.length() < 2) return n.substring(0, 3).toUpperCase(Locale.ROOT);
        return b.toString().toUpperCase(Locale.ROOT);
    }

    /** the system's glyph: the known one, or one guessed from words in its name; a home console otherwise */
    static int kind(String name) {
        Object[] k = known(name);
        if (k != null) return (Integer) k[2];
        String n = name == null ? "" : name.toLowerCase(Locale.ROOT);
        if (n.contains("dual") || n.endsWith(" ds")) return DUAL;
        if (n.contains("boy") || n.contains("pocket") || n.contains("portable") || n.contains("handheld")) return HANDHELD;
        if (n.contains("cd") || n.contains("disc") || n.contains("station")) return DISC;
        if (n.contains("arcade")) return ARCADE;
        if (n.contains("computer") || n.contains("pc")) return COMPUTER;
        return CONSOLE;
    }

    /** the system's accent, one of Tokens.ACCENTS by its name; 0 (the view's primary) for the tabs that are no system */
    static int accent(String name) {
        Object[] k = known(name);
        if (name == null || (k != null && ((String) k[1]).isEmpty())) return 0;
        return Tokens.ACCENTS[(name.hashCode() & 0x7fffffff) % Tokens.ACCENTS.length];
    }

    private Systems() { }
}
