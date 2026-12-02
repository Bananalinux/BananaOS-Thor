package dsf.host

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.view.View
import com.jrees.wowcompanion.CompanionHost
import com.jrees.wowcompanion.HostShell

/**
 * The Linux port's activity: exactly what upstream's MainActivity is (a thin shell around [CompanionHost]), which the Linux host
 * runs in its own window on the bottom screen. Upstream's MainActivity itself is left out of the build only because its
 * StrictMode lines have no Linux counterpart; every line of the companion it starts is upstream's.
 */
class HostActivity : Activity(), HostShell {
    private lateinit var host: CompanionHost

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        host = CompanionHost(this, this)
        host.onCreate(savedInstanceState)
    }

    override fun onStart() { super.onStart(); if (::host.isInitialized) host.onStart() }
    override fun onStop() { if (::host.isInitialized) host.onStop(); super.onStop() }
    override fun onDestroy() { if (::host.isInitialized) host.onDestroy(); super.onDestroy() }

    override fun setHostContent(v: View) = setContentView(v)
    override fun hostGone(): Boolean = isFinishing || isDestroyed
    override fun recreateHost() = recreate()
    override fun hostWindow() = window
    override fun hostIntent(): Intent? = intent
    override fun startHostActivity(i: Intent) = startActivity(i)
}
