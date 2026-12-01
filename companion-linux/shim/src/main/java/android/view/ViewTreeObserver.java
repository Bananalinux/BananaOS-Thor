package android.view;

import java.util.concurrent.CopyOnWriteArrayList;

public final class ViewTreeObserver {
    public interface OnGlobalLayoutListener { void onGlobalLayout(); }
    public interface OnPreDrawListener { boolean onPreDraw(); }
    public interface OnDrawListener { void onDraw(); }
    public interface OnTouchModeChangeListener { void onTouchModeChanged(boolean isInTouchMode); }
    public interface OnGlobalFocusChangeListener { void onGlobalFocusChanged(View oldFocus, View newFocus); }
    public interface OnWindowFocusChangeListener { void onWindowFocusChanged(boolean hasFocus); }
    public interface OnScrollChangedListener { void onScrollChanged(); }

    final CopyOnWriteArrayList<OnGlobalLayoutListener> globalLayout = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnPreDrawListener> preDraw = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnDrawListener> draw = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnTouchModeChangeListener> touchMode = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnWindowFocusChangeListener> windowFocus = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnScrollChangedListener> scroll = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnGlobalFocusChangeListener> globalFocus = new CopyOnWriteArrayList<>();

    ViewTreeObserver() {}

    public boolean isAlive() { return true; }
    public void addOnGlobalLayoutListener(OnGlobalLayoutListener l) { globalLayout.add(l); }
    public void removeOnGlobalLayoutListener(OnGlobalLayoutListener l) { globalLayout.remove(l); }
    @Deprecated public void removeGlobalOnLayoutListener(OnGlobalLayoutListener l) { globalLayout.remove(l); }
    public void addOnPreDrawListener(OnPreDrawListener l) { preDraw.add(l); }
    public void removeOnPreDrawListener(OnPreDrawListener l) { preDraw.remove(l); }
    public void addOnDrawListener(OnDrawListener l) { draw.add(l); }
    public void removeOnDrawListener(OnDrawListener l) { draw.remove(l); }
    public void addOnTouchModeChangeListener(OnTouchModeChangeListener l) { touchMode.add(l); }
    public void removeOnTouchModeChangeListener(OnTouchModeChangeListener l) { touchMode.remove(l); }
    public void addOnWindowFocusChangeListener(OnWindowFocusChangeListener l) { windowFocus.add(l); }
    public void removeOnWindowFocusChangeListener(OnWindowFocusChangeListener l) { windowFocus.remove(l); }
    public void addOnScrollChangedListener(OnScrollChangedListener l) { scroll.add(l); }
    public void removeOnScrollChangedListener(OnScrollChangedListener l) { scroll.remove(l); }
    public void addOnGlobalFocusChangeListener(OnGlobalFocusChangeListener l) { globalFocus.add(l); }
    public void removeOnGlobalFocusChangeListener(OnGlobalFocusChangeListener l) { globalFocus.remove(l); }

    public void dispatchOnGlobalLayout() { for (OnGlobalLayoutListener l : globalLayout) l.onGlobalLayout(); }
    public boolean dispatchOnPreDraw() { boolean cancel = false; for (OnPreDrawListener l : preDraw) cancel |= !l.onPreDraw(); return cancel; }
    public void dispatchOnDraw() { for (OnDrawListener l : draw) l.onDraw(); }
    void merge(ViewTreeObserver o) {
        globalLayout.addAll(o.globalLayout); preDraw.addAll(o.preDraw); draw.addAll(o.draw); touchMode.addAll(o.touchMode);
        windowFocus.addAll(o.windowFocus); scroll.addAll(o.scroll); globalFocus.addAll(o.globalFocus);
    }
}
