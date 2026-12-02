package dsf.host

import org.junit.Assume.assumeTrue
import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.File

/**
 * The game input seam on a real X server (Xvfb standing in for the game's Xwayland): a tap at a fraction of the game's screen
 * puts the pointer there (and clicks), a relative move moves it. Skipped where Xvfb or libXtst is missing.
 */
class LinuxSinkTest {
    private fun xvfb(display: String, w: Int, h: Int): Process? {
        if (!File("/usr/bin/Xvfb").canExecute()) return null
        val p = ProcessBuilder("/usr/bin/Xvfb", display, "-screen", "0", "${w}x${h}x24", "-nolisten", "tcp").redirectErrorStream(true).start()
        Thread.sleep(800)
        return if (p.isAlive) p else null
    }

    @Test fun tapsLandAtTheirFractionOfTheGameScreen() {
        val x = xvfb(":97", 1920, 1080)
        assumeTrue("Xvfb", x != null)
        try {
            val sink = try { LinuxSink(":97") } catch (t: Throwable) { null }
            assumeTrue("libX11 / libXtst", sink != null)
            sink!!.tap(0.25f, 0.5f)
            assertEquals("479,539", sink.pointerNote())
            sink.moveBy(10, -9)
            assertEquals("489,530", sink.pointerNote())
            sink.key(36, true); sink.key(36, false)          // Return: delivered without an error
        } finally { x!!.destroy() }
    }
}
