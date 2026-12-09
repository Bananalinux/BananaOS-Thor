package org.hypnos.launcher;

/**
 * The first run's pages as a state machine (docs/gaming-lineage/firstrun.md): language, Wi-Fi, time zone, games
 * storage, then "You're set". Plain Java, no Android: FirstRunView draws it, FirstRunActivity is its Host (the real
 * settings), tests/java/FirstRunTest drives it on a PC.
 *
 * Rules: every page can be skipped (skip(): the next page, nothing changed); B goes back a page (back(); on the first
 * page it does nothing: there is nowhere to go back to, and the launcher under it is reached by finishing). A on a row
 * does what the row says. Erasing a card asks once more on the row itself and B takes the question back. The last
 * page's rows and skip() all end it: Host.finish() is called exactly once, whatever the path.
 *
 * A page is a list of rows (rows(), row(i)); the list is rebuilt when the page or what the Host reported changes
 * (version goes up), never while drawing.
 */
public final class FirstRun {
    public static final int LANGUAGE = 0, WIFI = 1, TIMEZONE = 2, STORAGE = 3, DONE = 4, PAGES = 5;
    public static final String[] TITLES = { "Language", "Wi-Fi", "Time zone", "Games storage", "You're set" };
    private static final String[] BODY = {
        "Choose the language for menus and apps.",
        "Connect to download emulators and keep the clock right. You can do it later from the Thor menu.",
        "Pick where you are, so the clock and your play times are right.",
        "",
        "HypnOS is ready. Press the Thor button under the bottom screen at any time for the menu.",
    };

    /** a row's kind: what the view draws at its right and what A does */
    public static final int PICK = 0, TOGGLE = 1, ACTION = 2, DANGER = 3, INFO = 4;
    /** the card, as the Host reports it */
    public static final int CARD_NONE = 0, CARD_READY = 1, CARD_PLAIN = 2, CARD_UNREADABLE = 3, CARD_FORMATTING = 4, CARD_CHECKING = 5;
    public static final int MAX_NETWORKS = 12;
    /** an open network not joined this long after A is taken as failed (the system gives no word back for some failures) */
    public static final long JOIN_TIMEOUT_MS = 20_000;

    /** what the pages change, all asynchronous: the Host answers through the setters below */
    public interface Host {
        void setLocale(String tag);
        void localeSettings();
        void setWifi(boolean on);
        /** an open network joined directly */
        void connect(String ssid);
        /** the system's own Wi-Fi panel: networks with a password, hidden and enterprise ones */
        void wifiPanel();
        void setTimeZone(String id);
        /** Settings' date and time screen (where the zones could not be listed) */
        void dateSettings();
        void setAutoTime(boolean on);
        /** the games folder made on the card (roms/) */
        void useCard();
        void formatCard();
        void guide();
        /** the first run is over (finished or skipped to the end): persist it, close the pages */
        void finish();
        /** a page came to the front (what to poll) */
        void page(int page);
    }

    public static final class Row {
        public int kind;
        public String label = "", value = "";
        public boolean checked, enabled = true, busy;
        /** the row's last attempt failed (a network that could not be joined): its value says so, drawn as an error */
        public boolean failed;
        /** Wi-Fi rows: the signal, 0 to 4; -1 none */
        public int level = -1;
        int id;
        String arg;
    }

    private static final int ID_LOCALE = 1, ID_LOCALE_SETTINGS = 2, ID_WIFI = 3, ID_NET = 4, ID_PANEL = 5, ID_ZONE = 6,
        ID_AUTOTIME = 7, ID_USE_CARD = 8, ID_FORMAT = 9, ID_INTERNAL = 10, ID_GUIDE = 11, ID_START = 12, ID_INFO = 13, ID_NEXT = 14, ID_DATE_SETTINGS = 15;

    private final Host host;
    private int page;
    private boolean finished;
    private final int[] focus = new int[PAGES];
    private final boolean[] focusSet = new boolean[PAGES];
    // (each page's focused row by what it is, kept when the page is left: the rows in hand are the last page built's)
    private final int[] focusId = new int[PAGES];
    private final String[] focusArg = new String[PAGES];
    private int builtPage = -1;
    private Row[] rows = new Row[0];
    private int count;
    /** goes up whenever the rows or the page changed: the view lays its text out again */
    public int version;
    /** the direction of the last page change (+1 on, -1 back): the view's slide */
    public int direction = 1;

    // what the Host reported
    private String[] localeTags = new String[0], localeNames = new String[0];
    private String locale = "";
    private boolean wifiKnown, wifiOn;
    private String ssid = "";
    private String[] netSsid = new String[0], netSecurity = new String[0];
    private int[] netLevel = new int[0];
    private String connecting = "", failed = "";
    private long connectingSince = -1;
    private String[] zoneIds = new String[0], zoneLabels = new String[0];
    private String zone = "";
    private boolean autoTime = true, autoTimeKnown;
    private int card = CARD_CHECKING;
    private String cardName = "", cardSize = "", gamesPath = "";
    private boolean confirmErase, canFormat, guide;

    public FirstRun(Host host) { this(host, 0); }

    /** from a saved page (the activity made again) */
    public FirstRun(Host host, int page) {
        this.host = host;
        this.page = Math.max(0, Math.min(DONE, page));
        build();
        host.page(this.page);
    }

    // ---- what is shown --------------------------------------------------------------------------------------------
    public int page() { return page; }
    public boolean finished() { return finished; }
    public String title() { return TITLES[page]; }
    public String body() { return page == STORAGE ? storageBody() : BODY[page]; }
    public int rows() { return count; }
    public Row row(int i) { return rows[i]; }
    public int focus() { return count == 0 ? -1 : Math.min(focus[page], count - 1); }

    /** the page's own thing is done (connected, the games folder there): Skip reads "Next" */
    public boolean done() {
        switch (page) {
            case WIFI: return wifiOn && !ssid.isEmpty();
            case STORAGE: return card == CARD_READY;
            default: return false;
        }
    }

    /** the erase question is asked on its row (B takes it back: the foot says "Cancel") */
    public boolean asking() { return confirmErase; }

    /** the word on the skip button: every page has it */
    public String skipLabel() { return page == DONE ? "Finish" : done() ? "Next" : "Skip"; }

    private String storageBody() {
        switch (card) {
            case CARD_READY: return "Games are read from " + gamesPath + ". Copy each system's games into its folder there.";
            case CARD_PLAIN: return "A card is in. Make the games folder on it, or keep games on the internal storage.";
            case CARD_UNREADABLE: return "The card can't be read. Erasing it makes it usable here and on a PC.";
            case CARD_FORMATTING: return "Formatting the card. This takes up to a minute.";
            case CARD_CHECKING: return "Looking at the card.";
            default: return "No card found. Games go in the internal storage's roms folder; a card put in later is found by itself.";
        }
    }

    // ---- the pad and touch ------------------------------------------------------------------------------------------
    /** up (negative) or down (positive) by that many rows (a screenful with L1/R1); true: the focus moved */
    public boolean move(int by) {
        if (finished || count == 0 || by == 0) return false;
        int f = focus(), n = Math.max(0, Math.min(count - 1, f + by));
        // (a row that only informs is stepped over where there is another beyond it)
        while (n > 0 && n < count - 1 && rows[n].kind == INFO) n += by > 0 ? 1 : -1;
        if (rows[n].kind == INFO && count > 1) n = f;
        if (n == f) return false;
        if (confirmErase) { confirmErase = false; build(); }
        focus[page] = n;
        focusSet[page] = true;
        return true;
    }

    /** a row touched: the focus goes there and it acts */
    public boolean tap(int i) {
        if (finished || i < 0 || i >= count) return false;
        if (i != focus() && confirmErase) { confirmErase = false; build(); }
        focus[page] = i;
        focusSet[page] = true;
        return press();
    }

    /** A on the focused row; true: something happened */
    public boolean press() {
        if (finished || count == 0) return false;
        Row r = rows[focus()];
        if (!r.enabled || r.busy) return false;
        switch (r.id) {
            case ID_LOCALE:
                locale = r.arg;
                host.setLocale(r.arg);
                go(1);
                return true;
            case ID_LOCALE_SETTINGS: host.localeSettings(); return true;
            case ID_DATE_SETTINGS: host.dateSettings(); return true;
            case ID_WIFI:
                wifiOn = !wifiOn;
                if (!wifiOn) { ssid = ""; connecting = ""; failed = ""; }
                focusSet[page] = true;	// (the focus stays on the switch as the networks come or go)
                host.setWifi(wifiOn);
                build();
                return true;
            case ID_NET:
                if (r.arg.equals(ssid)) { go(1); return true; }
                if ("open".equals(netSecurityOf(r.arg))) {
                    // (one that failed is tried again the same way: the row is never left stuck)
                    connecting = r.arg; failed = ""; connectingSince = -1; // (counted from the next tick)
                    host.connect(r.arg);
                    build();
                }
                else host.wifiPanel();
                return true;
            case ID_PANEL: host.wifiPanel(); return true;
            case ID_AUTOTIME:
                autoTime = !autoTime;
                host.setAutoTime(autoTime);
                build();
                return true;
            case ID_ZONE:
                zone = r.arg;
                host.setTimeZone(r.arg);
                go(1);
                return true;
            case ID_USE_CARD: host.useCard(); return true;
            case ID_FORMAT:
                if (!confirmErase) { confirmErase = true; build(); return true; }
                confirmErase = false;
                card = CARD_FORMATTING;
                host.formatCard();
                build();
                return true;
            case ID_INTERNAL: case ID_NEXT: go(1); return true;
            case ID_GUIDE: end(); host.guide(); return true;
            case ID_START: end(); return true;
            default: return false;
        }
    }

    /** B: the erase question taken back, else the page before; true: something changed */
    public boolean back() {
        if (finished) return false;
        if (confirmErase) { confirmErase = false; build(); return true; }
        if (page == 0) return false;
        go(-1);
        return true;
    }

    /** Skip (Y, Start, the button on screen): the next page with nothing changed; on the last page, the end */
    public void skip() {
        if (finished) return;
        if (page == DONE) end(); else go(1);
    }

    private void go(int by) {
        confirmErase = false;
        page = Math.max(0, Math.min(DONE, page + by));
        direction = by;
        build();
        host.page(page);
    }

    private void end() {
        if (finished) return;
        finished = true;
        host.finish();
    }

    // ---- what the Host found -----------------------------------------------------------------------------------------
    /** the languages the system offers (tags and their own names, in the order to show) and the current one */
    public void locales(String[] tags, String[] names, String current) {
        localeTags = tags; localeNames = names; locale = current == null ? "" : current;
        focusSet[LANGUAGE] = false;
        if (page == LANGUAGE) build();
    }

    public void wifi(boolean on, String connected) {
        String c = connected == null ? "" : connected;
        if (wifiKnown && on == wifiOn && c.equals(ssid)) return;
        wifiKnown = true; wifiOn = on; ssid = c;
        if (!c.isEmpty() || !on) { connecting = ""; connectingSince = -1; }
        if (!on || c.equals(failed)) failed = "";
        if (page == WIFI) build();
    }

    /**
     * An open network could not be joined (the Host's call failed, or JOIN_TIMEOUT_MS passed without it): the row stops
     * working, reads "Couldn't connect", and A on it tries again.
     */
    public void joinFailed(String network) {
        if (network == null || network.isEmpty() || !network.equals(connecting)) return;
        connecting = "";
        connectingSince = -1;
        failed = network;
        if (page == WIFI) build();
    }

    /** the network being joined, "" when none */
    public String connecting() { return connecting; }

    /** the Host's clock (ms, any origin), given as it polls: a join that takes JOIN_TIMEOUT_MS has failed */
    public void tick(long nowMs) {
        if (connecting.isEmpty()) return;
        if (connectingSince < 0) connectingSince = nowMs;
        else if (nowMs - connectingSince >= JOIN_TIMEOUT_MS) joinFailed(connecting);
    }

    /** the networks in reach, in the order to show; security: open, psk, sae, eap, wep; level 0 to 4 */
    public void networks(String[] ssids, String[] security, int[] level) {
        if (java.util.Arrays.equals(ssids, netSsid) && java.util.Arrays.equals(security, netSecurity)
            && java.util.Arrays.equals(level, netLevel)) return;
        netSsid = ssids; netSecurity = security; netLevel = level;
        if (page == WIFI) build();
    }

    public void zones(String[] ids, String[] labels, String current) {
        zoneIds = ids; zoneLabels = labels; zone = current == null ? "" : current;
        focusSet[TIMEZONE] = false;
        if (page == TIMEZONE) build();
    }

    public void autoTime(boolean on) {
        autoTime = on; autoTimeKnown = true;
        if (page == TIMEZONE) build();
    }

    /** the card: its state, what to call it ("SanDisk SD card"), its size ("128 GB"), where the games are read from */
    public void card(int state, String name, String size, String games, boolean formatPossible) {
        if (state == card && name.equals(cardName) && size.equals(cardSize) && games.equals(gamesPath) && formatPossible == canFormat) return;
        card = state; cardName = name; cardSize = size; gamesPath = games; canFormat = formatPossible;
        if (state != CARD_UNREADABLE) confirmErase = false;
        focusSet[STORAGE] = false;
        if (page == STORAGE) build();
    }

    /** whether something answers the button guide's intent (the Thor menu's Help): its row shows only then */
    public void guideAvailable(boolean yes) {
        if (guide == yes) return;
        guide = yes;
        focusSet[DONE] = false;
        if (page == DONE) build();
    }

    private String netSecurityOf(String s) {
        for (int i = 0; i < netSsid.length; i++) if (netSsid[i].equals(s)) return netSecurity[i];
        return "psk";
    }

    // ---- the rows -----------------------------------------------------------------------------------------------------
    /** the focused row of the page whose rows are in hand, by what it is (before rows are made for another page) */
    private void remember() {
        if (builtPage < 0 || count == 0) return;
        int at = Math.min(focus[builtPage], count - 1);
        focusId[builtPage] = rows[at].id;
        focusArg[builtPage] = rows[at].arg;
    }

    private void build() {
        // the row the focus was on: from the rows in hand when they are this page's, else as it was when the page was left
        int at, was;
        String wasArg;
        if (builtPage == page) {
            at = count == 0 ? -1 : Math.min(focus[page], count - 1);
            was = at < 0 ? -1 : rows[at].id;
            wasArg = at < 0 ? null : rows[at].arg;
        } else {
            remember();
            at = focus[page];
            was = focusId[page] > 0 ? focusId[page] : -1;
            wasArg = focusArg[page];
        }
        builtPage = page;
        count = 0;
        int first = 0;
        switch (page) {
            case LANGUAGE:
                if (localeTags.length == 0) add(ACTION, ID_LOCALE_SETTINGS, "Language settings", "Open", null);
                for (int i = 0; i < localeTags.length; i++) {
                    Row r = add(PICK, ID_LOCALE, localeNames[i], "", localeTags[i]);
                    r.checked = sameLanguage(localeTags[i], locale);
                    if (r.checked) first = count - 1;
                }
                break;
            case WIFI: {
                Row w = add(TOGGLE, ID_WIFI, "Wi-Fi", wifiOn ? "On" : "Off", null);
                w.checked = wifiOn;
                w.enabled = wifiKnown;
                if (wifiOn) {
                    // the joined network first (also one the scan did not see), then the others as scanned
                    boolean scanned = false;
                    for (String n : netSsid) scanned |= n.equals(ssid);
                    if (!ssid.isEmpty() && !scanned) {
                        Row r = add(PICK, ID_NET, ssid, "Connected", ssid);
                        r.checked = true;
                    }
                    for (int pass = 0; pass < 2; pass++) {
                        for (int i = 0; i < netSsid.length && count <= MAX_NETWORKS; i++) {
                            boolean joined = netSsid[i].equals(ssid);
                            if (joined != (pass == 0)) continue;
                            boolean busy = !joined && netSsid[i].equals(connecting);
                            boolean bad = !joined && !busy && netSsid[i].equals(failed);
                            Row r = add(PICK, ID_NET, netSsid[i], joined ? "Connected" : busy ? "Connecting" : bad ? "Couldn't connect"
                                : "open".equals(netSecurity[i]) ? "Open" : "Password", netSsid[i]);
                            r.checked = joined;
                            r.busy = busy;
                            r.failed = bad;
                            r.level = netLevel[i];
                        }
                    }
                    add(ACTION, ID_PANEL, "Other network", "Open", null);
                    first = 1;
                }
                break;
            }
            case TIMEZONE: {
                if (zoneIds.length == 0) { add(ACTION, ID_DATE_SETTINGS, "Date and time settings", "Open", null); break; }
                Row a = add(TOGGLE, ID_AUTOTIME, "Set the time from the network", autoTime ? "On" : "Off", null);
                a.checked = autoTime;
                a.enabled = autoTimeKnown;
                for (int i = 0; i < zoneIds.length; i++) {
                    Row r = add(PICK, ID_ZONE, zoneLabels[i], "", zoneIds[i]);
                    r.checked = zoneIds[i].equals(zone);
                    if (r.checked) first = count - 1;
                }
                break;
            }
            case STORAGE:
                switch (card) {
                    case CARD_READY: {
                        Row c = add(INFO, ID_INFO, cardName, cardSize, null);
                        c.checked = true;
                        add(ACTION, ID_NEXT, "Continue", "", null);
                        first = 1;
                        break;
                    }
                    case CARD_PLAIN:
                        add(ACTION, ID_USE_CARD, "Use " + cardName + " for games", cardSize, null);
                        add(ACTION, ID_INTERNAL, "Keep games on the internal storage", "", null);
                        break;
                    case CARD_UNREADABLE: {
                        Row f = add(DANGER, ID_FORMAT, confirmErase ? "Press A again to erase it" : "Erase and format " + cardName,
                            confirmErase ? "Everything on it is lost" : cardSize, null);
                        f.enabled = canFormat;
                        if (!canFormat) f.value = "In Settings > Storage";
                        add(ACTION, ID_INTERNAL, "Keep games on the internal storage", "", null);
                        // (the safe row has the focus: erasing is never one press away)
                        first = 1;
                        break;
                    }
                    case CARD_FORMATTING: case CARD_CHECKING: {
                        Row b = add(INFO, ID_INFO, card == CARD_FORMATTING ? "Formatting " + cardName : "Checking the card", "", null);
                        b.busy = true;
                        add(ACTION, ID_INTERNAL, "Continue without waiting", "", null);
                        first = 1;
                        break;
                    }
                    default:
                        add(ACTION, ID_INTERNAL, "Continue without a card", "", null);
                        break;
                }
                break;
            default:
                if (guide) add(ACTION, ID_GUIDE, "Show the button guide", "", null);
                add(ACTION, ID_START, "Start playing", "", null);
                first = count - 1;	// (the focus on Start playing: A ends the first run, the guide is one step up)
                break;
        }
        // the focus: where it was by what the row is (a scan reorders the networks), else the page's first choice
        int f = -1;
        if (focusSet[page] && was >= 0) {
            for (int i = 0; i < count && f < 0; i++)
                if (rows[i].id == was && (wasArg == null ? rows[i].arg == null : wasArg.equals(rows[i].arg))) f = i;
            if (f < 0) f = Math.min(at, count - 1);
        }
        focus[page] = f >= 0 ? f : Math.min(first, count - 1);
        version++;
    }

    private Row add(int kind, int id, String label, String value, String arg) {
        if (count == rows.length) {
            Row[] n = new Row[Math.max(8, rows.length * 2)];
            System.arraycopy(rows, 0, n, 0, rows.length);
            rows = n;
        }
        Row r = rows[count];
        if (r == null) rows[count] = r = new Row();
        r.kind = kind; r.id = id; r.label = label; r.value = value; r.arg = arg;
        r.checked = false; r.enabled = true; r.busy = false; r.failed = false; r.level = -1;
        count++;
        return r;
    }

    // ---- helpers the Host uses to make its lists (tested on the host) -------------------------------------------------
    /** "de-DE", "de-Latn-DE" and "de" name one language for the list's tick: the language agrees, and the region where both have one */
    public static boolean sameLanguage(String a, String b) {
        if (a == null || b == null || a.isEmpty() || b.isEmpty()) return false;
        java.util.Locale x = java.util.Locale.forLanguageTag(first(a)), y = java.util.Locale.forLanguageTag(first(b));
        if (x.getLanguage().isEmpty() || !x.getLanguage().equals(y.getLanguage())) return false;
        return x.getCountry().isEmpty() || y.getCountry().isEmpty() || x.getCountry().equals(y.getCountry());
    }

    private static String first(String tags) { int c = tags.indexOf(','); return c < 0 ? tags : tags.substring(0, c); }

    /** a time zone's row: its city and its offset now, "Berlin  ·  GMT+1"; the id's last part with spaces */
    public static String zoneLabel(String id, int offsetMinutes) {
        String city = id.substring(id.lastIndexOf('/') + 1).replace('_', ' ');
        int a = Math.abs(offsetMinutes);
        String off = "GMT" + (offsetMinutes < 0 ? "-" : "+") + a / 60 + (a % 60 != 0 ? ":" + (a % 60 < 10 ? "0" : "") + a % 60 : "");
        return city + "  ·  " + off;
    }

    /** whether a time zone id belongs in the list: a place ("Europe/Berlin"), not an alias or a bare offset */
    public static boolean zoneListed(String id) {
        int s = id.indexOf('/');
        if (s <= 0) return false;
        String area = id.substring(0, s);
        return area.equals("Africa") || area.equals("America") || area.equals("Antarctica") || area.equals("Asia")
            || area.equals("Atlantic") || area.equals("Australia") || area.equals("Europe") || area.equals("Indian")
            || area.equals("Pacific");
    }

    /** a size for people: "128 GB", "512 MB" (decimal, as cards are sold) */
    public static String size(long bytes) {
        if (bytes <= 0) return "";
        if (bytes >= 1_000_000_000L) return Math.round(bytes / 1e9) + " GB";
        return Math.max(1, Math.round(bytes / 1e6)) + " MB";
    }

    /**
     * Whether the first run is offered: not once it was finished, and not after it was offered MAX_OFFERS times
     * without being finished (pages that fail every time must not come back at every start for ever).
     */
    public static final int MAX_OFFERS = 3;
    public static boolean shouldOffer(boolean done, int offers) { return !done && offers < MAX_OFFERS; }
}
