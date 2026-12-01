package dsf.host

import java.io.File

/** Is the game running? A Wine process of WoW (Wow.exe / WowClassic.exe) in /proc. */
object GameProcess {
    private val names = (System.getenv("DSF_GAME_EXE") ?: "Wow.exe,WowClassic.exe,WowClassicT.exe,WowB.exe").split(',').map { it.trim().lowercase() }
    @Volatile private var last = 0L
    @Volatile private var cached = false

    fun running(): Boolean {
        val now = System.currentTimeMillis()
        if (now - last < 2000) return cached
        last = now
        cached = File("/proc").listFiles { f -> f.name.all(Char::isDigit) }?.any { p ->
            val cmd = runCatching { File(p, "cmdline").readBytes() }.getOrNull() ?: return@any false
            val first = String(cmd).split('\u0000').take(2).joinToString(" ").lowercase()
            names.any { first.contains(it) }
        } ?: false
        return cached
    }
}
