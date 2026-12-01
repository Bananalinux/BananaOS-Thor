package android.graphics.drawable;

import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Outline;
import android.graphics.PixelFormat;
import android.graphics.Rect;

import java.lang.ref.WeakReference;

public abstract class Drawable {
    public interface Callback {
        void invalidateDrawable(Drawable who);
        void scheduleDrawable(Drawable who, Runnable what, long when);
        void unscheduleDrawable(Drawable who, Runnable what);
    }
    public static abstract class ConstantState {
        public abstract Drawable newDrawable();
        public Drawable newDrawable(android.content.res.Resources res) { return newDrawable(); }
        public int getChangingConfigurations() { return 0; }
    }

    private final Rect bounds = new Rect();
    private int[] state = new int[0];
    private boolean visible = true;
    private int level;
    private WeakReference<Callback> callback;

    public Drawable() {}

    public abstract void draw(Canvas canvas);
    public abstract void setAlpha(int alpha);
    public int getAlpha() { return 0xFF; }
    public abstract void setColorFilter(ColorFilter colorFilter);
    public ColorFilter getColorFilter() { return null; }
    public void setColorFilter(int color, android.graphics.PorterDuff.Mode mode) { setColorFilter(new android.graphics.PorterDuffColorFilter(color, mode)); }
    public void clearColorFilter() { setColorFilter(null); }
    public void setTint(int tint) { setColorFilter(new android.graphics.PorterDuffColorFilter(tint, android.graphics.PorterDuff.Mode.SRC_IN)); }
    @Deprecated public abstract int getOpacity();

    public void setBounds(int left, int top, int right, int bottom) {
        if (bounds.left != left || bounds.top != top || bounds.right != right || bounds.bottom != bottom) {
            bounds.set(left, top, right, bottom);
            onBoundsChange(bounds);
        }
    }
    public void setBounds(Rect b) { setBounds(b.left, b.top, b.right, b.bottom); }
    public final Rect getBounds() { return bounds; }
    public final void copyBounds(Rect out) { out.set(bounds); }
    public final Rect copyBounds() { return new Rect(bounds); }
    protected void onBoundsChange(Rect bounds) {}
    public Rect getDirtyBounds() { return getBounds(); }

    public int getIntrinsicWidth() { return -1; }
    public int getIntrinsicHeight() { return -1; }
    public int getMinimumWidth() { int w = getIntrinsicWidth(); return Math.max(w, 0); }
    public int getMinimumHeight() { int h = getIntrinsicHeight(); return Math.max(h, 0); }
    public boolean getPadding(Rect padding) { padding.set(0, 0, 0, 0); return false; }
    public void getOutline(Outline outline) { outline.setRect(getBounds()); outline.setAlpha(0); }

    public boolean isStateful() { return false; }
    public boolean setState(int[] stateSet) { if (!java.util.Arrays.equals(state, stateSet)) { state = stateSet; return onStateChange(stateSet); } return false; }
    public int[] getState() { return state; }
    protected boolean onStateChange(int[] state) { return false; }
    public void jumpToCurrentState() {}
    public Drawable getCurrent() { return this; }
    public final boolean setLevel(int level) { if (this.level != level) { this.level = level; return onLevelChange(level); } return false; }
    public final int getLevel() { return level; }
    protected boolean onLevelChange(int level) { return false; }
    public boolean setVisible(boolean visible, boolean restart) { boolean changed = this.visible != visible; this.visible = visible; if (changed) invalidateSelf(); return changed; }
    public final boolean isVisible() { return visible; }
    public Drawable mutate() { return this; }
    public ConstantState getConstantState() { return null; }
    public void setDither(boolean dither) {}
    public void setFilterBitmap(boolean filter) {}
    public void setAutoMirrored(boolean mirrored) {}

    public final void setCallback(Callback cb) { callback = cb == null ? null : new WeakReference<>(cb); }
    public Callback getCallback() { return callback == null ? null : callback.get(); }
    public void invalidateSelf() { Callback cb = getCallback(); if (cb != null) cb.invalidateDrawable(this); }
    public void scheduleSelf(Runnable what, long when) { Callback cb = getCallback(); if (cb != null) cb.scheduleDrawable(this, what, when); }
    public void unscheduleSelf(Runnable what) { Callback cb = getCallback(); if (cb != null) cb.unscheduleDrawable(this, what); }

    public static int resolveOpacity(int op1, int op2) {
        if (op1 == op2) return op1;
        if (op1 == PixelFormat.UNKNOWN || op2 == PixelFormat.UNKNOWN) return PixelFormat.UNKNOWN;
        if (op1 == PixelFormat.TRANSLUCENT || op2 == PixelFormat.TRANSLUCENT) return PixelFormat.TRANSLUCENT;
        if (op1 == PixelFormat.TRANSPARENT || op2 == PixelFormat.TRANSPARENT) return PixelFormat.TRANSPARENT;
        return PixelFormat.OPAQUE;
    }
}
