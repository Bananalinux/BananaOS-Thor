package android.graphics;

import org.jetbrains.skia.BlendMode;

public class PorterDuff {
    public PorterDuff() {}

    public enum Mode {
        CLEAR(BlendMode.CLEAR), SRC(BlendMode.SRC), DST(BlendMode.DST), SRC_OVER(BlendMode.SRC_OVER), DST_OVER(BlendMode.DST_OVER),
        SRC_IN(BlendMode.SRC_IN), DST_IN(BlendMode.DST_IN), SRC_OUT(BlendMode.SRC_OUT), DST_OUT(BlendMode.DST_OUT),
        SRC_ATOP(BlendMode.SRC_ATOP), DST_ATOP(BlendMode.DST_ATOP), XOR(BlendMode.XOR), DARKEN(BlendMode.DARKEN),
        LIGHTEN(BlendMode.LIGHTEN), MULTIPLY(BlendMode.MODULATE), SCREEN(BlendMode.SCREEN), ADD(BlendMode.PLUS), OVERLAY(BlendMode.OVERLAY);

        /** Skia's blend mode for this Porter-Duff mode (Android's MULTIPLY is Skia's kModulate, ADD is kPlus) */
        public final BlendMode skia;
        Mode(BlendMode skia) { this.skia = skia; }
    }
}
