package dsf.host

import android.app.Application
import android.content.Intent
import android.os.Looper
import android.os.SystemClock
import android.shim.AppContext
import android.shim.Env
import android.shim.Launcher
import android.shim.PhoneWindow
import android.shim.WindowHost
import android.util.Log
import android.view.ViewRootImpl
import com.jrees.wowcompanion.GameFiles
import com.jrees.wowcompanion.InputSink
import com.jrees.wowcompanion.LauncherHooks
import java.io.File
import kotlin.system.exitProcess

/**
 * dsf-companion: DS-Forever's bottom-screen companion on Linux.
 *
 *   dsf-companion [--headless] [--shot OUT.png] [--seconds N] [--fullscreen] [--no-input]
 *
 * --headless renders without a window (Skia raster only); --seconds ends the run after N seconds (default: until closed;
 * 3 when headless); --shot saves the last frame as PNG.
 *
 * Environment (all optional; see README.md "Launching"):
 *   DSF_GAME_DIR     the game folder (the one with .build.info and _forever_/Logs/General.log): the companion's "game_path"
 *   DSF_GAME_DISPLAY the game's X display for game input (default $DISPLAY); DSF_GAME_WINDOW a window name to aim at
 *   DSF_WIDTH/HEIGHT/DENSITY the bottom screen as DS-Forever sees it (default 1240x1080, density 1.0)
 *   DSF_DATA         the app's private storage (default $XDG_DATA_HOME/dsf-companion); DSF_FONTS, DSF_ASSETS
 *   DSF_ON_QUIT      a command run when the companion asks to close the game (the menu's Exit game)
 */
fun main(args: Array<String>) {
    var headless = false
    var shot: File? = null
    var seconds = -1.0
    var fullscreen = false
    var input = true
    var i = 0
    while (i < args.size) {
        when (args[i]) {
            "--headless" -> headless = true
            "--shot" -> shot = File(args[++i])
            "--seconds" -> seconds = args[++i].toDouble()
            "--fullscreen" -> fullscreen = true
            "--no-input" -> input = false
            "-h", "--help" -> { println("usage: dsf-companion [--headless] [--shot OUT.png] [--seconds N] [--fullscreen] [--no-input]"); return }
            else -> { System.err.println("unknown argument ${args[i]}"); exitProcess(2) }
        }
        i++
    }
    if (headless && seconds < 0) seconds = 3.0
    exitProcess(run(headless, shot, seconds, fullscreen, input))
}

fun run(headless: Boolean, shot: File?, seconds: Double, fullscreen: Boolean, input: Boolean): Int {
    Looper.prepareMainLooper()
    val ctx = AppContext.fromEnv()
    val app = Application()
    app.attach(ctx); ctx.setApplication(app); app.onCreate()

    // what upstream's launcher tells the companion about its own game (LauncherHooks), from the environment
    val gameDir = System.getenv("DSF_GAME_DIR")
    if (!gameDir.isNullOrEmpty()) {
        ctx.getSharedPreferences(GameFiles.PREFS, 0).edit().putString(GameFiles.KEY_GAME_PATH, gameDir).apply()
    }
    LauncherHooks.pkg = "dsf-companion-linux"
    LauncherHooks.gameUp = { GameProcess.running() }
    LauncherHooks.inFront = { true }
    LauncherHooks.flavorRoot = { gameDir?.let { File(it, "_forever_").takeIf { f -> f.isDirectory } ?: File(it, "_classic_beta_").takeIf { f -> f.isDirectory } } }
    LauncherHooks.quitApp = { _ -> onQuit("quit") }
    LauncherHooks.exitNow = { why -> onQuit("exit: $why") }
    Launcher.set(LinuxLauncher())
    if (input && !headless) {
        try { InputSink.sink = LinuxSink(System.getenv("DSF_GAME_DISPLAY") ?: System.getenv("DISPLAY")) }
        catch (t: Throwable) { Log.w("dsf-host", "no game input (XTest): ${t.message}") }
    }

    val width = Env.width(); val height = Env.height()
    val sdl = if (!headless) SdlWindow("DS Forever", width, height, fullscreen) else null
    val surface = sdl?.surface ?: RasterSurface(width, height) { }
    WindowHost.set(object : WindowHost() {
        override fun windowAdded(window: PhoneWindow, root: ViewRootImpl) {
            root.resize(surface.width, surface.height)
            root.setSurface(surface)
            sdl?.root = root
        }
        override fun windowRemoved(window: PhoneWindow, root: ViewRootImpl) { if (sdl?.root === root) sdl.root = null }
    })

    val activity = HostActivity()
    activity.attach(ctx, app, Intent(Intent.ACTION_MAIN).setPackage(AppContext.PACKAGE))
    activity.performCreate(null)
    activity.performStart()
    activity.performPostCreate(null)
    activity.performResume()
    activity.makeVisible()

    val main = Looper.getMainLooper()
    val end = if (seconds >= 0) SystemClock.uptimeMillis() + (seconds * 1000).toLong() else Long.MAX_VALUE
    while (!(sdl?.closed ?: false) && !activity.isFinishing && SystemClock.uptimeMillis() < end && !quit) {
        main.runDue()
        val next = main.queue.nextWhen()
        val wait = if (next < 0) 100 else (next - SystemClock.uptimeMillis()).coerceIn(0, 100).toInt()
        if (sdl != null) sdl.pump(wait) else if (wait > 0) Thread.sleep(wait.toLong())
    }
    if (shot != null) {
        // the last state drawn now, whatever was invalidated
        activity.window.decorView.invalidate()
        (activity.window as PhoneWindow).root()?.doTraversal()
        shot.absoluteFile.parentFile?.mkdirs()
        shot.writeBytes(surface.png())
    }
    println("frames ${surface.frames}, ${surface.width}x${surface.height}" + (shot?.let { " -> $it" } ?: ""))
    lastFrames = surface.frames
    activity.performPause(); activity.performStop(); activity.performDestroy()
    sdl?.destroy()
    return 0
}

@Volatile private var quit = false
/** frames drawn by the last [run] (for tests) */
@Volatile var lastFrames = 0

private fun onQuit(why: String) {
    Log.i("dsf-host", "the companion closes the game ($why)")
    System.getenv("DSF_ON_QUIT")?.takeIf { it.isNotBlank() }?.let { cmd ->
        try { ProcessBuilder("/bin/sh", "-c", cmd).inheritIO().start() } catch (t: Throwable) { Log.w("dsf-host", "DSF_ON_QUIT: ${t.message}") }
    }
    quit = true
}
