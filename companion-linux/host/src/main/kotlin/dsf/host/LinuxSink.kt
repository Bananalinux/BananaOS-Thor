package dsf.host

import com.jrees.wowcompanion.InputSink
import com.sun.jna.Library
import com.sun.jna.Native
import com.sun.jna.NativeLong
import com.sun.jna.Pointer
import com.sun.jna.ptr.IntByReference
import com.sun.jna.ptr.NativeLongByReference
import com.sun.jna.ptr.PointerByReference

/**
 * GAME INPUT ON LINUX: the seam upstream made for its launcher ([InputSink.Sink]: X keycodes and clicks at a fraction of the game's
 * screen), here into the game's X server with XTest (the game runs in Wine under Xwayland). The game's screen is the root window of
 * [display] (the top output's Xwayland), or the window whose name matches DSF_GAME_WINDOW when that is set.
 */
class LinuxSink(private val display: String?) : InputSink.Sink {
    @Suppress("FunctionName")
    interface X11 : Library {
        fun XOpenDisplay(name: String?): Pointer?
        fun XDefaultRootWindow(d: Pointer): NativeLong
        fun XFlush(d: Pointer): Int
        fun XGetGeometry(d: Pointer, w: NativeLong, root: NativeLongByReference, x: IntByReference, y: IntByReference, width: IntByReference,
                         height: IntByReference, border: IntByReference, depth: IntByReference): Int
        fun XQueryPointer(d: Pointer, w: NativeLong, root: NativeLongByReference, child: NativeLongByReference, rx: IntByReference, ry: IntByReference,
                          wx: IntByReference, wy: IntByReference, mask: IntByReference): Int
        fun XQueryTree(d: Pointer, w: NativeLong, root: NativeLongByReference, parent: NativeLongByReference, children: PointerByReference, n: IntByReference): Int
        fun XFetchName(d: Pointer, w: NativeLong, name: PointerByReference): Int
        fun XTranslateCoordinates(d: Pointer, src: NativeLong, dst: NativeLong, x: Int, y: Int, dx: IntByReference, dy: IntByReference, child: NativeLongByReference): Int
        fun XFree(p: Pointer): Int
    }
    @Suppress("FunctionName")
    interface XTest : Library {
        fun XTestFakeKeyEvent(d: Pointer, keycode: Int, isPress: Boolean, delay: NativeLong): Int
        fun XTestFakeButtonEvent(d: Pointer, button: Int, isPress: Boolean, delay: NativeLong): Int
        fun XTestFakeMotionEvent(d: Pointer, screen: Int, x: Int, y: Int, delay: NativeLong): Int
        fun XTestFakeRelativeMotionEvent(d: Pointer, dx: Int, dy: Int, delay: NativeLong): Int
    }

    private val x11: X11 = Native.load("X11", X11::class.java)
    private val xt: XTest = Native.load("Xtst", XTest::class.java)
    private val dpy: Pointer = x11.XOpenDisplay(display) ?: throw IllegalStateException("can't open X display ${display ?: "\$DISPLAY"}")
    private val windowName = System.getenv("DSF_GAME_WINDOW")
    private val zero = NativeLong(0)

    /** the game's screen in root coordinates: x, y, width, height */
    @Synchronized private fun screen(): IntArray {
        val root = x11.XDefaultRootWindow(dpy)
        val target = windowName?.let { find(root, it) } ?: root
        val r = NativeLongByReference(); val x = IntByReference(); val y = IntByReference(); val w = IntByReference(); val h = IntByReference()
        val b = IntByReference(); val d = IntByReference()
        x11.XGetGeometry(dpy, target, r, x, y, w, h, b, d)
        if (target == root) return intArrayOf(0, 0, w.value, h.value)
        val ox = IntByReference(); val oy = IntByReference(); val child = NativeLongByReference()
        x11.XTranslateCoordinates(dpy, target, root, 0, 0, ox, oy, child)
        return intArrayOf(ox.value, oy.value, w.value, h.value)
    }

    private fun find(w: NativeLong, name: String): NativeLong? {
        val np = PointerByReference()
        if (x11.XFetchName(dpy, w, np) != 0 && np.value != null) {
            val n = np.value.getString(0)
            x11.XFree(np.value)
            if (n.contains(name, ignoreCase = true)) return w
        }
        val root = NativeLongByReference(); val parent = NativeLongByReference(); val children = PointerByReference(); val count = IntByReference()
        if (x11.XQueryTree(dpy, w, root, parent, children, count) == 0 || children.value == null) return null
        val size = NativeLong.SIZE
        try {
            for (i in 0 until count.value) {
                val c = if (size == 8) NativeLong(children.value.getLong(i * 8L)) else NativeLong(children.value.getInt(i * 4L).toLong())
                find(c, name)?.let { return it }
            }
        } finally { x11.XFree(children.value) }
        return null
    }

    @Synchronized override fun key(xKeycode: Int, down: Boolean) { xt.XTestFakeKeyEvent(dpy, xKeycode, down, zero); x11.XFlush(dpy) }

    @Synchronized override fun tap(fx: Float, fy: Float) {
        moveTo(fx, fy)
        xt.XTestFakeButtonEvent(dpy, 1, true, zero); x11.XFlush(dpy)
        Thread.sleep(16)
        xt.XTestFakeButtonEvent(dpy, 1, false, zero); x11.XFlush(dpy)
    }

    @Synchronized override fun moveTo(fx: Float, fy: Float) {
        val s = screen()
        val x = s[0] + (fx.coerceIn(0f, 1f) * (s[2] - 1)).toInt()
        val y = s[1] + (fy.coerceIn(0f, 1f) * (s[3] - 1)).toInt()
        xt.XTestFakeMotionEvent(dpy, -1, x, y, zero); x11.XFlush(dpy)
    }

    @Synchronized override fun moveBy(dx: Int, dy: Int) { xt.XTestFakeRelativeMotionEvent(dpy, dx, dy, zero); x11.XFlush(dpy) }

    @Synchronized override fun button(right: Boolean, down: Boolean) { xt.XTestFakeButtonEvent(dpy, if (right) 3 else 1, down, zero); x11.XFlush(dpy) }

    @Synchronized override fun pointerNote(): String? {
        val r = NativeLongByReference(); val c = NativeLongByReference(); val rx = IntByReference(); val ry = IntByReference()
        val wx = IntByReference(); val wy = IntByReference(); val m = IntByReference()
        x11.XQueryPointer(dpy, x11.XDefaultRootWindow(dpy), r, c, rx, ry, wx, wy, m)
        return "${rx.value},${ry.value}"
    }
}
