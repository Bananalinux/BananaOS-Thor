package dsf.host

import android.os.Looper
import android.shim.Clock
import org.json.JSONObject
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

/**
 * The replay harness: a log in the game's own WCB1 format (as upstream's tests write it) gives upstream's Wcb1Assembler's
 * documents, a two-part document included; the log player hands the lines to the game folder at their own pace; the recording
 * sink keeps the command stream in order.
 */
class ReplayTest {
    private val dir = Files.createTempDirectory("dsf-replay").toFile()
    private val locale = java.util.Locale.getDefault()
    @After fun down() { Clock.useReal(); java.util.Locale.setDefault(locale); dir.deleteRecursively() }

    private fun log(): File {
        val f = File(dir, "General.log")
        val sb = StringBuilder()
        sb.append("12/1 10:00:00.000  [N][Lua] WCB1|1|1/1|{\"t\":\"state\",\"hp\":100}\r\n")
        sb.append("12/1 10:00:00.250  [N] something else\r\n")
        sb.append("12/1 10:00:01.000  [N][Lua] WCB1|2|1/2|{\"t\":\"bags\",\r\n")
        sb.append("12/1 10:00:01.000  [N][Lua] WCB1|3|2/2|\"n\":3}\r\n")
        sb.append("12/1 10:00:02.500  [N][Lua] WCB1|4|1/1|{\"t\":\"state\",\"hp\":50}\r\n")
        f.writeText(sb.toString())
        return f
    }

    @Test fun theAssemblerMakesTheDocuments() {
        val docs = Replay.documents(log()).map { JSONObject(it) }
        assertEquals(docs.toString(), 3, docs.size)
        assertEquals("state", docs[0].getString("t")); assertEquals(100, docs[0].getInt("hp"))
        assertEquals("bags", docs[1].getString("t")); assertEquals(3, docs[1].getInt("n"))
        assertEquals(50, docs[2].getInt("hp"))
    }

    @Test fun theLogPlaysAtItsOwnPace() {
        Clock.useManual(100)
        Looper.resetMainLooperForTest()
        val main = Looper.getMainLooper()
        val target = File(dir, "game/_forever_/Logs/General.log")
        val p = Replay.LogPlayer(log(), target, speed = 2.0)
        p.start()
        fun lines() = target.readLines().count { it.isNotEmpty() }
        assertEquals(1, lines())                       // t=0: the first line only (the next, 0.25 s in, is due at 125 ms)
        Clock.advanceNanos(130_000_000); main.runDue()
        assertEquals(2, lines())
        Clock.advanceNanos(400_000_000); main.runDue()  // 0.53 s = 1.06 s of log: the two-part document
        assertEquals(4, lines())
        Clock.advanceNanos(800_000_000); main.runDue()  // 1.33 s = 2.66 s of log: all of it
        assertEquals(5, lines())
        assertTrue(p.done)
        // written as the game writes now: the current time in place of the recorded one, the rest as recorded
        val first = target.readLines()[0]
        assertTrue(first, first.endsWith("  [N][Lua] WCB1|1|1/1|{\"t\":\"state\",\"hp\":100}"))
        val t = Replay.stampMs(first)!!
        val c = java.util.Calendar.getInstance()
        val now = ((c.get(java.util.Calendar.HOUR_OF_DAY) * 60L + c.get(java.util.Calendar.MINUTE)) * 60 + c.get(java.util.Calendar.SECOND)) * 1000
        assertTrue("the stamp is current: $first", kotlin.math.abs(now - t) < 5000 || kotlin.math.abs(now - t) > 86_390_000)
    }

    @Test fun aLogPastMidnightKeepsItsPace() {
        val t = Replay.timeline(listOf("11/30 23:59:58.000  a", "no stamp", "12/1 00:00:05.000  b"))
        assertEquals(7000L, t[2]!! - t[0]!!)
        assertEquals(null, t[1])
    }

    @Test fun theSinkRecordsTheCommandsInOrder() {
        java.util.Locale.setDefault(java.util.Locale.GERMANY)   // a decimal comma must not change the record
        Clock.useManual(100)
        val out = File(dir, "input.txt")
        val s = Replay.RecordingSink(out)
        s.key(36, true); Clock.advanceNanos(50_000_000); s.key(36, false); s.tap(0.25f, 0.5f); s.moveBy(10, -9)
        assertEquals(listOf("0 key 36 down", "50 key 36 up", "50 tap 0.2500 0.5000", "50 move 10 -9"), out.readLines())
    }
}
