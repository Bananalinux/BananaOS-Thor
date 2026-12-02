package org.robolectric;

import android.app.Application;

public class RuntimeEnvironment {
    public static Application application;
    public static Application getApplication() { return application; }
    public static String getQualifiers() { return RobolectricTestRunner.currentQualifiers; }
    public static void setQualifiers(String q) { throw new UnsupportedOperationException("robolectric-compat: set qualifiers with @Config"); }
}
