package org.robolectric.annotation;

import java.lang.annotation.*;

/** Robolectric's @GraphicsMode: the shim always draws for real (NATIVE). */
@Documented @Inherited @Retention(RetentionPolicy.RUNTIME) @Target({ElementType.TYPE, ElementType.METHOD, ElementType.PACKAGE})
public @interface GraphicsMode {
    Mode value();
    enum Mode { LEGACY, NATIVE }
}
