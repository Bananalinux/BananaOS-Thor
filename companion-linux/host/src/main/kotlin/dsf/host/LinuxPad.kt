package dsf.host

import android.os.SystemClock
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import com.jrees.wowcompanion.PadFeed
import com.jrees.wowcompanion.PadInput

/**
 * THE CONTROLLER ON LINUX. DS-Forever's fork has no root either: its launcher hands upstream's [PadFeed] a copy of every pad
 * event, and PadFeed turns them into what PadHub's subscribers (the wheels, Home's keys, Cast's layers) read. Here SDL3's gamepad
 * API is that launcher: it reads the pad without grabbing it (the game, under Wine, gets every press as well), even while the
 * game's window has the focus, and each change becomes the Android KeyEvent / joystick MotionEvent the launcher would pass on.
 *
 * Buttons by POSITION (SDL's south/east/west/north are physical places): south = A (face bottom), east = B (face right), and the
 * left / top buttons go to whichever of BUTTON_X / BUTTON_Y PadFeed puts at that place (PadInput.FACE_307_IS_LEFT).
 */
class LinuxPad(private val feedKey: (KeyEvent) -> Unit = PadFeed::key, private val feedMotion: (MotionEvent) -> Unit = PadFeed::motion) {
    enum class Button { SOUTH, EAST, WEST, NORTH, BACK, START, LEFT_STICK, RIGHT_STICK, LEFT_SHOULDER, RIGHT_SHOULDER, DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT }
    enum class Axis { LEFTX, LEFTY, RIGHTX, RIGHTY, LEFT_TRIGGER, RIGHT_TRIGGER }

    private val axes = FloatArray(Axis.values().size)
    private val held = HashSet<Button>()

    fun button(b: Button, down: Boolean) {
        if (down) held.add(b) else held.remove(b)
        val code = keycode(b)
        val now = SystemClock.uptimeMillis()
        feedKey(KeyEvent(now, now, if (down) KeyEvent.ACTION_DOWN else KeyEvent.ACTION_UP, code, 0, 0, -1, 0, 0,
            InputDevice.SOURCE_GAMEPAD or InputDevice.SOURCE_JOYSTICK))
    }

    /** [raw]: SDL's -32768..32767 (sticks, y down positive like evdev) or 0..32767 (triggers) */
    fun axis(a: Axis, raw: Int) {
        axes[a.ordinal] = (raw / 32767f).coerceIn(-1f, 1f)
        val c = MotionEvent.PointerCoords()
        c.setAxisValue(MotionEvent.AXIS_X, axes[Axis.LEFTX.ordinal])
        c.setAxisValue(MotionEvent.AXIS_Y, axes[Axis.LEFTY.ordinal])
        c.setAxisValue(MotionEvent.AXIS_Z, axes[Axis.RIGHTX.ordinal])
        c.setAxisValue(MotionEvent.AXIS_RZ, axes[Axis.RIGHTY.ordinal])
        c.setAxisValue(MotionEvent.AXIS_LTRIGGER, axes[Axis.LEFT_TRIGGER.ordinal])
        c.setAxisValue(MotionEvent.AXIS_RTRIGGER, axes[Axis.RIGHT_TRIGGER.ordinal])
        val p = MotionEvent.PointerProperties().apply { id = 0; toolType = MotionEvent.TOOL_TYPE_UNKNOWN }
        val now = SystemClock.uptimeMillis()
        val e = MotionEvent.obtain(now, now, MotionEvent.ACTION_MOVE, 1, arrayOf(p), arrayOf(c), 0, 0, 1f, 1f, -1, 0, InputDevice.SOURCE_JOYSTICK, 0)
        try { feedMotion(e) } finally { e.recycle() }
    }

    /** the pad went away: every held button up and both sticks and triggers at rest */
    fun release() {
        for (b in held.toList()) button(b, false)
        if (axes.any { it != 0f }) { axes.fill(0f); axis(Axis.LEFTX, 0) }
    }

    companion object {
        fun keycode(b: Button): Int = when (b) {
            Button.SOUTH -> KeyEvent.KEYCODE_BUTTON_A
            Button.EAST -> KeyEvent.KEYCODE_BUTTON_B
            Button.WEST -> if (PadInput.FACE_307_IS_LEFT) KeyEvent.KEYCODE_BUTTON_X else KeyEvent.KEYCODE_BUTTON_Y
            Button.NORTH -> if (PadInput.FACE_307_IS_LEFT) KeyEvent.KEYCODE_BUTTON_Y else KeyEvent.KEYCODE_BUTTON_X
            Button.BACK -> KeyEvent.KEYCODE_BUTTON_SELECT
            Button.START -> KeyEvent.KEYCODE_BUTTON_START
            Button.LEFT_STICK -> KeyEvent.KEYCODE_BUTTON_THUMBL
            Button.RIGHT_STICK -> KeyEvent.KEYCODE_BUTTON_THUMBR
            Button.LEFT_SHOULDER -> KeyEvent.KEYCODE_BUTTON_L1
            Button.RIGHT_SHOULDER -> KeyEvent.KEYCODE_BUTTON_R1
            Button.DPAD_UP -> KeyEvent.KEYCODE_DPAD_UP
            Button.DPAD_DOWN -> KeyEvent.KEYCODE_DPAD_DOWN
            Button.DPAD_LEFT -> KeyEvent.KEYCODE_DPAD_LEFT
            Button.DPAD_RIGHT -> KeyEvent.KEYCODE_DPAD_RIGHT
        }
    }
}
