package android.app;

import android.content.ComponentCallbacks;
import android.content.ComponentCallbacks2;
import android.content.ContextWrapper;
import android.content.res.Configuration;
import android.os.Bundle;

import java.util.ArrayList;
import java.util.List;

public class Application extends ContextWrapper implements ComponentCallbacks2 {
    public interface ActivityLifecycleCallbacks {
        void onActivityCreated(Activity activity, Bundle savedInstanceState);
        void onActivityStarted(Activity activity);
        void onActivityResumed(Activity activity);
        void onActivityPaused(Activity activity);
        void onActivityStopped(Activity activity);
        void onActivitySaveInstanceState(Activity activity, Bundle outState);
        void onActivityDestroyed(Activity activity);
    }

    private final List<ComponentCallbacks> callbacks = new ArrayList<>();
    final List<ActivityLifecycleCallbacks> lifecycle = new ArrayList<>();

    public Application() { super(null); }

    /** the host attaches the base context (android.shim.AppContext) */
    public final void attach(android.content.Context base) { attachBaseContext(base); }

    public void onCreate() {}
    public void onTerminate() {}

    @Override public void onConfigurationChanged(Configuration newConfig) { for (ComponentCallbacks c : snapshot()) c.onConfigurationChanged(newConfig); }
    @Override public void onLowMemory() { for (ComponentCallbacks c : snapshot()) c.onLowMemory(); }
    @Override public void onTrimMemory(int level) { for (ComponentCallbacks c : snapshot()) if (c instanceof ComponentCallbacks2 c2) c2.onTrimMemory(level); }

    private synchronized List<ComponentCallbacks> snapshot() { return new ArrayList<>(callbacks); }
    @Override public synchronized void registerComponentCallbacks(ComponentCallbacks callback) { callbacks.add(callback); }
    @Override public synchronized void unregisterComponentCallbacks(ComponentCallbacks callback) { callbacks.remove(callback); }
    public synchronized void registerActivityLifecycleCallbacks(ActivityLifecycleCallbacks callback) { lifecycle.add(callback); }
    public synchronized void unregisterActivityLifecycleCallbacks(ActivityLifecycleCallbacks callback) { lifecycle.remove(callback); }
    synchronized List<ActivityLifecycleCallbacks> lifecycleSnapshot() { return new ArrayList<>(lifecycle); }

    @Override public android.content.Context getApplicationContext() { return this; }
}
