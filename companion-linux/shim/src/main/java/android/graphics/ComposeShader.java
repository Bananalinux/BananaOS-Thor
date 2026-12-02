package android.graphics;

public class ComposeShader extends Shader {
    private final Shader dst, src;
    private final PorterDuff.Mode mode;

    public ComposeShader(Shader shaderA, Shader shaderB, PorterDuff.Mode mode) {
        if (shaderA == null || shaderB == null) throw new IllegalArgumentException("Shader parameters must not be null");
        this.dst = shaderA; this.src = shaderB; this.mode = mode;
    }
    public ComposeShader(Shader shaderA, Shader shaderB, Xfermode mode) { this(shaderA, shaderB, ((PorterDuffXfermode) mode).mode); }

    @Override org.jetbrains.skia.Shader make(boolean filter) {
        org.jetbrains.skia.Shader s = org.jetbrains.skia.Shader.Companion.makeBlend(mode.skia, dst.skia(filter), src.skia(filter));
        org.jetbrains.skia.Matrix33 lm = localSkia();
        return lm == null ? s : s.makeWithLocalMatrix(lm);
    }

    @Override org.jetbrains.skia.Shader skia(boolean filter) { return make(filter); }
}
