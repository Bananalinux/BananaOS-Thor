package org.robolectric.annotation;

import java.lang.annotation.*;

/** Robolectric's @LooperMode: the shim's test looper is always PAUSED (Robolectric's default since 4.4). */
@Documented @Inherited @Retention(RetentionPolicy.RUNTIME) @Target({ElementType.TYPE, ElementType.METHOD, ElementType.PACKAGE})
public @interface LooperMode {
    Mode value();
    enum Mode { LEGACY, PAUSED, INSTRUMENTATION_TEST }
}
