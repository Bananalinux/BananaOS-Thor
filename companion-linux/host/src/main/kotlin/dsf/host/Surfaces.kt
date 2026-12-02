package dsf.host

import android.view.ViewRootImpl
import org.jetbrains.skia.Bitmap
import org.jetbrains.skia.Canvas
import org.jetbrains.skia.ColorAlphaType
import org.jetbrains.skia.ImageInfo
import org.jetbrains.skia.SurfaceProps

/** A frame buffer in memory (Skia raster, BGRA): what the SDL window uploads, and what headless runs save. */
class RasterSurface(var width: Int, var height: Int, private val present: (RasterSurface) -> Unit) : ViewRootImpl.Surface {
    var bitmap: Bitmap = alloc(width, height)
        private set
    private var canvas: Canvas? = null
    var frames = 0
        private set

    private fun alloc(w: Int, h: Int) = Bitmap().also { it.allocPixels(ImageInfo.makeN32(w, h, ColorAlphaType.PREMUL)) }

    fun resize(w: Int, h: Int) {
        if (w == width && h == height) return
        width = w; height = h
        bitmap.close(); bitmap = alloc(w, h)
    }

    override fun beginFrame(): Canvas { val c = Canvas(bitmap, SurfaceProps()); canvas = c; return c }

    override fun endFrame() {
        canvas?.close(); canvas = null
        frames++
        bitmap.notifyPixelsChanged()
        present(this)
    }

    /** the last frame as PNG bytes */
    fun png(): ByteArray = org.jetbrains.skia.Image.makeFromBitmap(bitmap).use { img ->
        img.encodeToData(org.jetbrains.skia.EncodedImageFormat.PNG, 100)!!.bytes
    }
}
