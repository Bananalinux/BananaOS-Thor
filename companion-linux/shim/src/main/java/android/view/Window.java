package android.view;

import android.content.Context;
import android.graphics.drawable.Drawable;

/** android.view.Window: one decor view (a FrameLayout) whose content is what setContentView gives; see android.shim.PhoneWindow. */
public abstract class Window {
    public static final int FEATURE_NO_TITLE = 1;
    public static final int ID_ANDROID_CONTENT = 0x01020002;

    public interface Callback {
        boolean dispatchKeyEvent(KeyEvent event);
        boolean dispatchTouchEvent(MotionEvent event);
        boolean dispatchGenericMotionEvent(MotionEvent event);
        default boolean dispatchKeyShortcutEvent(KeyEvent event) { return false; }
        default boolean dispatchTrackballEvent(MotionEvent event) { return false; }
        default void onWindowFocusChanged(boolean hasFocus) {}
        default void onAttachedToWindow() {}
        default void onDetachedFromWindow() {}
        default void onContentChanged() {}
    }

    private final Context context;
    private final WindowManager.LayoutParams attrs = new WindowManager.LayoutParams();
    private Callback callback;

    public Window(Context context) { this.context = context; }

    public final Context getContext() { return context; }
    public void setCallback(Callback callback) { this.callback = callback; }
    public final Callback getCallback() { return callback; }
    public final WindowManager.LayoutParams getAttributes() { return attrs; }
    public void setAttributes(WindowManager.LayoutParams a) { attrs.copyFrom(a); }
    public void addFlags(int flags) { setFlags(flags, flags); }
    public void clearFlags(int flags) { setFlags(0, flags); }
    public void setFlags(int flags, int mask) { attrs.flags = (attrs.flags & ~mask) | (flags & mask); }
    public void setLayout(int width, int height) { attrs.width = width; attrs.height = height; }
    public void setGravity(int gravity) { attrs.gravity = gravity; }
    public void setDimAmount(float amount) { attrs.dimAmount = amount; }
    public void setType(int type) { attrs.type = type; }
    public void setSoftInputMode(int mode) { attrs.softInputMode = mode; }
    public void setWindowAnimations(int resId) { attrs.windowAnimations = resId; }
    public void setDecorFitsSystemWindows(boolean decorFitsSystemWindows) {}
    public void setNavigationBarColor(int color) {}
    public void setStatusBarColor(int color) {}
    public boolean requestFeature(int featureId) { return true; }
    public WindowInsetsController getInsetsController() { View d = peekDecorView(); return d == null ? null : d.getWindowInsetsController(); }
    public WindowManager getWindowManager() { return (WindowManager) context.getSystemService(Context.WINDOW_SERVICE); }

    public abstract View getDecorView();
    public abstract View peekDecorView();
    public abstract View getCurrentFocus();
    public abstract void setContentView(View view);
    public abstract void setContentView(View view, ViewGroup.LayoutParams params);
    public abstract void addContentView(View view, ViewGroup.LayoutParams params);
    public abstract void setBackgroundDrawable(Drawable drawable);
    public void setBackgroundDrawableResource(int resId) {}
    public abstract boolean superDispatchTouchEvent(MotionEvent event);
    public abstract boolean superDispatchKeyEvent(KeyEvent event);
    public abstract boolean superDispatchGenericMotionEvent(MotionEvent event);
    public <T extends View> T findViewById(int id) { return getDecorView().findViewById(id); }
}
