package androidx.annotation;

import java.lang.annotation.*;

/** androidx.annotation.Keep: only an R8 hint on Android; nothing to do on the JVM. */
@Retention(RetentionPolicy.CLASS)
@Target({ElementType.PACKAGE, ElementType.TYPE, ElementType.ANNOTATION_TYPE, ElementType.CONSTRUCTOR, ElementType.METHOD, ElementType.FIELD})
public @interface Keep {}
