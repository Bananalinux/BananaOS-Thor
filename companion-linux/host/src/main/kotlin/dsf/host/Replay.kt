package dsf.host

import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.MotionEvent
import android.view.ViewRootImpl
import com.jrees.wowcompanion.InputSink
import com.jrees.wowcompanion.Wcb1Assembler
import org.json.JSONObject
import java.io.File
import java.io.PrintWriter
import java.util.Locale

/**
 * THE REPLAY HARNESS (acceptance 3): a recorded session played into the companion the same way on every host.
 *  - [LogPlayer]: a recorded General.log written line by line into the game folder's log at the lines' own pace (their
 *    "M/D HH:MM:SS.mmm" stamps, sped up by [speed]), so LogTail reads it as it would the live game's;
 *  - [TouchTrace]: scripted touches ({"t": ms, "a": "down"|"move"|"up", "x": px, "y": px, "id": n} per line) into the window;
 *  - [RecordingSink]: the game-input command stream (keys, taps, moves, clicks) with its time, to compare between hosts;
 *  - [documents]: what upstream's Wcb1Assembler makes of a log (the assembled documents, one JSON per line).
 * The same trace and log on the Robolectric-hosted companion must give the same documents and the same command stream.
 */
object Replay {
    /** the add-on's documents a log holds, as Wcb1Assembler assembles them (gaps reported as {"_status": ...}) */
    fun documents(log: File): List<String> {
        val out = ArrayList<String>()
        val a = Wcb1Assembler({ out.add(it.toString()) }, { out.add(JSONObject().put("_status", it).toString()) })
        log.useLines { lines -> lines.forEach { a.line(it.trimEnd('\r')) } }
        return out
    }

    private val STAMP = Regex("""^(\d+)/(\d+) (\d+):(\d+):(\d+)\.(\d+)""")
    private const val DAY = 24L * 3600 * 1000

    /** ms of a log line's stamp within its day, null when it has none */
    fun stampMs(line: String): Long? = STAMP.find(line)?.let { m ->
        val (h, mi, s, ms) = listOf(m.groupValues[3], m.groupValues[4], m.groupValues[5], m.groupValues[6]).map { it.toLong() }
        ((h * 60 + mi) * 60 + s) * 1000 + ms
    }

    /** the stamps of a log's lines as one rising time line: a day is added each time the clock goes past midnight */
    fun timeline(lines: List<String>): List<Long?> {
        var days = 0L; var last = -1L
        return lines.map { l ->
            stampMs(l)?.let { t -> if (last >= 0 && t + DAY / 2 < last) days++; last = t; t + days * DAY }
        }
    }

    /** the line as the game would write it now: its stamp replaced by the current one (the companion reads stale lines as old) */
    fun restamp(line: String, nowMs: Long = System.currentTimeMillis()): String {
        val m = STAMP.find(line) ?: return line
        val c = java.util.Calendar.getInstance().apply { timeInMillis = nowMs }
        val stamp = String.format(Locale.ROOT, "%d/%d %02d:%02d:%02d.%03d", c.get(java.util.Calendar.MONTH) + 1, c.get(java.util.Calendar.DAY_OF_MONTH),
            c.get(java.util.Calendar.HOUR_OF_DAY), c.get(java.util.Calendar.MINUTE), c.get(java.util.Calendar.SECOND), c.get(java.util.Calendar.MILLISECOND))
        return stamp + line.substring(m.range.last + 1)
    }

    /**
     * writes [source]'s lines into [target] as time passes on the main looper (from now), [speed] times faster, each stamped
     * with the wall clock's time as it is written (as the live game does: upstream waits for the game's first CURRENT line)
     */
    class LogPlayer(private val source: File, private val target: File, private val speed: Double = 1.0) {
        private val lines = source.readLines()
        private val times = timeline(lines)
        private var i = 0
        private var first: Long? = null
        private val start = SystemClock.uptimeMillis()
        private val handler = Handler(Looper.getMainLooper())
        val done get() = i >= lines.size

        fun start() { target.parentFile?.mkdirs(); target.writeText(""); step() }

        private fun step() {
            val now = SystemClock.uptimeMillis()
            val sb = StringBuilder()
            while (i < lines.size) {
                val t = times[i]
                if (t != null) {
                    if (first == null) first = t
                    val due = start + ((t - first!!) / speed).toLong()
                    if (due > now) break
                }
                sb.append(restamp(lines[i])).append("\r\n")
                i++
            }
            if (sb.isNotEmpty()) target.appendText(sb.toString())
            if (i < lines.size) handler.postDelayed(::step, 10)
        }
    }

    /** touches from a trace into the window's view root, at their times from now */
    class TouchTrace(file: File, private val root: () -> ViewRootImpl?) {
        private val events = file.readLines().filter { it.isNotBlank() }.map { JSONObject(it) }
        private val handler = Handler(Looper.getMainLooper())
        private val down = LinkedHashMap<Int, FloatArray>()
        private var downTime = 0L

        fun start() {
            val t0 = SystemClock.uptimeMillis()
            for (e in events) handler.postAtTime({ dispatch(e) }, t0 + e.getLong("t"))
        }

        private fun dispatch(e: JSONObject) {
            val r = root() ?: throw IllegalStateException("touch trace: no window yet at t=${e.getLong("t")}")
            val id = e.optInt("id", 0)
            require(e.getString("a") == "down" || id in down) { "touch trace: ${e.getString("a")} of pointer $id that is not down (t=${e.getLong("t")})" }
            val x = e.getDouble("x").toFloat(); val y = e.getDouble("y").toFloat()
            val action = when (e.getString("a")) {
                "down" -> { down[id] = floatArrayOf(x, y); if (down.size == 1) MotionEvent.ACTION_DOWN else MotionEvent.ACTION_POINTER_DOWN }
                "move" -> { down[id] = floatArrayOf(x, y); MotionEvent.ACTION_MOVE }
                else -> { down[id] = floatArrayOf(x, y); if (down.size == 1) MotionEvent.ACTION_UP else MotionEvent.ACTION_POINTER_UP }
            }
            val ids = down.keys.toList()
            val props = Array(ids.size) { MotionEvent.PointerProperties().apply { this.id = ids[it] } }
            val coords = Array(ids.size) { MotionEvent.PointerCoords().apply { this.x = down[ids[it]]!![0]; this.y = down[ids[it]]!![1]; pressure = 1f } }
            val now = SystemClock.uptimeMillis()
            if (action == MotionEvent.ACTION_DOWN) downTime = now
            val idx = ids.indexOf(id)
            val a = if (action == MotionEvent.ACTION_POINTER_DOWN || action == MotionEvent.ACTION_POINTER_UP) action or (idx shl MotionEvent.ACTION_POINTER_INDEX_SHIFT) else action
            r.dispatchTouch(MotionEvent.obtain(downTime, now, a, ids.size, props, coords, 0, 0, 1f, 1f, 0, 0, android.view.InputDevice.SOURCE_TOUCHSCREEN, 0))
            if (e.getString("a") == "up") down.remove(id)
        }
    }

    /** the game-input commands the companion sends, one per line: "<ms> key <code> down|up", "<ms> tap <fx> <fy>", ... */
    class RecordingSink(out: File, private val next: InputSink.Sink? = null) : InputSink.Sink {
        private val w = PrintWriter(out.bufferedWriter(), true)
        private val t0 = SystemClock.uptimeMillis()
        private fun rec(s: String) = synchronized(w) { w.println("${SystemClock.uptimeMillis() - t0} $s") }
        override fun key(xKeycode: Int, down: Boolean) { rec("key $xKeycode ${if (down) "down" else "up"}"); next?.key(xKeycode, down) }
        override fun tap(fx: Float, fy: Float) { rec(String.format(Locale.ROOT, "tap %.4f %.4f", fx, fy)); next?.tap(fx, fy) }
        override fun moveBy(dx: Int, dy: Int) { rec("move $dx $dy"); next?.moveBy(dx, dy) }
        override fun moveTo(fx: Float, fy: Float) { rec(String.format(Locale.ROOT, "moveto %.4f %.4f", fx, fy)); next?.moveTo(fx, fy) }
        override fun button(right: Boolean, down: Boolean) { rec("button ${if (right) "right" else "left"} ${if (down) "down" else "up"}"); next?.button(right, down) }
        override fun showPointer(on: Boolean) { rec("pointer $on"); next?.showPointer(on) }
        override fun pointerNote(): String? = next?.pointerNote()
    }
}
