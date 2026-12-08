// Compile-only stand-in (tests/build.sh; never packaged): frameworks/base lineage-24.0
// core/java/android/window/TaskFpsCallback.java (a system API since Android 13; registered with
// WindowManager.registerTaskFpsCallback, which needs ACCESS_FPS_COUNTER)
package android.window;

public abstract class TaskFpsCallback {
    public abstract void onFpsReported(float fps);
}
