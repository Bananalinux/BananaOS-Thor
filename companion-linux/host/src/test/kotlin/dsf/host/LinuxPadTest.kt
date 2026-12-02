package dsf.host

import android.os.Looper
import android.shim.Clock
import com.jrees.wowcompanion.PadInput
import com.jrees.wowcompanion.RootPolicy
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** SDL gamepad changes through upstream's PadFeed reach a PadInput subscriber as the fork's launcher pad does. */
class LinuxPadTest {
    private var held = 0
    private var layers = ""
    private var right = -1
    private var leftVec = floatArrayOf(0f, 0f)
    private val sub = PadInput({ lt, rt, lb, rb -> layers = "$lt $rt $lb $rb" }, { _, _ -> }, { held = it }, { right = it }, {},
        { st, x, y -> if (st == 0) leftVec = floatArrayOf(x, y) })

    @After fun down() { sub.stop(); Clock.useReal() }

    @Test fun buttonsSticksAndTriggersReachThePadHub() {
        Clock.useManual(100); Looper.resetMainLooperForTest(); RootPolicy.allowed = false
        sub.start()
        val pad = LinuxPad()
        val main = Looper.getMainLooper()
        pad.button(LinuxPad.Button.SOUTH, true); pad.button(LinuxPad.Button.DPAD_LEFT, true); main.runDue()
        assertTrue(PadInput.isHeld(held, PadInput.SLOT_FACE_BOTTOM)); assertTrue(PadInput.isHeld(held, PadInput.SLOT_DPAD_LEFT))
        pad.button(LinuxPad.Button.WEST, true); main.runDue()
        assertTrue("the left face button, by position", PadInput.isHeld(held, PadInput.SLOT_FACE_LEFT))
        pad.button(LinuxPad.Button.SOUTH, false); main.runDue()
        assertTrue(!PadInput.isHeld(held, PadInput.SLOT_FACE_BOTTOM))
        pad.button(LinuxPad.Button.LEFT_SHOULDER, true); pad.axis(LinuxPad.Axis.RIGHT_TRIGGER, 30000); main.runDue()
        assertEquals("false true true false", layers)
        pad.axis(LinuxPad.Axis.RIGHTX, 32767); main.runDue()
        assertEquals("the right stick pushed right: eighth 2", 2, right)
        pad.axis(LinuxPad.Axis.LEFTY, -32767); main.runDue()
        assertEquals(-1f, leftVec[1], 0.001f)
        pad.release(); main.runDue()   // the pad went away mid-press
        assertEquals("nothing held", 0, held)
        assertEquals("false false false false", layers)
        assertEquals(-1, right)
        assertEquals(0f, leftVec[1], 0.001f)
    }
}
