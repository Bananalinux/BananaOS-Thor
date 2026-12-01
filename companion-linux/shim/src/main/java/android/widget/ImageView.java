package android.widget;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.RectF;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;

/** ImageView: a drawable scaled by its ScaleType (AOSP's configureBounds). */
public class ImageView extends android.view.View {
    public enum ScaleType { MATRIX, FIT_XY, FIT_START, FIT_CENTER, FIT_END, CENTER, CENTER_CROP, CENTER_INSIDE }

    private Drawable drawable;
    private ScaleType scaleType = ScaleType.FIT_CENTER;
    private final Matrix drawMatrix = new Matrix();
    private Matrix imageMatrix = new Matrix();
    private boolean adjustViewBounds;
    private int alpha = 255;

    protected ImageView() { super(); }
    public ImageView(Context context) { super(context); }
    public ImageView(Context context, android.util.AttributeSet attrs) { super(context); }

    public void setImageBitmap(Bitmap bm) { setImageDrawable(bm == null ? null : new BitmapDrawable(getResources(), bm)); }
    public void setImageDrawable(Drawable d) { if (drawable != null) drawable.setCallback(null); drawable = d; if (d != null) d.setCallback(this); requestLayout(); invalidate(); }
    public void setImageResource(int resId) { setImageDrawable(null); }
    public Drawable getDrawable() { return drawable; }
    public void setScaleType(ScaleType st) { if (st != scaleType) { scaleType = st; requestLayout(); invalidate(); } }
    public ScaleType getScaleType() { return scaleType; }
    public void setImageMatrix(Matrix m) { imageMatrix = new Matrix(m); invalidate(); }
    public Matrix getImageMatrix() { return imageMatrix; }
    public void setAdjustViewBounds(boolean adjust) { adjustViewBounds = adjust; requestLayout(); }
    public void setImageAlpha(int a) { alpha = a; if (drawable != null) drawable.setAlpha(a); invalidate(); }
    public void setColorFilter(int color) { if (drawable != null) drawable.setColorFilter(new android.graphics.PorterDuffColorFilter(color, android.graphics.PorterDuff.Mode.SRC_ATOP)); invalidate(); }
    public void setColorFilter(android.graphics.ColorFilter cf) { if (drawable != null) drawable.setColorFilter(cf); invalidate(); }
    public void clearColorFilter() { setColorFilter(null); }
    @Override protected boolean verifyDrawable(Drawable dr) { return dr == drawable || super.verifyDrawable(dr); }
    @Override public void onVisibilityAggregated(boolean isVisible) { super.onVisibilityAggregated(isVisible); if (drawable != null) drawable.setVisible(isVisible, false); }
    @Override public void setVisibility(int visibility) { super.setVisibility(visibility); }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int w = drawable == null ? 0 : Math.max(1, drawable.getIntrinsicWidth()), h = drawable == null ? 0 : Math.max(1, drawable.getIntrinsicHeight());
        w += getPaddingLeft() + getPaddingRight();
        h += getPaddingTop() + getPaddingBottom();
        w = Math.max(w, getSuggestedMinimumWidth());
        h = Math.max(h, getSuggestedMinimumHeight());
        setMeasuredDimension(resolveSizeAndState(w, widthMeasureSpec, 0), resolveSizeAndState(h, heightMeasureSpec, 0));
    }

    private void configureBounds() {
        if (drawable == null) return;
        int dwidth = drawable.getIntrinsicWidth(), dheight = drawable.getIntrinsicHeight();
        int vwidth = getWidth() - getPaddingLeft() - getPaddingRight(), vheight = getHeight() - getPaddingTop() - getPaddingBottom();
        boolean fits = (dwidth < 0 || vwidth == dwidth) && (dheight < 0 || vheight == dheight);
        drawMatrix.reset();
        if (dwidth <= 0 || dheight <= 0 || scaleType == ScaleType.FIT_XY) { drawable.setBounds(0, 0, vwidth, vheight); return; }
        drawable.setBounds(0, 0, dwidth, dheight);
        if (scaleType == ScaleType.MATRIX) { drawMatrix.set(imageMatrix); return; }
        if (fits) return;
        if (scaleType == ScaleType.CENTER) { drawMatrix.setTranslate(Math.round((vwidth - dwidth) * 0.5f), Math.round((vheight - dheight) * 0.5f)); return; }
        if (scaleType == ScaleType.CENTER_CROP) {
            float scale, dx = 0, dy = 0;
            if (dwidth * vheight > vwidth * dheight) { scale = (float) vheight / dheight; dx = (vwidth - dwidth * scale) * 0.5f; }
            else { scale = (float) vwidth / dwidth; dy = (vheight - dheight * scale) * 0.5f; }
            drawMatrix.setScale(scale, scale); drawMatrix.postTranslate(Math.round(dx), Math.round(dy));
            return;
        }
        if (scaleType == ScaleType.CENTER_INSIDE) {
            float scale = (dwidth <= vwidth && dheight <= vheight) ? 1.0f : Math.min((float) vwidth / dwidth, (float) vheight / dheight);
            float dx = Math.round((vwidth - dwidth * scale) * 0.5f), dy = Math.round((vheight - dheight * scale) * 0.5f);
            drawMatrix.setScale(scale, scale); drawMatrix.postTranslate(dx, dy);
            return;
        }
        Matrix.ScaleToFit stf = switch (scaleType) { case FIT_START -> Matrix.ScaleToFit.START; case FIT_END -> Matrix.ScaleToFit.END; default -> Matrix.ScaleToFit.CENTER; };
        drawMatrix.setRectToRect(new RectF(0, 0, dwidth, dheight), new RectF(0, 0, vwidth, vheight), stf);
    }

    @Override protected void onDraw(Canvas canvas) {
        if (drawable == null) return;
        configureBounds();
        int save = canvas.save();
        canvas.clipRect(getScrollX() + getPaddingLeft(), getScrollY() + getPaddingTop(), getScrollX() + getWidth() - getPaddingRight(), getScrollY() + getHeight() - getPaddingBottom());
        canvas.translate(getPaddingLeft(), getPaddingTop());
        if (!drawMatrix.isIdentity()) canvas.concat(drawMatrix);
        drawable.draw(canvas);
        canvas.restoreToCount(save);
    }
}
