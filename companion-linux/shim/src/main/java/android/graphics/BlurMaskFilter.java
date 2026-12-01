package android.graphics;

import org.jetbrains.skia.FilterBlurMode;

public class BlurMaskFilter extends MaskFilter {
    public enum Blur {
        NORMAL(FilterBlurMode.NORMAL), SOLID(FilterBlurMode.SOLID), OUTER(FilterBlurMode.OUTER), INNER(FilterBlurMode.INNER);
        final FilterBlurMode skia;
        Blur(FilterBlurMode skia) { this.skia = skia; }
    }

    /** Android's radius -> sigma: 0.57735f * radius + 0.5f (SkBlurMask::ConvertRadiusToSigma), as android_graphics_MaskFilter does */
    public BlurMaskFilter(float radius, Blur style) {
        float sigma = radius > 0 ? 0.57735f * radius + 0.5f : 0f;
        skia = org.jetbrains.skia.MaskFilter.Companion.makeBlur(style.skia, sigma, true);
    }
}
