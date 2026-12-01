package android.graphics.drawable;

import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.graphics.Shader;

/** GradientDrawable: rectangle / oval / line with a solid or linear-gradient fill, corner radii and a stroke (the companion's uses). */
public class GradientDrawable extends Drawable {
    public static final int RECTANGLE = 0, OVAL = 1, LINE = 2, RING = 3;
    public static final int LINEAR_GRADIENT = 0, RADIAL_GRADIENT = 1, SWEEP_GRADIENT = 2;
    public enum Orientation { TOP_BOTTOM, TR_BL, RIGHT_LEFT, BR_TL, BOTTOM_TOP, BL_TR, LEFT_RIGHT, TL_BR }

    private int shape = RECTANGLE;
    private ColorStateList solid;
    private int[] colors;
    private Orientation orientation = Orientation.TOP_BOTTOM;
    private float radius;
    private float[] radii;
    private int strokeWidth = -1;
    private int strokeColor;
    private float dashWidth, dashGap;
    private int alpha = 255;
    private ColorFilter filter;
    private int width = -1, height = -1;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG);

    public GradientDrawable() {}
    public GradientDrawable(Orientation orientation, int[] colors) { this.orientation = orientation; this.colors = colors; }

    public void setShape(int shape) { this.shape = shape; invalidateSelf(); }
    public int getShape() { return shape; }
    public void setColor(int argb) { solid = ColorStateList.valueOf(argb); colors = null; invalidateSelf(); }
    public void setColor(ColorStateList c) { solid = c; colors = null; invalidateSelf(); }
    public ColorStateList getColor() { return solid; }
    public void setColors(int[] colors) { this.colors = colors; solid = null; invalidateSelf(); }
    public int[] getColors() { return colors; }
    public void setOrientation(Orientation o) { orientation = o; invalidateSelf(); }
    public Orientation getOrientation() { return orientation; }
    public void setGradientType(int t) {}
    public void setCornerRadius(float r) { radius = r; radii = null; invalidateSelf(); }
    public float getCornerRadius() { return radius; }
    public void setCornerRadii(float[] r) { radii = r; invalidateSelf(); }
    public void setStroke(int width, int color) { setStroke(width, color, 0, 0); }
    public void setStroke(int width, int color, float dashWidth, float dashGap) {
        strokeWidth = width; strokeColor = color; this.dashWidth = dashWidth; this.dashGap = dashGap; invalidateSelf();
    }
    public void setSize(int w, int h) { width = w; height = h; }
    @Override public int getIntrinsicWidth() { return width; }
    @Override public int getIntrinsicHeight() { return height; }
    @Override public int getAlpha() { return alpha; }
    @Override public void setAlpha(int a) { alpha = a; invalidateSelf(); }
    @Override public void setColorFilter(ColorFilter cf) { filter = cf; invalidateSelf(); }
    @Override public ColorFilter getColorFilter() { return filter; }
    @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }

    private static int modulate(int color, int alpha) { int a = (color >>> 24) * (alpha + (alpha >> 7)) >> 8; return (color & 0xFFFFFF) | (a << 24); }

    @Override public void draw(Canvas canvas) {
        RectF r = new RectF(getBounds());
        boolean haveStroke = strokeWidth > 0;
        if (haveStroke) { float h = strokeWidth * 0.5f; r.inset(h, h); }
        fill.setColorFilter(filter);
        fill.setShader(null);
        if (colors != null) {
            float x0, y0, x1, y1;
            switch (orientation) {
                case TOP_BOTTOM: x0 = r.left; y0 = r.top; x1 = x0; y1 = r.bottom; break;
                case TR_BL: x0 = r.right; y0 = r.top; x1 = r.left; y1 = r.bottom; break;
                case RIGHT_LEFT: x0 = r.right; y0 = r.top; x1 = r.left; y1 = y0; break;
                case BR_TL: x0 = r.right; y0 = r.bottom; x1 = r.left; y1 = r.top; break;
                case BOTTOM_TOP: x0 = r.left; y0 = r.bottom; x1 = x0; y1 = r.top; break;
                case BL_TR: x0 = r.left; y0 = r.bottom; x1 = r.right; y1 = r.top; break;
                case LEFT_RIGHT: x0 = r.left; y0 = r.top; x1 = r.right; y1 = y0; break;
                default: x0 = r.left; y0 = r.top; x1 = r.right; y1 = r.bottom; break;
            }
            fill.setShader(new LinearGradient(x0, y0, x1, y1, colors, null, Shader.TileMode.CLAMP));
            fill.setColor(modulate(0xFF000000, alpha));
        } else fill.setColor(modulate(solid == null ? 0 : solid.getDefaultColor(), alpha));
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(strokeWidth);
        stroke.setColor(modulate(strokeColor, alpha));
        stroke.setColorFilter(filter);
        if (dashWidth > 0) stroke.setPathEffect(new android.graphics.DashPathEffect(new float[]{dashWidth, dashGap}, 0));
        switch (shape) {
            case OVAL:
                canvas.drawOval(r, fill);
                if (haveStroke) canvas.drawOval(r, stroke);
                break;
            case LINE: {
                float y = r.centerY();
                if (haveStroke) canvas.drawLine(r.left, y, r.right, y, stroke);
                break;
            }
            default:
                if (radii != null) {
                    Path p = new Path();
                    p.addRoundRect(r, radii, Path.Direction.CW);
                    canvas.drawPath(p, fill);
                    if (haveStroke) canvas.drawPath(p, stroke);
                } else if (radius > 0f) {
                    float rad = Math.min(radius, Math.min(r.width(), r.height()) * 0.5f);
                    canvas.drawRoundRect(r, rad, rad, fill);
                    if (haveStroke) canvas.drawRoundRect(r, rad, rad, stroke);
                } else {
                    if ((fill.getColor() >>> 24) != 0 || filter != null || fill.getShader() != null) canvas.drawRect(r, fill);
                    if (haveStroke) canvas.drawRect(r, stroke);
                }
        }
    }

    @Override public void getOutline(android.graphics.Outline outline) {
        if (shape == OVAL) outline.setOval(getBounds());
        else outline.setRoundRect(getBounds(), radius);
        outline.setAlpha(alpha / 255f);
    }
}
