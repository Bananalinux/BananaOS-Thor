package dsf.host

import android.content.Context
import android.content.Intent
import android.shim.Launcher
import android.util.Log

/** What leaving the companion means on Linux: web links open in the desktop's browser; Android activities and stores do not exist. */
class LinuxLauncher : Launcher() {
    override fun startActivity(from: Context, intent: Intent) {
        val data = intent.data?.toString()
        if (intent.action == Intent.ACTION_VIEW && data != null && (data.startsWith("http://") || data.startsWith("https://"))) {
            try { ProcessBuilder("xdg-open", data).start(); return } catch (t: Throwable) { Log.w("dsf-host", "xdg-open: ${t.message}") }
        }
        Log.i("dsf-host", "not on Linux: $intent")
    }
}
