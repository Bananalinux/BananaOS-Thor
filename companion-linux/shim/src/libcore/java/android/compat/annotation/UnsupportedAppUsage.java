package android.compat.annotation;

/** the AOSP annotation libcore's org.json carries (source-only here) */
@java.lang.annotation.Retention(java.lang.annotation.RetentionPolicy.SOURCE)
public @interface UnsupportedAppUsage {
    int maxTargetSdk() default Integer.MAX_VALUE;
    long trackingBug() default 0;
    String expectedSignature() default "";
    String implicitMember() default "";
    String publicAlternatives() default "";
    String overrideSourcePosition() default "";
}
