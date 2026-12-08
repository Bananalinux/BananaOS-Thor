// Host stand-in for the hidden framework class (frameworks/base core/java/android/os/SystemProperties.java): the two
// calls HubActivity makes. Compiled for the host build only, never packaged (tests/build.sh).
package android.os;

public class SystemProperties {
    public static String get(String key, String def) { return def; }
    public static void set(String key, String val) { }
}
