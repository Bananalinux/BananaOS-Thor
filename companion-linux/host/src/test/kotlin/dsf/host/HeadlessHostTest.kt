package dsf.host

import org.jetbrains.skia.Bitmap
import org.jetbrains.skia.Image
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

/**
 * The Linux host brings upstream's CompanionHost up with no window and no game: it must lay out and draw frames, and the start
 * screen must show (not a blank frame): the "Menu" button's gold frame at the bottom left, as on the Thor under Android.
 */
class HeadlessHostTest {
    @Test fun theCompanionStartsAndDrawsItsStartScreen() {
        val data = Files.createTempDirectory("dsf-host").toFile()
        System.setProperty("dsf.data", data.path)
        val shot = File(data, "start.png")
        run(headless = true, shot = shot, seconds = 2.0, fullscreen = false, input = false)
        // the start screen animates (its spark): invalidates reach the window and frames keep coming
        assertTrue("frames drawn: $lastFrames", lastFrames > 20)
        val img = Image.makeFromEncoded(shot.readBytes())
        val bmp = Bitmap.makeFromImage(img)
        assertTrue("1240 x 1080", img.width == 1240 && img.height == 1080)
        // the Menu button's border (Theme gold) somewhere in the bottom-left corner
        var gold = 0
        for (y in 900 until 1060) for (x in 20 until 280) {
            val c = bmp.getColor(x, y)
            val r = (c shr 16) and 0xFF; val g = (c shr 8) and 0xFF; val b = c and 0xFF
            if (r > 200 && g > 160 && b < 80) gold++
        }
        assertTrue("the Menu button's gold ($gold px)", gold > 200)
    }
}
