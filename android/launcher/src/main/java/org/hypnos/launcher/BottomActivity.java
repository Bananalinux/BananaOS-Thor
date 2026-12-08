package org.hypnos.launcher;

import android.app.Activity;
import android.graphics.Point;
import android.os.Bundle;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.Display;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * SECONDARY_HOME: the bottom screen (display 1) as the companion (BottomView: the app drawer, the running-games
 * switcher, the status). On any other display that asks for a secondary home (a TV when docked: wide, not the
 * Thor's near-square bottom panel) it shows the games instead, as the top screen does, and starts them there.
 */
public class BottomActivity extends Activity {
    static BottomActivity current;
    /** the one on a TV (docked), which isn't current: Select and the bottom screen's start leave it alone */
    static BottomActivity onTv;
    private BottomView view;
    private TopView tv;
    private EditText search;
    private final Runnable statusChanged = this::status, libraryChanged = this::libraryChanged;
    private final Runnable poll = () -> { tasksChanged(false); pollTasks(); };
    private boolean resumed, started;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Core.start(this);
        Core.paletteAgain(this);
        float dp = getResources().getDisplayMetrics().density;
        HomeActivity.immersive(this);
        if (isTv()) {
            // docked: the games on the TV, started on the TV (docs/gaming-lineage/parity.md, "Dock")
            tv = new TopView(this, Core.tokens, dp);
            tv.setListener(HomeActivity.listener(this, tv));
            // (Start: the same options sheet as the top screen's: rescan, backdrops, Android settings)
            tv.setOptions(HomeActivity.options(this));
            setContentView(tv);
            tv.requestFocus();
            HomeActivity.motionScale();
            if (HomeActivity.firstAppearance(this)) { tv.enterWait(); HomeActivity.afterBootAnimation(tv::enterPlay); }
            fillTv();
            Core.listen(libraryChanged);
            onTv = this;
            return;
        }
        current = this;
        view = new BottomView(this, Core.tokens, dp);
        view.setListener(listener);
        FrameLayout root = new FrameLayout(this);
        root.addView(view);
        search = new EditText(this);
        search.setSingleLine(true);
        search.setHint("Search games and apps");
        search.setImeOptions(EditorInfo.IME_ACTION_DONE);
        search.setTextColor(Core.tokens.onSurface);
        search.setHintTextColor(Core.tokens.onSurfaceVariant);
        search.setHighlightColor(Draw.withAlpha(Core.tokens.primary, 0.4f));
        search.setBackground(null);
        // (the pill's own type: Body large, regular, centred in the 52dp pill; no padding of its own, so the words
        // stand where the pill draws them when the field is closed)
        search.setTextSize(android.util.TypedValue.COMPLEX_UNIT_SP, Tokens.BODY_LARGE);
        search.setTypeface(android.graphics.Typeface.DEFAULT);
        search.setPadding(0, 0, 0, 0);
        search.setIncludeFontPadding(false);
        search.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
        search.setVisibility(View.GONE);
        // over the drawn search pill's words (BottomView: SEARCH_TOP 112dp, height 52dp, the words from SIDE + 56 =
        // 80dp, the Y button's disc from 52dp before the right edge). While it is open the pill draws no words of its
        // own (BottomView.searchField): one source for the query and its placeholder, never two drawn over each other
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (int) (52 * dp), Gravity.TOP);
        lp.topMargin = (int) (112 * dp);
        lp.leftMargin = (int) (80 * dp);
        lp.rightMargin = (int) (64 * dp);
        root.addView(search, lp);
        search.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b2, int c) { }
            @Override public void onTextChanged(CharSequence s, int a, int b2, int c) { view.setQuery(s.toString()); covers(); }
            @Override public void afterTextChanged(Editable e) { }
        });
        search.setOnEditorActionListener((v, id, ev) -> { closeSearch(false); return true; });
        setContentView(root);
        view.requestFocus();
        // the first appearance after the process starts: the entrance, with the top screen's (the same wait)
        HomeActivity.motionScale();
        if (HomeActivity.firstAppearance(this)) { view.enterWait(); HomeActivity.afterBootAnimation(view::enterPlay); }
        appsChanged();
        games();
        Core.listen(libraryChanged);
    }

    private void libraryChanged() { fillTv(); games(); }

    /**
     * The library's games for the search (one search for the whole device: games first, then apps), without the
     * hidden ones. Plain tiles: a cover is decoded only for the few a search shows (covers()).
     */
    void games() {
        if (view == null) return;
        java.util.Set<String> hidden = GamePage.hidden(this);
        List<Tile> l = new ArrayList<>();
        for (Library.Sys s : Core.library.systems)
            for (Library.Game g : s.games) {
                if (hidden.contains(GamePage.key(g))) continue;
                Tile t = new Tile(g.title, g.sys.name, g);
                t.tone = (g.sys.name.hashCode() & 0x7fffffff) % 3;
                l.add(t);
            }
        view.setGames(l);
        covers();
    }

    private final List<Tile> found = new ArrayList<>();

    /** the covers of the games the search shows now (a few), decoded at the grid's size */
    private void covers() {
        if (view == null) return;
        view.shownGames(found);
        int px = (int) (88 * getResources().getDisplayMetrics().density);
        for (Tile t : found)
            if (t.image == null && t.payload instanceof Library.Game && ((Library.Game) t.payload).cover != null)
                Art.cover(t, ((Library.Game) t.payload).cover, px, px, x -> true, view::invalidate);
    }

    /** a wide display (a TV): not the Thor's bottom panel (1240x1080) */
    private boolean isTv() {
        Display d = getDisplay();
        if (d == null) return false;
        Point p = new Point();
        d.getRealSize(p);
        return Math.max(p.x, p.y) > 1.5f * Math.min(p.x, p.y);
    }

    private void fillTv() { if (tv != null) HomeActivity.fill(this, tv); }

    /** the player's name came (HomeActivity.player): the TV's avatar */
    void playerChanged(String name) { if (tv != null) tv.setPlayer(name); }

    private final BottomView.Listener listener = new BottomView.Listener() {
        @Override public void openApp(Tile t) {
            closeSearch(true);
            // apps open on the top screen (the bottom one stays the companion)
            if (t.payload instanceof Apps.Entry && !Games.starting()) Games.app(BottomActivity.this, (Apps.Entry) t.payload, Display.DEFAULT_DISPLAY, null);
        }
        @Override public void resume(Tile t) {
            if (t.payload instanceof Switcher.Task) {
                Switcher.Task task = (Switcher.Task) t.payload;
                Games.resume(BottomActivity.this, task, task.displayId >= 0 && task.displayId != getDisplay().getDisplayId()
                        ? task.displayId : Display.DEFAULT_DISPLAY);
            }
        }
        @Override public void close(Tile t) {
            if (!(t.payload instanceof Switcher.Task)) return;
            final int id = ((Switcher.Task) t.payload).taskId;
            // (removeTask is a binder call that waits for the task's activities to go: on a thread, as closeAll's)
            new Thread(() -> {
                Switcher.close(id);
                Core.ui.post(() -> { tasksChanged(false); Games.endCheck(); });
            }, "hypnos-close").start();
        }
        @Override public void closeAll() {
            new Thread(() -> {
                for (Switcher.Task task : Switcher.list(32)) Switcher.close(task.taskId);
                Core.ui.post(() -> { tasksChanged(false); Games.endCheck(); });
            }, "hypnos-close").start();
        }
        @Override public void search() {
            view.searchField(true);
            search.setVisibility(View.VISIBLE);
            search.requestFocus();
            getSystemService(InputMethodManager.class).showSoftInput(search, 0);
        }
        @Override public void pin(Tile t) {
            if (!(t.payload instanceof Apps.Entry)) return;
            Apps.Entry e = (Apps.Entry) t.payload;
            if (!HomeActivity.togglePin(BottomActivity.this, e.pkg)) {
                Toast.makeText(BottomActivity.this, "The dock is full (" + TaskRules.DOCK_MAX + " apps): take one off first", Toast.LENGTH_SHORT).show();
                return;
            }
            boolean pinned = HomeActivity.pins(BottomActivity.this).contains(e.pkg);
            Toast.makeText(BottomActivity.this, e.label + (pinned ? " pinned to the dock" : " taken off the dock"), Toast.LENGTH_SHORT).show();
            HomeActivity.refresh();
        }
        @Override public void openGame(Tile t) {
            // a game the search found: it starts on the top screen, its loading and any error shown there
            closeSearch(true);
            if (!(t.payload instanceof Library.Game) || Games.starting()) return;
            HomeActivity h = HomeActivity.current;
            Games.launch(BottomActivity.this, (Library.Game) t.payload, Display.DEFAULT_DISPLAY, h == null ? null : h.startedFromBelow());
        }
        @Override public void tabChanged(int tab) { if (tab == BottomView.RUNNING) { tasksChanged(); pollTasks(); } }
    };

    private void closeSearch(boolean clear) {
        if (search == null || search.getVisibility() != View.VISIBLE) return;
        getSystemService(InputMethodManager.class).hideSoftInputFromWindow(search.getWindowToken(), 0);
        if (clear) search.setText("");
        search.setVisibility(View.GONE);
        view.searchField(false);
        view.requestFocus();
    }

    /** the drawer's list (on start and when packages change); icons come in as they are made */
    void appsChanged() {
        // (on a TV this screen is Home's games and dock: an app installed or removed changes the dock)
        if (tv != null) { fillTv(); return; }
        if (view == null) return;
        int icon = (int) (64 * getResources().getDisplayMetrics().density);
        List<Tile> tiles = new ArrayList<>();
        for (Apps.Entry e : Apps.list()) {
            if (e.pkg.equals(getPackageName())) continue;
            Tile t = new Tile(e.label, null, e);
            Art.icon(t, e, icon, view::invalidate);
            tiles.add(t);
        }
        view.setApps(tiles);
    }

    /** the running tasks again (a game started or ended, the tab opened); fresh thumbnails come in as they are made */
    void tasksChanged() { tasksChanged(true); }

    // the cards shown now, by task id: a list made again keeps each card's picture until its new one comes, so the
    // Running tab never flashes back to the plates; listing: a list on its way (another ask waits for it, once)
    private final Map<Integer, Tile> taskTiles = new HashMap<>();
    private boolean listing, again, againPictures;
    /** the widest a Running card's picture is kept: a little over the card's 264dp (it is drawn scaled to fit) */
    private int thumbW;

    /**
     * pictures: snapshots asked for again (the launcher came back: the tasks were drawn since); false (the 3 s poll,
     * while nothing in the background draws new snapshots): only for cards that have none yet.
     */
    private void tasksChanged(boolean pictures) {
        if (view == null) return;
        if (thumbW == 0) thumbW = (int) (320 * getResources().getDisplayMetrics().density);
        if (listing) { again = true; againPictures |= pictures; return; }
        listing = true;
        new Thread(() -> {
            List<Switcher.Task> tasks = Switcher.list(12);
            Core.ui.post(() -> {
                Map<Integer, Tile> before = new HashMap<>(taskTiles);
                taskTiles.clear();
                List<Tile> tiles = new ArrayList<>();
                // (the pictures only for the Running tab on screen: Home coming back asks for the list whatever the tab
                // shows, and a dozen snapshots copied and scaled would queue before the covers; the tab asks again as it opens)
                boolean shown = view.tab() == BottomView.RUNNING;
                for (Switcher.Task task : tasks) {
                    // the running game's task is the large card, under the game's own name and system
                    Library.Game g = task.running ? Games.playing(task.pkg) : null;
                    Tile t = g == null ? new Tile(task.label, null, task) : new Tile(g.title, g.sys.name, task), old = before.get(task.taskId);
                    if (g != null) t.meta = HomeActivity.played(g.seconds, Math.max(g.plays, 1));
                    if (old != null) { t.image = old.image; t.average = old.average; }
                    if (shown && (pictures || t.image == null)) Art.later(t, () -> task.thumbnail(thumbW), view::invalidate);
                    taskTiles.put(task.taskId, t);
                    if (g != null) tiles.add(0, t); else tiles.add(t);
                }
                view.setRunning(tiles);
                listing = false;
                if (again) { boolean p = againPictures; again = againPictures = false; tasksChanged(p); }
            });
        }, "hypnos-tasks").start();
    }

    /**
     * While the Running tab shows and this screen is up (a game on the top screen too: both displays' activities are
     * resumed): the list again in 3 s, and every 3 s after (tasks end without telling anyone). Otherwise no poll.
     */
    private void pollTasks() {
        Core.ui.removeCallbacks(poll);
        if (!resumed || view == null || view.tab() != BottomView.RUNNING) return;
        Core.ui.postDelayed(poll, 3000);
    }

    private void status() {
        if (view != null) view.setStatus(Status.time, Status.battery, Status.charging, Status.wifi);
        if (tv != null) tv.setStatus(Status.time, Status.day, Status.date, Status.battery, Status.charging, Status.wifi);
    }

    @Override protected void onStart() { super.onStart(); started = true; Status.listen(this, statusChanged); }
    @Override protected void onResume() {
        super.onResume();
        HomeActivity.motionScale();
        resumed = true;
        tasksChanged();
        pollTasks();
        // docked, the TV is where games start and where the player comes back to (the top panel is dark, its Home
        // never resumes): the game's end and its play time are seen here, as HomeActivity.onResume does on the Thor
        if (tv != null) { Games.earlyExitCheck(this); Games.launcherBack(); Games.endCheck(); }
    }
    @Override protected void onPause() { super.onPause(); resumed = false; Core.ui.removeCallbacks(poll); }
    @Override protected void onStop() {
        super.onStop();
        started = false;
        Status.unlisten(this, statusChanged);
        if (tv != null) { tv.loaded(false); Games.launcherLeft(this, BottomActivity::tvShown); }
    }

    /**
     * Home again while this is already in front: on a TV, back to the game, as the top screen's HomeActivity does (the
     * pad's Home at the TV's games screen with a game behind it). The Thor's bottom screen is the companion beside the
     * game, not in front of it: Home there changes nothing.
     */
    @Override
    protected void onNewIntent(android.content.Intent i) {
        super.onNewIntent(i);
        if (tv != null && homeIntent(i) && started && Games.running()) Games.backToGame(this);
    }

    /** a HOME or SECONDARY_HOME intent (the system starts a display's home with either) */
    static boolean homeIntent(android.content.Intent i) {
        return i != null && android.content.Intent.ACTION_MAIN.equals(i.getAction())
                && (i.hasCategory(android.content.Intent.CATEGORY_HOME) || i.hasCategory(android.content.Intent.CATEGORY_SECONDARY_HOME));
    }

    /** the TV's games are on screen (docked: started, not stopped) */
    static boolean tvShown() { return onTv != null && onTv.started; }

    @Override
    protected void onDestroy() {
        Core.unlisten(libraryChanged);
        if (current == this) current = null;
        if (onTv == this) onTv = null;
        super.onDestroy();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (Keys.repeat(e)) return true;
        if (search != null && search.getVisibility() == View.VISIBLE && e.getAction() == KeyEvent.ACTION_DOWN
                && (e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_B || e.getKeyCode() == KeyEvent.KEYCODE_BACK)) {
            closeSearch(true);
            return true;
        }
        // (Select: over to the top screen's games; not on a TV, which is the only screen then)
        return Keys.key(e) || (tv == null && Keys.select(this, e)) || super.dispatchKeyEvent(e);
    }

    // B: the search closes; with none open, back to the game behind Home, as on the top screen (Keys.back), on the
    // display the game is on (a TV's game stays on the TV)
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() {
        if (search != null && search.getVisibility() == View.VISIBLE) closeSearch(true);
        else if (Games.running()) Games.backToGame(this);
    }
}
