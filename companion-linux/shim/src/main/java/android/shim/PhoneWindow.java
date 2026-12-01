package android.shim;

import android.content.Context;
import android.graphics.drawable.Drawable;
import android.view.*;
import android.widget.FrameLayout;

/** The Linux port's Window: a decor FrameLayout (the window background) holding the content FrameLayout. */
public class PhoneWindow extends Window {
    private final DecorView decor;
    private final FrameLayout content;
    private ViewRootImpl root;

    /** the decor: hands touch and keys to the window's callback first (the Activity), as Android's DecorView */
    final class DecorView extends FrameLayout {
        DecorView(Context c) { super(c); }
        @Override public boolean dispatchTouchEvent(MotionEvent ev) {
            Window.Callback cb = getCallback();
            return cb != null ? cb.dispatchTouchEvent(ev) : super.dispatchTouchEvent(ev);
        }
        @Override public boolean dispatchKeyEvent(KeyEvent event) {
            Window.Callback cb = getCallback();
            return cb != null ? cb.dispatchKeyEvent(event) : super.dispatchKeyEvent(event);
        }
        @Override public boolean dispatchGenericMotionEvent(MotionEvent ev) {
            Window.Callback cb = getCallback();
            return cb != null ? cb.dispatchGenericMotionEvent(ev) : super.dispatchGenericMotionEvent(ev);
        }
        boolean superTouch(MotionEvent ev) { return super.dispatchTouchEvent(ev); }
        boolean superKey(KeyEvent ev) { return super.dispatchKeyEvent(ev); }
        boolean superGeneric(MotionEvent ev) { return super.dispatchGenericMotionEvent(ev); }
    }

    public PhoneWindow(Context context) {
        super(context);
        decor = new DecorView(context);
        content = new FrameLayout(context);
        content.setId(ID_ANDROID_CONTENT);
        decor.addView(content, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
    }

    @Override public View getDecorView() { return decor; }
    @Override public View peekDecorView() { return decor; }
    @Override public View getCurrentFocus() { return decor.findFocus(); }
    @Override public void setContentView(View view) { setContentView(view, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)); }
    @Override public void setContentView(View view, ViewGroup.LayoutParams params) {
        content.removeAllViews();
        content.addView(view, params);
        Window.Callback cb = getCallback();
        if (cb != null) cb.onContentChanged();
    }
    @Override public void addContentView(View view, ViewGroup.LayoutParams params) { content.addView(view, params); }
    @Override public void setBackgroundDrawable(Drawable drawable) { decor.setBackground(drawable); }
    @Override public boolean superDispatchTouchEvent(MotionEvent event) { return decor.superTouch(event); }
    @Override public boolean superDispatchKeyEvent(KeyEvent event) { return decor.superKey(event); }
    @Override public boolean superDispatchGenericMotionEvent(MotionEvent event) { return decor.superGeneric(event); }

    /** shows the window on a display at its size (the Activity's makeVisible / a Dialog's show) */
    public ViewRootImpl attach(Display display, int width, int height) {
        if (root == null) {
            root = new ViewRootImpl(getContext(), display);
            root.setView(decor, width, height);
            WindowHost.get().windowAdded(this, root);
        }
        return root;
    }

    public void detach() {
        if (root != null) { WindowHost.get().windowRemoved(this, root); root.removeView(); root = null; }
    }

    public ViewRootImpl root() { return root; }
}
