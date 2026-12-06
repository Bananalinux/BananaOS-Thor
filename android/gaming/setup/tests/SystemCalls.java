/*
 * Stand-in for ../src/org/bananaos/gamesetup/SystemCalls.java on a PC, where only the public SDK's android.jar
 * exists: same class, same methods, no system API. run-tests.sh compiles the app with this in place of the real
 * one, so everything else is checked against the real SDK.
 */
package org.bananaos.gamesetup;

import android.content.Context;
import android.os.UserHandle;

final class SystemCalls {
    private SystemCalls() {}

    static final String OPSTR_MANAGE_EXTERNAL_STORAGE = "android:manage_external_storage";

    static void allowAllFilesAccess(Context c, int uid, String pkg) {
        throw new UnsupportedOperationException("host stand-in");
    }

    static void grant(Context c, String pkg, String permission, UserHandle user) {
        throw new UnsupportedOperationException("host stand-in");
    }

    static boolean isGranted(Context c, String pkg, String permission) {
        throw new UnsupportedOperationException("host stand-in");
    }
}
