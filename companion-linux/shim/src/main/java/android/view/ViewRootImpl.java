package android.view;

import android.content.Context;
import android.graphics.Canvas;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

/**
 * The root of one window's view tree (AOSP's ViewRootImpl): attaches the tree, runs traversals on the Choreographer (measure at
 * the window's size, layout, global-layout listeners, then a draw into the window's surface when it has one) and feeds input in.
 * The Linux host gives it a Surface (host/: an SDL window through Skia); headless (tests) it draws nothing by itself.
 */
public final class ViewRootImpl implements ViewParent {
    /** where a frame goes: begin returns a Skia canvas for the whole window, end presents it */
    public interface Surface {
        org.jetbrains.skia.Canvas beginFrame();
        void endFrame();
    }

    final Context context;
    final Display display;
    View mView;
    final View.AttachInfo attachInfo;
    int width, height, windowLeft, windowTop;
    private boolean traversalScheduled, layoutRequested = true, drawRequested;
    private Surface surface;
    final WindowInsetsController insetsController = new SimpleInsetsController();
    private final Runnable traversal = this::doTraversal;

    public ViewRootImpl(Context context, Display display) {
        this.context = context;
        this.display = display;
        this.attachInfo = new View.AttachInfo(this, new Handler(Looper.getMainLooper()));
    }

    public View getView() { return mView; }
    public int getWidth() { return width; }
    public int getHeight() { return height; }

    public void setView(View view, int width, int height) {
        this.width = width; this.height = height;
        mView = view;
        view.assignParent(this);
        view.dispatchAttachedToWindow(attachInfo, View.VISIBLE);
        requestLayout();
    }

    public void removeView() {
        if (mView == null) return;
        mView.dispatchDetachedFromWindow();
        mView.assignParent(null);
        mView = null;
    }

    public void setSurface(Surface s) { surface = s; scheduleDraw(); }
    public void setWindowPosition(int left, int top) { windowLeft = left; windowTop = top; }

    public void resize(int w, int h) {
        if (w == width && h == height) return;
        width = w; height = h;
        requestLayout();
    }

    public void setWindowVisibility(int visibility) {
        if (attachInfo.windowVisibility == visibility) return;
        attachInfo.windowVisibility = visibility;
        if (mView != null) {
            mView.dispatchWindowVisibilityChanged(visibility);
            mView.dispatchVisibilityAggregated(visibility == View.VISIBLE);
        }
        if (visibility == View.VISIBLE) scheduleDraw();
    }

    public void setWindowFocus(boolean focus) {
        attachInfo.hasWindowFocus = focus;
        if (mView != null) mView.dispatchWindowFocusChanged(focus);
        for (ViewTreeObserver.OnWindowFocusChangeListener l : attachInfo.treeObserver.windowFocus) l.onWindowFocusChanged(focus);
    }

    @Override public void requestLayout() { layoutRequested = true; scheduleTraversals(); }
    @Override public boolean isLayoutRequested() { return layoutRequested; }
    @Override public void requestDisallowInterceptTouchEvent(boolean disallowIntercept) {}
    @Override public ViewParent getParent() { return null; }
    @Override public void onDescendantInvalidated(View child, View target) { scheduleDraw(); }
    @Override public void invalidateChild(View child, android.graphics.Rect r) { scheduleDraw(); }

    void scheduleDraw() { drawRequested = true; scheduleTraversals(); }

    private void scheduleTraversals() {
        if (traversalScheduled) return;
        traversalScheduled = true;
        Choreographer.getInstance().postCallback(Choreographer.CALLBACK_TRAVERSAL, traversal, null);
    }

    /** the traversal now (tests and the host's first frame) */
    public void doTraversal() {
        traversalScheduled = false;
        if (mView == null) return;
        if (layoutRequested || mView.isLayoutRequested() || mView.getMeasuredWidth() != width || mView.getMeasuredHeight() != height) {
            layoutRequested = false;
            mView.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
            mView.layout(0, 0, mView.getMeasuredWidth(), mView.getMeasuredHeight());
            attachInfo.treeObserver.dispatchOnGlobalLayout();
            drawRequested = true;
        }
        if (drawRequested && surface != null && attachInfo.windowVisibility == View.VISIBLE) {
            if (attachInfo.treeObserver.dispatchOnPreDraw()) { scheduleDraw(); return; }
            drawRequested = false;
            draw();
        }
    }

    private void draw() {
        org.jetbrains.skia.Canvas sc = surface.beginFrame();
        if (sc == null) return;
        attachInfo.drawingTime = SystemClock.uptimeMillis();
        Canvas c = new Canvas(sc, width, height);
        int save = sc.save();
        try {
            sc.clear(0xFF000000);
            mView.draw(c);
            attachInfo.treeObserver.dispatchOnDraw();
        } finally {
            sc.restoreToCount(save);
            attachInfo.drawingTime = 0;
            surface.endFrame();
        }
    }

    public boolean dispatchTouch(MotionEvent e) {
        if (mView == null) return false;
        attachInfo.inTouchMode = true;
        return mView.dispatchTouchEvent(e);
    }
    public boolean dispatchKey(KeyEvent e) { return mView != null && mView.dispatchKeyEvent(e); }
    public boolean dispatchGeneric(MotionEvent e) { return mView != null && mView.dispatchGenericMotionEvent(e); }

    static final class SimpleInsetsController implements WindowInsetsController {
        private int behavior;
        @Override public void hide(int types) {}
        @Override public void show(int types) {}
        @Override public int getSystemBarsBehavior() { return behavior; }
        @Override public void setSystemBarsBehavior(int b) { behavior = b; }
    }
}
