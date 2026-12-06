package org.bananaos.cocoonsetup;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/**
 * Runs Grants at LOCKED_BOOT_COMPLETED (as early as an app can run, so Cocoon, which starts as HOME before
 * BOOT_COMPLETED, finds its accesses already given on the first boot as often as possible) and again at
 * BOOT_COMPLETED in case the first was missed. Grants does the work once per install, so the second is a no-op.
 * Package-added broadcasts are not used: they are not delivered to manifest receivers, and an owner installing
 * Cocoon by hand is covered at the next boot.
 */
public final class BootReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        final String action = intent.getAction();
        if (Intent.ACTION_LOCKED_BOOT_COMPLETED.equals(action) || Intent.ACTION_BOOT_COMPLETED.equals(action)) {
            Grants.apply(context);
        }
    }
}
