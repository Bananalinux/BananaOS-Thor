// Compile-only stand-in (tests/compile.sh; never packaged): frameworks/base core/java/com/android/internal/app/
// LocalePicker.java (hidden class): the system's own language list, and the language changed as Settings does it
package com.android.internal.app;

public class LocalePicker {
    public static String[] getSupportedLocales(android.content.Context context) { throw new RuntimeException("stub"); }
    public static void updateLocales(android.os.LocaleList locales) { throw new RuntimeException("stub"); }
}
