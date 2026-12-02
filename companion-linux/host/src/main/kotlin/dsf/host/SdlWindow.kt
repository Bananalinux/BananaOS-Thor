package dsf.host

import android.os.SystemClock
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.ViewRootImpl
import org.lwjgl.sdl.SDLEvents.*
import org.lwjgl.sdl.SDLHints.*
import org.lwjgl.sdl.SDLInit.*
import org.lwjgl.sdl.SDLPixels.SDL_PIXELFORMAT_ARGB8888
import org.lwjgl.sdl.SDLRender.*
import org.lwjgl.sdl.SDLScancode.*
import org.lwjgl.sdl.SDLVideo.*
import org.lwjgl.sdl.SDL_Event
import org.lwjgl.sdl.SDL_Texture
import org.lwjgl.system.MemoryStack

/**
 * The companion's window: one borderless SDL3 window (Wayland or X11; SDL_APP_ID / the title "DS Forever" for the compositor's
 * placement rule on the bottom output) showing the Skia raster frames, with touch (every finger: multi-touch MotionEvents as
 * Android's), the mouse (one pointer, for a desktop) and keys turned into Android input for the window's view root.
 */
class SdlWindow(private val title: String, width: Int, height: Int, fullscreen: Boolean) {
    private val window: Long
    private val renderer: Long
    private var texture: SDL_Texture? = null
    val surface: RasterSurface
    var root: ViewRootImpl? = null
    var closed = false
        private set

    init {
        SDL_SetHint(SDL_HINT_APP_ID, "dsf-companion")
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0")
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0")
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1")   // the game's window has the focus while the pad is used
        check(SDL_Init(SDL_INIT_VIDEO)) { "SDL_Init: ${org.lwjgl.sdl.SDLError.SDL_GetError()}" }
        // the controller is optional: no pad access (a sandbox, no udev) leaves the window working without one
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) android.util.Log.w("dsf-host", "no controller: ${org.lwjgl.sdl.SDLError.SDL_GetError()}")
        var flags = SDL_WINDOW_BORDERLESS or SDL_WINDOW_RESIZABLE
        if (fullscreen) flags = flags or SDL_WINDOW_FULLSCREEN
        window = SDL_CreateWindow(title, width, height, flags)
        check(window != 0L) { "SDL_CreateWindow: ${org.lwjgl.sdl.SDLError.SDL_GetError()}" }
        renderer = nSDL_CreateRenderer(window, 0L)
        check(renderer != 0L) { "SDL_CreateRenderer: ${org.lwjgl.sdl.SDLError.SDL_GetError()}" }
        SDL_SetRenderVSync(renderer, 1)
        val (w, h) = pixelSize()
        surface = RasterSurface(w, h) { present(it) }
    }

    fun pixelSize(): Pair<Int, Int> = MemoryStack.stackPush().use { s ->
        val w = s.mallocInt(1); val h = s.mallocInt(1)
        SDL_GetWindowSizeInPixels(window, w, h)
        w[0] to h[0]
    }

    private fun present(s: RasterSurface) {
        val tex = texture ?: (SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s.width, s.height) ?: return).also { texture = it }
        val pm = s.bitmap.peekPixels() ?: return
        nSDL_UpdateTexture(tex.address(), 0L, pm.addr, pm.rowBytes)
        SDL_RenderClear(renderer)
        nSDL_RenderTexture(renderer, tex.address(), 0L, 0L)
        SDL_RenderPresent(renderer)
    }

    // ---- input
    private val fingers = LinkedHashMap<Long, Int>()      // SDL finger -> Android pointer id
    private val pos = HashMap<Int, FloatArray>()
    private var downTime = 0L
    private var mouseDown = false

    private fun nextId(): Int { var i = 0; while (fingers.containsValue(i)) i++; return i }

    private fun touch(action: Int, actionId: Int) {
        val r = root ?: return
        val ids = fingers.values.toList()
        val n = ids.size
        val props = Array(n) { MotionEvent.PointerProperties().apply { id = ids[it]; toolType = MotionEvent.TOOL_TYPE_FINGER } }
        val coords = Array(n) { MotionEvent.PointerCoords().apply { x = pos[ids[it]]!![0]; y = pos[ids[it]]!![1]; pressure = 1f; size = 0.1f } }
        val idx = ids.indexOf(actionId)
        val a = when (action) {
            MotionEvent.ACTION_POINTER_DOWN, MotionEvent.ACTION_POINTER_UP -> action or (idx shl MotionEvent.ACTION_POINTER_INDEX_SHIFT)
            else -> action
        }
        val now = SystemClock.uptimeMillis()
        if (action == MotionEvent.ACTION_DOWN) downTime = now
        val e = MotionEvent.obtain(downTime, now, a, n, props, coords, 0, 0, 1f, 1f, 0, 0, android.view.InputDevice.SOURCE_TOUCHSCREEN, 0)
        r.dispatchTouch(e)
    }

    /** handles the SDL events waiting now; blocks up to [waitMs] for the first */
    fun pump(waitMs: Int) {
        val ev = SDL_Event.malloc()
        try {
            var have = if (waitMs > 0) SDL_WaitEventTimeout(ev, waitMs) else SDL_PollEvent(ev)
            while (have) { handle(ev); have = SDL_PollEvent(ev) }
        } finally { ev.free() }
    }

    private fun handle(ev: SDL_Event) {
        val (w, h) = surface.width.toFloat() to surface.height.toFloat()
        when (ev.type()) {
            SDL_EVENT_QUIT, SDL_EVENT_WINDOW_CLOSE_REQUESTED -> closed = true
            SDL_EVENT_GAMEPAD_ADDED -> {
                val id = ev.gdevice().which()
                val g = org.lwjgl.sdl.SDLGamepad.SDL_OpenGamepad(id)
                if (g != 0L) { pads[id] = g; android.util.Log.i("dsf-host", "controller: ${org.lwjgl.sdl.SDLGamepad.SDL_GetGamepadName(g)}") }
            }
            SDL_EVENT_GAMEPAD_REMOVED -> {
                pads.remove(ev.gdevice().which())?.let { org.lwjgl.sdl.SDLGamepad.SDL_CloseGamepad(it) }
                pad.release()   // nothing stays held when the pad goes away mid-press
            }
            SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_UP ->
                padButton(ev.gbutton().button().toInt())?.let { pad.button(it, ev.type() == SDL_EVENT_GAMEPAD_BUTTON_DOWN) }
            SDL_EVENT_GAMEPAD_AXIS_MOTION -> padAxis(ev.gaxis().axis().toInt())?.let { pad.axis(it, ev.gaxis().value().toInt()) }
            SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, SDL_EVENT_WINDOW_RESIZED -> {
                val (pw, ph) = pixelSize()
                surface.resize(pw, ph); texture = null
                root?.resize(pw, ph)
            }
            SDL_EVENT_WINDOW_EXPOSED -> root?.let { it.view?.invalidate() }
            SDL_EVENT_FINGER_DOWN -> {
                val f = ev.tfinger()
                val id = nextId()
                fingers[f.fingerID()] = id
                pos[id] = floatArrayOf(f.x() * w, f.y() * h)
                touch(if (fingers.size == 1) MotionEvent.ACTION_DOWN else MotionEvent.ACTION_POINTER_DOWN, id)
            }
            SDL_EVENT_FINGER_MOTION -> {
                val f = ev.tfinger()
                val id = fingers[f.fingerID()] ?: return
                pos[id] = floatArrayOf(f.x() * w, f.y() * h)
                touch(MotionEvent.ACTION_MOVE, id)
            }
            SDL_EVENT_FINGER_UP, SDL_EVENT_FINGER_CANCELED -> {
                val f = ev.tfinger()
                val id = fingers[f.fingerID()] ?: return
                pos[id] = floatArrayOf(f.x() * w, f.y() * h)
                val action = if (ev.type() == SDL_EVENT_FINGER_CANCELED) MotionEvent.ACTION_CANCEL else if (fingers.size == 1) MotionEvent.ACTION_UP else MotionEvent.ACTION_POINTER_UP
                touch(action, id)
                fingers.remove(f.fingerID()); pos.remove(id)
            }
            SDL_EVENT_MOUSE_BUTTON_DOWN -> if (fingers.isEmpty() && ev.button().button().toInt() == 1) {
                mouseDown = true; fingers[-1L] = 0; pos[0] = floatArrayOf(ev.button().x(), ev.button().y()); touch(MotionEvent.ACTION_DOWN, 0)
            }
            SDL_EVENT_MOUSE_MOTION -> if (mouseDown) { pos[0] = floatArrayOf(ev.motion().x(), ev.motion().y()); touch(MotionEvent.ACTION_MOVE, 0) }
            SDL_EVENT_MOUSE_BUTTON_UP -> if (mouseDown && ev.button().button().toInt() == 1) {
                pos[0] = floatArrayOf(ev.button().x(), ev.button().y()); touch(MotionEvent.ACTION_UP, 0); fingers.remove(-1L); pos.remove(0); mouseDown = false
            }
            SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP -> {
                val k = ev.key()
                val code = keycode(k.scancode())
                if (code != KeyEvent.KEYCODE_UNKNOWN) {
                    val now = SystemClock.uptimeMillis()
                    val down = ev.type() == SDL_EVENT_KEY_DOWN
                    root?.dispatchKey(KeyEvent(now, now, if (down) KeyEvent.ACTION_DOWN else KeyEvent.ACTION_UP, code, if (k.repeat()) 1 else 0))
                }
            }
        }
    }

    private val pad = LinuxPad()
    private val pads = HashMap<Int, Long>()

    private fun padButton(b: Int): LinuxPad.Button? {
        return when (b) {
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_SOUTH -> LinuxPad.Button.SOUTH
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_EAST -> LinuxPad.Button.EAST
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_WEST -> LinuxPad.Button.WEST
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_NORTH -> LinuxPad.Button.NORTH
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_BACK -> LinuxPad.Button.BACK
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_START -> LinuxPad.Button.START
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_LEFT_STICK -> LinuxPad.Button.LEFT_STICK
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_RIGHT_STICK -> LinuxPad.Button.RIGHT_STICK
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_LEFT_SHOULDER -> LinuxPad.Button.LEFT_SHOULDER
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER -> LinuxPad.Button.RIGHT_SHOULDER
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_DPAD_UP -> LinuxPad.Button.DPAD_UP
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_DPAD_DOWN -> LinuxPad.Button.DPAD_DOWN
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_DPAD_LEFT -> LinuxPad.Button.DPAD_LEFT
            org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_BUTTON_DPAD_RIGHT -> LinuxPad.Button.DPAD_RIGHT
            else -> null
        }
    }

    private fun padAxis(a: Int): LinuxPad.Axis? = when (a) {
        org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_AXIS_LEFTX -> LinuxPad.Axis.LEFTX
        org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_AXIS_LEFTY -> LinuxPad.Axis.LEFTY
        org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_AXIS_RIGHTX -> LinuxPad.Axis.RIGHTX
        org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_AXIS_RIGHTY -> LinuxPad.Axis.RIGHTY
        org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_AXIS_LEFT_TRIGGER -> LinuxPad.Axis.LEFT_TRIGGER
        org.lwjgl.sdl.SDLGamepad.SDL_GAMEPAD_AXIS_RIGHT_TRIGGER -> LinuxPad.Axis.RIGHT_TRIGGER
        else -> null
    }

    /** SDL scancodes to Android keycodes for the keys a desktop and the companion's text fields need */
    private fun keycode(sc: Int): Int = when (sc) {
        in SDL_SCANCODE_A..SDL_SCANCODE_Z -> KeyEvent.KEYCODE_A + (sc - SDL_SCANCODE_A)
        in SDL_SCANCODE_1..SDL_SCANCODE_9 -> KeyEvent.KEYCODE_1 + (sc - SDL_SCANCODE_1)
        SDL_SCANCODE_0 -> KeyEvent.KEYCODE_0
        SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER -> KeyEvent.KEYCODE_ENTER
        SDL_SCANCODE_ESCAPE -> KeyEvent.KEYCODE_BACK
        SDL_SCANCODE_BACKSPACE -> KeyEvent.KEYCODE_DEL
        SDL_SCANCODE_TAB -> KeyEvent.KEYCODE_TAB
        SDL_SCANCODE_SPACE -> KeyEvent.KEYCODE_SPACE
        SDL_SCANCODE_UP -> KeyEvent.KEYCODE_DPAD_UP
        SDL_SCANCODE_DOWN -> KeyEvent.KEYCODE_DPAD_DOWN
        SDL_SCANCODE_LEFT -> KeyEvent.KEYCODE_DPAD_LEFT
        SDL_SCANCODE_RIGHT -> KeyEvent.KEYCODE_DPAD_RIGHT
        else -> KeyEvent.KEYCODE_UNKNOWN
    }

    fun destroy() { SDL_DestroyWindow(window); SDL_Quit() }
}
