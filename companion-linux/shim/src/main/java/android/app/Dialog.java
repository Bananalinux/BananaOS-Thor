package android.app;

import android.content.Context;
import android.content.DialogInterface;
import android.os.Bundle;
import android.shim.PhoneWindow;
import android.view.*;

/** android.app.Dialog: its own PhoneWindow shown over the activity on the same display. */
public class Dialog implements DialogInterface, Window.Callback, KeyEvent.Callback {
    private final Context context;
    private final PhoneWindow window;
    private boolean showing, created, cancelable = true;
    private OnDismissListener dismissListener;
    private OnCancelListener cancelListener;
    private OnShowListener showListener;

    public Dialog(Context context) { this(context, 0); }
    public Dialog(Context context, int themeResId) {
        this.context = context;
        window = new PhoneWindow(context);
        window.setCallback(this);
    }

    public final Context getContext() { return context; }
    public Window getWindow() { return window; }
    public boolean isShowing() { return showing; }
    public void setCancelable(boolean flag) { cancelable = flag; }
    public void setCanceledOnTouchOutside(boolean cancel) {}
    public void setOnDismissListener(OnDismissListener l) { dismissListener = l; }
    public void setOnCancelListener(OnCancelListener l) { cancelListener = l; }
    public void setOnShowListener(OnShowListener l) { showListener = l; }
    public void setContentView(View view) { window.setContentView(view); }
    public void setContentView(View view, ViewGroup.LayoutParams params) { window.setContentView(view, params); }
    public void setContentView(int layoutResID) { throw new UnsupportedOperationException("shim: no layout resources"); }
    public void addContentView(View view, ViewGroup.LayoutParams params) { window.addContentView(view, params); }
    public <T extends View> T findViewById(int id) { return window.findViewById(id); }
    public Display displayFor() { return context.getDisplay(); }

    protected void onCreate(Bundle savedInstanceState) {}
    protected void onStart() {}
    protected void onStop() {}
    @Override public void onContentChanged() {}

    public void create() { if (!created) { onCreate(null); created = true; } }
    public void show() {
        if (showing) return;
        create();
        onStart();
        Display d = displayFor();
        window.attach(d, d.getWidth(), d.getHeight()).setWindowFocus(true);
        showing = true;
        if (showListener != null) showListener.onShow(this);
    }
    public void hide() { window.detach(); showing = false; }
    @Override public void dismiss() {
        if (!showing) return;
        window.detach();
        showing = false;
        onStop();
        if (dismissListener != null) dismissListener.onDismiss(this);
    }
    @Override public void cancel() { if (cancelListener != null) cancelListener.onCancel(this); dismiss(); }

    @Override public boolean dispatchTouchEvent(MotionEvent ev) { return window.superDispatchTouchEvent(ev) || onTouchEvent(ev); }
    public boolean onTouchEvent(MotionEvent event) { return false; }
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (window.superDispatchKeyEvent(event)) return true;
        return event.dispatch(this, null, this);
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent ev) { return window.superDispatchGenericMotionEvent(ev); }
    @Override public boolean onKeyDown(int keyCode, KeyEvent event) { return keyCode == KeyEvent.KEYCODE_BACK; }
    @Override public boolean onKeyLongPress(int keyCode, KeyEvent event) { return false; }
    @Override public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_BACK && !event.isCanceled()) { onBackPressed(); return true; }
        return false;
    }
    @Override public boolean onKeyMultiple(int keyCode, int repeatCount, KeyEvent event) { return false; }
    public void onBackPressed() { if (cancelable) cancel(); }
}
