package android.annotation;

/** the AOSP annotation libcore's org.json carries (source-only here) */
@java.lang.annotation.Retention(java.lang.annotation.RetentionPolicy.SOURCE)
public @interface SystemApi {
    enum Client { PRIVILEGED_APPS, MODULE_LIBRARIES, SYSTEM_SERVER }
    Client client() default Client.PRIVILEGED_APPS;
}
