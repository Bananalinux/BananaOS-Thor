package android.graphics;

/** android.graphics.Shader: the Skia shader is made when drawn, with the local matrix as it is then. */
public class Shader {
    public enum TileMode {
        CLAMP(org.jetbrains.skia.FilterTileMode.CLAMP), REPEAT(org.jetbrains.skia.FilterTileMode.REPEAT),
        MIRROR(org.jetbrains.skia.FilterTileMode.MIRROR), DECAL(org.jetbrains.skia.FilterTileMode.DECAL);
        final org.jetbrains.skia.FilterTileMode skia;
        TileMode(org.jetbrains.skia.FilterTileMode skia) { this.skia = skia; }
    }

    private Matrix localMatrix;
    private org.jetbrains.skia.Shader cached;
    private boolean cachedFilter;

    public Shader() {}

    public boolean getLocalMatrix(Matrix localM) {
        if (localMatrix == null || localMatrix.isIdentity()) { localM.reset(); return false; }
        localM.set(localMatrix);
        return true;
    }

    public void setLocalMatrix(Matrix localM) {
        localMatrix = (localM == null || localM.isIdentity()) ? null : new Matrix(localM);
        cached = null;
    }

    org.jetbrains.skia.Matrix33 localSkia() { return localMatrix == null ? null : localMatrix.toSkia(); }

    /** the Skia shader for a paint that filters bitmaps or not */
    org.jetbrains.skia.Shader skia(boolean filter) {
        if (cached == null || cachedFilter != filter) { cached = make(filter); cachedFilter = filter; }
        return cached;
    }

    org.jetbrains.skia.Shader make(boolean filter) { return org.jetbrains.skia.Shader.Companion.makeEmpty(); }
}
