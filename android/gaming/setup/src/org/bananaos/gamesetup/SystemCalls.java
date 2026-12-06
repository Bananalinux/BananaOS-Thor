/*
 * The only two system APIs BananaGameSetup calls (it is built with sdk_version "system_current" and the platform
 * certificate, so both are allowed: frameworks/base core/java/android/app/AppOpsManager.java and
 * core/java/android/content/pm/PackageManager.java, both @SystemApi). Kept apart so the rest compiles against the
 * public SDK on a PC (tests/run-tests.sh swaps this file for a stand-in).
 */
package org.bananaos.gamesetup;

import android.app.AppOpsManager;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.UserHandle;

final class SystemCalls {
    private SystemCalls() {}

    /** AppOpsManager.OPSTR_MANAGE_EXTERNAL_STORAGE (@SystemApi) */
    static final String OPSTR_MANAGE_EXTERNAL_STORAGE = "android:manage_external_storage";

    /** all-files access for one app (needs MANAGE_APP_OPS_MODES) */
    static void allowAllFilesAccess(Context c, int uid, String pkg) {
        c.getSystemService(AppOpsManager.class)
                .setMode(OPSTR_MANAGE_EXTERNAL_STORAGE, uid, pkg, AppOpsManager.MODE_ALLOWED);
    }

    /** a runtime permission the app asks for (needs GRANT_RUNTIME_PERMISSIONS) */
    static void grant(Context c, String pkg, String permission, UserHandle user) {
        c.getPackageManager().grantRuntimePermission(pkg, permission, user);
    }

    static boolean isGranted(Context c, String pkg, String permission) {
        return c.getPackageManager().checkPermission(permission, pkg) == PackageManager.PERMISSION_GRANTED;
    }
}
