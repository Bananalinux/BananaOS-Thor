// Compile-only stand-in (tests/setup_compile.sh; never packaged): frameworks/base core/java/android/app/
// AppOpsManager.java. A public class whose setMode(String, int, String, int) and setUidMode(String, int, int) are
// system APIs (MANAGE_APP_OPS_MODES): this copy, first on the class path, holds only what Grants uses.
package android.app;

public class AppOpsManager {
    public static final int MODE_ALLOWED = 0;

    public void setMode(String op, int uid, String packageName, int mode) { throw new RuntimeException("stub"); }
    public void setUidMode(String appOp, int uid, int mode) { throw new RuntimeException("stub"); }
}
