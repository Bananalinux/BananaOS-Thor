// Compile-only stand-in (tests/setup_compile.sh; never packaged): frameworks/base core/java/android/os/
// SystemProperties.java (hidden class): the getter Grants reads persist.hypnos.cocoon.autogrant with
package android.os;

public class SystemProperties {
    public static boolean getBoolean(String key, boolean def) { throw new RuntimeException("stub"); }
}
