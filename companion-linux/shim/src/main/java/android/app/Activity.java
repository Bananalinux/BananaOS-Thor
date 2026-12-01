package android.app;

import android.content.ComponentCallbacks;
import android.content.ComponentCallbacks2;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.shim.AppContext;
import android.shim.Launcher;
import android.shim.PhoneWindow;
import android.view.*;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import java.util.ArrayList;
import java.util.List;

/**
 * android.app.Activity: the lifecycle (driven by the host's ActivityThread or a test's ActivityController), one PhoneWindow
 * shown on the bottom display when visible, input routed through the window as Android's (Activity.dispatchTouchEvent first).
 */
public class Activity extends ContextThemeWrapper implements ComponentCallbacks2, Window.Callback, KeyEvent.Callback {
    public static final int RESULT_CANCELED = 0, RESULT_OK = -1, RESULT_FIRST_USER = 1;

    private Application application;
    private Intent intent;
    private PhoneWindow window;
    private boolean finishing, destroyed, resumed, started, created, visible;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final List<OnBackInvokedCallback> backCallbacks = new ArrayList<>();
    private final OnBackInvokedDispatcher backDispatcher = new OnBackInvokedDispatcher() {
        @Override public void registerOnBackInvokedCallback(int priority, OnBackInvokedCallback cb) { backCallbacks.add(0, cb); }
        @Override public void unregisterOnBackInvokedCallback(OnBackInvokedCallback cb) { backCallbacks.remove(cb); }
    };
    private static int sTaskIds = 1;
    private final int taskId = sTaskIds++;

    public Activity() { super(); }

    /** ActivityThread.performLaunchActivity's attach */
    public final void attach(Context base, Application app, Intent intent) {
        attachBaseContext(base);
        this.application = app;
        this.intent = intent == null ? new Intent() : intent;
        window = new PhoneWindow(this);
        window.setCallback(this);
    }

    public final Application getApplication() { return application; }
    @Override public Context getApplicationContext() { return application != null ? application : super.getApplicationContext(); }
    public Intent getIntent() { return intent; }
    public void setIntent(Intent newIntent) { intent = newIntent; }
    public Window getWindow() { return window; }
    public WindowManager getWindowManager() { return (WindowManager) getSystemService(WINDOW_SERVICE); }
    public final boolean isFinishing() { return finishing; }
    public final boolean isDestroyed() { return destroyed; }
    public boolean isChangingConfigurations() { return false; }
    public int getChangingConfigurations() { return 0; }
    public int getTaskId() { return taskId; }
    public boolean hasWindowFocus() { View d = window.peekDecorView(); return d != null && d.hasWindowFocus(); }
    public final boolean isResumed() { return resumed; }
    public OnBackInvokedDispatcher getOnBackInvokedDispatcher() { return backDispatcher; }
    public View getCurrentFocus() { return window.getCurrentFocus(); }
    public <T extends View> T findViewById(int id) { return window.findViewById(id); }
    public final void runOnUiThread(Runnable action) { if (Looper.getMainLooper().isCurrentThread()) action.run(); else handler.post(action); }
    public ComponentCallbacks2 self() { return this; }

    // ---- content
    public void setContentView(View view) { window.setContentView(view); }
    public void setContentView(View view, ViewGroup.LayoutParams params) { window.setContentView(view, params); }
    public void setContentView(int layoutResID) { throw new UnsupportedOperationException("shim: no layout resources"); }
    public void addContentView(View view, ViewGroup.LayoutParams params) { window.addContentView(view, params); }
    @Override public void onContentChanged() {}

    // ---- lifecycle (performX called by the driver)
    protected void onCreate(Bundle savedInstanceState) {}
    protected void onPostCreate(Bundle savedInstanceState) {}
    protected void onStart() {}
    protected void onRestart() {}
    protected void onResume() {}
    protected void onPostResume() {}
    protected void onPause() {}
    protected void onStop() {}
    protected void onDestroy() {}
    protected void onNewIntent(Intent intent) {}
    protected void onSaveInstanceState(Bundle outState) {}
    protected void onRestoreInstanceState(Bundle savedInstanceState) {}
    public void onTopResumedActivityChanged(boolean isTopResumedActivity) {}
    protected void onUserLeaveHint() {}
    public void onUserInteraction() {}
    @Override public void onWindowFocusChanged(boolean hasFocus) {}
    @Override public void onAttachedToWindow() {}
    @Override public void onDetachedFromWindow() {}

    private List<Application.ActivityLifecycleCallbacks> lifecycle() { return application == null ? new ArrayList<>() : application.lifecycleSnapshot(); }
    public final void performCreate(Bundle state) {
        onCreate(state); created = true;
        for (Application.ActivityLifecycleCallbacks c : lifecycle()) c.onActivityCreated(this, state);
    }
    public final void performPostCreate(Bundle state) { onPostCreate(state); }
    public final void performStart() {
        if (started) return;
        onStart(); started = true;
        for (Application.ActivityLifecycleCallbacks c : lifecycle()) c.onActivityStarted(this);
    }
    public final void performRestart() { onRestart(); performStart(); }
    public final void performResume() {
        if (resumed) return;
        onResume(); resumed = true;
        for (Application.ActivityLifecycleCallbacks c : lifecycle()) c.onActivityResumed(this);
        onPostResume();
        onTopResumedActivityChanged(true);
    }
    public final void performPause() {
        if (!resumed) return;
        onTopResumedActivityChanged(false);
        onPause(); resumed = false;
        for (Application.ActivityLifecycleCallbacks c : lifecycle()) c.onActivityPaused(this);
    }
    public final void performUserLeaving() { onUserInteraction(); onUserLeaveHint(); }
    public final void performStop() {
        if (!started) return;
        onStop(); started = false;
        for (Application.ActivityLifecycleCallbacks c : lifecycle()) c.onActivityStopped(this);
    }
    public final void performDestroy() {
        if (destroyed) return;
        destroyed = true;
        makeInvisible();
        onDestroy();
        for (Application.ActivityLifecycleCallbacks c : lifecycle()) c.onActivityDestroyed(this);
    }
    public final void performNewIntent(Intent i) { onNewIntent(i); }

    /** the window shown on the context's display at the display's size */
    public void makeVisible() {
        if (visible) return;
        visible = true;
        Display d = getDisplay();
        ViewRootImpl root = window.attach(d, d.getWidth(), d.getHeight());
        root.setWindowFocus(true);
        onWindowFocusChanged(true);
        onAttachedToWindow();
    }
    public void makeInvisible() {
        if (!visible) return;
        visible = false;
        window.detach();
        onDetachedFromWindow();
    }

    @Override public Display getDisplay() { Context b = getBaseContext(); return b != null ? b.getDisplay() : AppContext.current().getDisplay(); }

    public void finish() {
        if (finishing) return;
        finishing = true;
        Launcher.get().activityFinished(this);
    }
    public void finishAndRemoveTask() { finish(); }
    public void finishAffinity() { finish(); }
    public void recreate() { Launcher.get().recreate(this); }
    public void moveTaskToBack(boolean nonRoot) {}

    // ---- other activities, results, permissions
    @Override public void startActivity(Intent intent) { startActivity(intent, null); }
    @Override public void startActivity(Intent intent, Bundle options) { Launcher.get().startActivity(this, intent); }
    public void startActivityForResult(Intent intent, int requestCode) { startActivityForResult(intent, requestCode, null); }
    public void startActivityForResult(Intent intent, int requestCode, Bundle options) { Launcher.get().startActivityForResult(this, intent, requestCode); }
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {}
    /** the host delivers a result */
    public final void dispatchActivityResult(int requestCode, int resultCode, Intent data) { onActivityResult(requestCode, resultCode, data); }
    public final void setResult(int resultCode) { setResult(resultCode, null); }
    public final void setResult(int resultCode, Intent data) { Launcher.get().setResult(this, resultCode, data); }

    public final void requestPermissions(String[] permissions, int requestCode) {
        int[] results = new int[permissions.length];
        for (int i = 0; i < permissions.length; i++) results[i] = checkSelfPermission(permissions[i]) == PackageManager.PERMISSION_GRANTED ? PackageManager.PERMISSION_GRANTED : PackageManager.PERMISSION_DENIED;
        handler.post(() -> onRequestPermissionsResult(requestCode, permissions, results));
    }
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {}
    public boolean shouldShowRequestPermissionRationale(String permission) { return false; }

    // ---- input (Activity first, then the window's views, then the Activity's key callbacks)
    @Override public boolean dispatchTouchEvent(MotionEvent ev) {
        if (ev.getActionMasked() == MotionEvent.ACTION_DOWN) onUserInteraction();
        if (window.superDispatchTouchEvent(ev)) return true;
        return onTouchEvent(ev);
    }
    public boolean onTouchEvent(MotionEvent event) { return false; }
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        onUserInteraction();
        if (window.superDispatchKeyEvent(event)) return true;
        View decor = window.peekDecorView();
        return event.dispatch(this, null, decor != null ? decor : this);
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent ev) {
        onUserInteraction();
        if (window.superDispatchGenericMotionEvent(ev)) return true;
        return onGenericMotionEvent(ev);
    }
    public boolean onGenericMotionEvent(MotionEvent event) { return false; }
    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_BACK) { event.startTracking(); return true; }
        return false;
    }
    @Override public boolean onKeyLongPress(int keyCode, KeyEvent event) { return false; }
    @Override public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_BACK && !event.isCanceled()) { onBackPressed(); return true; }
        return false;
    }
    @Override public boolean onKeyMultiple(int keyCode, int repeatCount, KeyEvent event) { return false; }
    public void onBackPressed() {
        if (!backCallbacks.isEmpty()) { backCallbacks.get(0).onBackInvoked(); return; }
        finish();
    }

    // ---- memory / configuration
    @Override public void onConfigurationChanged(Configuration newConfig) {}
    @Override public void onLowMemory() {}
    @Override public void onTrimMemory(int level) {}
    @Override public void registerComponentCallbacks(ComponentCallbacks c) { getApplicationContext().registerComponentCallbacks(c); }
    @Override public void unregisterComponentCallbacks(ComponentCallbacks c) { getApplicationContext().unregisterComponentCallbacks(c); }

    @Override public Object getSystemService(String name) { return super.getSystemService(name); }
}
