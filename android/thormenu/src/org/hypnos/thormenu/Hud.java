package org.hypnos.thormenu;

import android.app.ActivityManager;
import android.app.ActivityTaskManager;
import android.app.TaskStackListener;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.graphics.PixelFormat;
import android.os.BatteryManager;
import android.os.Handler;
import android.os.SystemClock;
import android.text.format.DateFormat;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.WindowManager;
import android.window.TaskFpsCallback;

import java.lang.reflect.Method;
import java.util.TimeZone;
import java.util.concurrent.Executor;

/**
 * The in-game strip (docs/gaming-lineage/hud.md): a thin pill in the top right corner of the top screen while a game
 * plays there. Off, Battery and time, or Full (frame rate, temperature, battery, time), chosen on the Thor menu's
 * Quick tab ("In-game display") and kept across boots.
 *
 * What it must never do, and how:
 *   - take focus or input: its window is FLAG_NOT_FOCUSABLE | FLAG_NOT_TOUCHABLE with no input channel at all
 *     (INPUT_FEATURE_NO_INPUT_CHANNEL), and a trusted overlay (INTERNAL_SYSTEM_WINDOW), so a touch under it reaches
 *     the game as if it were not there. If the trusted flag can't be set, the window is drawn at 0.8 opacity, the
 *     most an untrusted window may have without blocking the touches under it.
 *   - cost anything while Off: nothing is registered, no window exists, no timer runs (stop()).
 *   - cost frames while on: the window is 288 x 28 dp, one small layer for the compositor; it is redrawn only when
 *     its text changed, at most once a second (Battery and time: once a minute, and when the percent changes), and
 *     for the few frames of a change's motion (HudView: it fades in and out, its width springs).
 *     Nothing is allocated per frame (HudView) or per tick (the time is arithmetic on the clock; the battery arrives
 *     by broadcast). Full asks hypnos-hwd for the temperature every third tick on the worker thread.
 *
 * On, with no game in front of the top screen: only the task-stack listener is registered (it runs when a task
 * changes, never on a timer); there is no window and no tick.
 *
 * The frame rate is the system's own count for the game's task: WindowManager.registerTaskFpsCallback (a system API
 * since Android 13; ACCESS_FPS_COUNTER, which the platform signature grants), fed by SurfaceFlinger's FpsReporter.
 * Unverified on a Thor: where it can't be registered, or reports nothing, the field is simply not there.
 */
final class Hud {
    private static final String TAG = "ThorMenu";
    private static final String KEY = "hud";
    private static final long SETTLE_MS = 250;
    /** how long a field just asked for (the frame rate, the temperature) keeps its place before it is given up */
    private static final long EXPECT_MS = 2000;
    /** a strip fading out is taken away at the latest this long after (no frame drawn: the screen went off) */
    private static final long FADE_OUT_MAX_MS = 600;

    private final Context app;
    private final Controls controls;
    private final Tasks tasks;
    private final Handler ui, worker;
    private final SharedPreferences prefs;
    final HudModel model = new HudModel();

    private boolean armed;              // a mode other than Off: the task listener is registered
    private TaskStackListener listener;
    // while shown (main thread)
    private HudView view;
    private WindowManager wm;
    private int shownTask = -1;
    private boolean fpsOn, screenOn = true, h24 = true;
    private int ticks;
    private TimeZone zone;
    private final Runnable look = this::look, tick = this::tick, readTemp = this::readTemp, refresh = this::refresh;
    private final BroadcastReceiver receiver = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) { received(i); }
    };
    private final TaskFpsCallback fps = new TaskFpsCallback() {
        // (a binder thread, through DIRECT: two volatile writes; the next tick shows it, or at once the first one, into
        // the place kept for it)
        @Override public void onFpsReported(float f) {
            model.fps(f, SystemClock.uptimeMillis());
            if (model.len[HudModel.FPS] == 0) ui.post(refresh);
        }
    };
    private static final Executor DIRECT = Runnable::run;

    Hud(Context app, Controls controls, Tasks tasks, Handler ui, Handler worker, SharedPreferences prefs) {
        this.app = app;
        this.controls = controls;
        this.tasks = tasks;
        this.ui = ui;
        this.worker = worker;
        this.prefs = prefs;
        model.mode(HudModel.clamp(prefs.getInt(KEY, HudModel.OFF)));
    }

    int mode() { return model.mode(); }

    /** the process started: the strip as it was left */
    void start() { ui.post(this::apply); }

    /** the Quick tab's row (worker thread): kept, then applied */
    boolean setMode(int mode) {
        final int m = HudModel.clamp(mode);
        prefs.edit().putInt(KEY, m).apply();
        ui.post(() -> { model.mode(m); apply(); });
        return true;
    }

    // ---- on and off (main thread) --------------------------------------------------------------------------------
    private void apply() {
        if (model.mode() == HudModel.OFF) { stop(); return; }
        if (!armed) {
            armed = true;
            listener = new TaskStackListener() {
                @Override public void onTaskStackChanged() { changed(); }
                @Override public void onTaskMovedToFront(ActivityManager.RunningTaskInfo info) { changed(); }
                @Override public void onTaskRemoved(int taskId) { changed(); }
            };
            try {
                ActivityTaskManager.getInstance().registerTaskStackListener(listener);
            } catch (Throwable e) {
                Log.w(TAG, "hud: no task listener", e);
            }
        }
        // (a mode changed while shown: the same window, no blink; the frame-rate callback comes or goes with Full, and
        // the fields Full adds keep their places until they arrive)
        if (view != null) remode();
        changed();
    }

    /** Off: everything goes */
    private void stop() {
        hide();
        worker.removeCallbacks(look);
        if (!armed) return;
        armed = false;
        try {
            ActivityTaskManager.getInstance().unregisterTaskStackListener(listener);
        } catch (Throwable e) {
            Log.w(TAG, "hud: task listener", e);
        }
        listener = null;
    }

    private void changed() {
        worker.removeCallbacks(look);
        worker.postDelayed(look, SETTLE_MS);
    }

    /** (worker) after a burst of task changes: is a game in front on the top screen? */
    private void look() {
        final Tasks.Entry game = tasks.game();
        final Display top = controls.topDisplay();
        final boolean on = game != null && top != null && game.displayId == top.getDisplayId();
        ui.post(() -> {
            if (!armed) return;
            boolean lit = top != null && top.getState() == Display.STATE_ON;
            if (!HudModel.visible(model.mode(), on, lit)) { hide(); return; }
            if (view != null && shownTask == game.taskId) return;
            hide();
            show(top, game.taskId);
        });
    }

    // ---- the window (main thread) ----------------------------------------------------------------------------------
    private void show(Display d, int taskId) {
        Context c;
        try {
            c = app.createDisplayContext(d).createWindowContext(WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY, null);
        } catch (RuntimeException e) {
            Log.w(TAG, "hud: no window context", e);
            return;
        }
        float dp = c.getResources().getDisplayMetrics().density;
        WindowManager w = c.getSystemService(WindowManager.class);
        HudView v = new HudView(c, model, Palette.read(app), dp);
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
            Math.round(HudView.WINDOW_W * dp), Math.round(HudView.WINDOW_H * dp),
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
                | WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED,
            PixelFormat.TRANSLUCENT);
        lp.gravity = Gravity.TOP | Gravity.END;
        lp.x = Math.round(HudView.MARGIN * dp);
        lp.y = Math.round(HudView.MARGIN * dp);
        lp.setTitle("ThorMenuHud");
        lp.setFitInsetsTypes(0);
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        lp.windowAnimations = 0;
        if (!trusted(lp)) lp.alpha = 0.8f; // (InputManager's maximum obscuring opacity: touches still pass under it)
        noInputChannel(lp);
        try {
            w.addView(v, lp);
        } catch (RuntimeException e) {
            Log.w(TAG, "hud: the window was refused", e);
            return;
        }
        view = v;
        wm = w;
        v.fadeIn();
        shownTask = taskId;
        screenOn = true;
        ticks = 0;
        zone = TimeZone.getDefault();
        h24 = DateFormat.is24HourFormat(app);
        model.noFps();
        model.temp(HudModel.UNKNOWN);
        fpsOn = HudModel.wantsFps(model.mode()) && fps(w, true, taskId);
        expect();
        // the battery by broadcast (sticky: the first answer comes at once); the screen and the clock's zone and format
        IntentFilter f = new IntentFilter(Intent.ACTION_BATTERY_CHANGED);
        f.addAction(Intent.ACTION_SCREEN_OFF);
        f.addAction(Intent.ACTION_SCREEN_ON);
        f.addAction(Intent.ACTION_TIMEZONE_CHANGED);
        f.addAction(Intent.ACTION_TIME_CHANGED);
        Intent sticky = app.registerReceiver(receiver, f, null, ui, Context.RECEIVER_NOT_EXPORTED);
        if (sticky != null) received(sticky);
        ui.removeCallbacks(tick);
        tick();
    }

    /** the mode changed while the strip is up: the frame rate's callback follows it, then a tick at once */
    private void remode() {
        final boolean want = HudModel.wantsFps(model.mode());
        if (want && !fpsOn) fpsOn = fps(wm, true, shownTask);
        else if (!want && fpsOn) { fps(wm, false, shownTask); fpsOn = false; }
        ticks = 0;
        expect();
        ui.removeCallbacks(tick);
        tick();
    }

    /** the fields Full shows that are on their way keep their places a while (the strip grows once, not per field) */
    private void expect() {
        final long until = SystemClock.uptimeMillis() + EXPECT_MS;
        model.expect(HudModel.FPS, fpsOn ? until : 0);
        model.expect(HudModel.TEMP, HudModel.wantsTemp(model.mode()) ? until : 0);
    }

    private void hide() {
        ui.removeCallbacks(tick);
        worker.removeCallbacks(readTemp);
        if (view == null) return;
        try { app.unregisterReceiver(receiver); } catch (RuntimeException e) { Log.w(TAG, "hud: receiver", e); }
        if (fpsOn) fps(wm, false, shownTask);
        fpsOn = false;
        // the strip fades out, then its window goes (or a little later at the latest, if no frame is drawn)
        final HudView v = view;
        final WindowManager w = wm;
        final Runnable remove = new Runnable() {
            private boolean done;
            @Override public void run() {
                if (done) return;
                done = true;
                ui.removeCallbacks(this);
                try { w.removeViewImmediate(v); } catch (RuntimeException e) { Log.w(TAG, "hud: window", e); }
            }
        };
        v.fadeOut(remove);
        ui.postDelayed(remove, FADE_OUT_MAX_MS);
        view = null;
        wm = null;
        shownTask = -1;
    }

    private void received(Intent i) {
        String a = i.getAction();
        if (Intent.ACTION_BATTERY_CHANGED.equals(a)) {
            int level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
            int status = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
            model.battery(level < 0 || scale <= 0 ? HudModel.UNKNOWN : level * 100 / scale,
                status == BatteryManager.BATTERY_STATUS_CHARGING || status == BatteryManager.BATTERY_STATUS_FULL);
        } else if (Intent.ACTION_SCREEN_OFF.equals(a)) {
            screenOn = false;
            ui.removeCallbacks(tick);
        } else if (Intent.ACTION_SCREEN_ON.equals(a)) {
            screenOn = true;
            ui.removeCallbacks(tick);
            tick();
        } else {
            zone = TimeZone.getDefault();
            h24 = DateFormat.is24HourFormat(app);
        }
    }

    /** once a second while shown and the screen is on: the clock, then a redraw if the text changed */
    private void tick() {
        if (view == null || !screenOn) return;
        int mod = HudModel.minuteOfDay(System.currentTimeMillis(), zone.getOffset(System.currentTimeMillis()));
        model.time(mod / 60, mod % 60, h24);
        if (HudModel.wantsTemp(model.mode()) && ticks++ % HudModel.TEMP_EVERY == 0) worker.post(readTemp);
        if (model.format(SystemClock.uptimeMillis())) view.invalidate();
        ui.postDelayed(tick, HudModel.TICK_MS);
    }

    /** (worker) the temperature from hypnos-hwd; none (no daemon, no zone it may read): the field stays out */
    private void readTemp() {
        final int t = HudModel.tempOf(Hwd.request("STATS"));
        ui.post(() -> {
            final boolean first = model.len[HudModel.TEMP] == 0;
            model.temp(t);
            if (first) refresh(); // (the first reading shows at once, in its kept place; later ones with the tick)
        });
    }

    /** a field arrived between ticks: the strip shows it now if it changed */
    private void refresh() {
        if (view != null && screenOn && model.format(SystemClock.uptimeMillis())) view.invalidate();
    }

    // ---- the hidden corners (reflection: the app also compiles against the public SDK) ---------------------------------
    /** the frame-rate callback registered or unregistered for a task; false: not available here */
    private boolean fps(WindowManager w, boolean on, int taskId) {
        try {
            if (on) {
                Method m = WindowManager.class.getMethod("registerTaskFpsCallback", int.class, Executor.class, TaskFpsCallback.class);
                m.invoke(w, taskId, DIRECT, fps);
            } else {
                WindowManager.class.getMethod("unregisterTaskFpsCallback", TaskFpsCallback.class).invoke(w, fps);
                model.noFps();
            }
            return true;
        } catch (Throwable e) {
            // (no such method on this Android, ACCESS_FPS_COUNTER not granted, the task gone meanwhile)
            Log.i(TAG, "hud: no frame-rate source: " + (e.getCause() != null ? e.getCause() : e));
            model.noFps();
            return false;
        }
    }

    private static boolean trusted(WindowManager.LayoutParams lp) {
        try {
            WindowManager.LayoutParams.class.getMethod("setTrustedOverlay").invoke(lp);
            return true;
        } catch (Throwable e) {
            return false;
        }
    }

    private static void noInputChannel(WindowManager.LayoutParams lp) {
        try {
            java.lang.reflect.Field f = WindowManager.LayoutParams.class.getField("inputFeatures");
            f.setInt(lp, f.getInt(lp) | 1 /* INPUT_FEATURE_NO_INPUT_CHANNEL */);
        } catch (Throwable e) {
            // (FLAG_NOT_TOUCHABLE and FLAG_NOT_FOCUSABLE alone already keep input away)
        }
    }
}
