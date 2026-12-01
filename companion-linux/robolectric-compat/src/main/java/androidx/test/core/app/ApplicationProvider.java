package androidx.test.core.app;

import android.content.Context;

public final class ApplicationProvider {
    private ApplicationProvider() {}
    @SuppressWarnings("unchecked")
    public static <T extends Context> T getApplicationContext() { return (T) org.robolectric.RuntimeEnvironment.getApplication(); }
}
