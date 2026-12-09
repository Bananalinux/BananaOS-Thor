/*
 * After each boot (and after this app itself is updated by an image update), queue the setup job. The job decides
 * per APK whether there is anything to do (Plan.decide), so a run with nothing to do costs a few manifest reads.
 */
package org.hypnos.gamesetup;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

public class BootReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        String a = intent.getAction();
        if (Intent.ACTION_BOOT_COMPLETED.equals(a)) Status.afterBoot(context);
        if (Intent.ACTION_BOOT_COMPLETED.equals(a) || Intent.ACTION_MY_PACKAGE_REPLACED.equals(a)) {
            SetupJob.schedule(context);
        }
    }
}
