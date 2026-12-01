package org.robolectric.annotation;

import java.lang.annotation.*;

/** Robolectric's @Config: sdk is ignored (the shim is one Android), qualifiers set the display (w..dp, h..dp, density). */
@Documented @Inherited @Retention(RetentionPolicy.RUNTIME) @Target({ElementType.TYPE, ElementType.METHOD, ElementType.PACKAGE})
public @interface Config {
    int[] sdk() default {};
    int minSdk() default -1;
    int maxSdk() default -1;
    String qualifiers() default "";
    String manifest() default "";
    Class<?> application() default void.class;
    Class<?>[] shadows() default {};
    String[] instrumentedPackages() default {};
    String fontScale() default "";
}
