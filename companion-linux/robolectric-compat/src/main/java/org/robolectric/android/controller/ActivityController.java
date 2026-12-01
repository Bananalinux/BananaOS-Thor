package org.robolectric.android.controller;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.shadows.ShadowLooper;

/** Robolectric's ActivityController on the shim's Activity lifecycle; visible() attaches the window and idles the main looper. */
public class ActivityController<T extends Activity> {
    private T activity;

    private ActivityController(T activity) { this.activity = activity; }

    public static <T extends Activity> ActivityController<T> of(Class<T> c, Intent intent) {
        try {
            T a = c.getDeclaredConstructor().newInstance();
            Intent i = intent != null ? intent : new Intent(RuntimeEnvironment.getApplication(), c);
            a.attach(RuntimeEnvironment.getApplication().getBaseContext(), RuntimeEnvironment.getApplication(), i);
            return new ActivityController<>(a);
        } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
    }

    public T get() { return activity; }
    public ActivityController<T> create() { return create(null); }
    public ActivityController<T> create(Bundle b) { activity.performCreate(b); return this; }
    public ActivityController<T> postCreate(Bundle b) { activity.performPostCreate(b); return this; }
    public ActivityController<T> start() { activity.performStart(); return this; }
    public ActivityController<T> restart() { activity.performRestart(); return this; }
    public ActivityController<T> resume() { activity.performResume(); return this; }
    public ActivityController<T> postResume() { return this; }
    public ActivityController<T> visible() { activity.makeVisible(); ShadowLooper.idleMainLooper(); return this; }
    public ActivityController<T> windowFocusChanged(boolean hasFocus) { activity.onWindowFocusChanged(hasFocus); return this; }
    public ActivityController<T> userLeaving() { activity.performUserLeaving(); return this; }
    public ActivityController<T> pause() { activity.performPause(); return this; }
    public ActivityController<T> saveInstanceState(Bundle outState) { return this; }
    public ActivityController<T> stop() { activity.performStop(); return this; }
    public ActivityController<T> destroy() { activity.performDestroy(); return this; }
    public ActivityController<T> newIntent(Intent i) { activity.setIntent(i); activity.performNewIntent(i); return this; }
    /** a configuration change: the same instance goes through destroy and comes back (the companion keeps no saved state) */
    public ActivityController<T> recreate() {
        activity.performPause(); activity.performStop(); activity.performDestroy();
        try {
            @SuppressWarnings("unchecked") T fresh = (T) activity.getClass().getDeclaredConstructor().newInstance();
            fresh.attach(RuntimeEnvironment.getApplication().getBaseContext(), RuntimeEnvironment.getApplication(), activity.getIntent());
            activity = fresh;
        } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
        return setup();
    }
    public ActivityController<T> setup() { return create().start().postCreate(null).resume().visible(); }
    public ActivityController<T> setup(Bundle b) { return create(b).start().postCreate(b).resume().visible(); }
}
