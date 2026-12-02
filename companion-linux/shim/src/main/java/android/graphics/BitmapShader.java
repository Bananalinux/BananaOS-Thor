package android.graphics;

public class BitmapShader extends Shader {
    final Bitmap bitmap;
    private final TileMode tx, ty;

    public BitmapShader(Bitmap bitmap, TileMode tileX, TileMode tileY) {
        if (bitmap == null) throw new IllegalArgumentException("Bitmap must be non-null");
        this.bitmap = bitmap; this.tx = tileX; this.ty = tileY;
    }

    @Override org.jetbrains.skia.Shader make(boolean filter) {
        return bitmap.image().makeShader(tx.skia, ty.skia, Canvas.sampling(filter), localSkia());
    }

    // a bitmap's pixels can change between draws: never reuse an old Skia shader
    @Override org.jetbrains.skia.Shader skia(boolean filter) { return make(filter); }
}
