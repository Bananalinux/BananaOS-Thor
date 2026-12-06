// Compile-only stand-in (tests/build.sh; never packaged): frameworks/base lineage-24.0
// core/java/android/hardware/devicestate/DeviceStateRequest.java (@SystemApi)
package android.hardware.devicestate;

public final class DeviceStateRequest {
    public static Builder newBuilder(int requestedState) { throw new RuntimeException("stub"); }

    public static final class Builder {
        public Builder setFlags(int flags) { throw new RuntimeException("stub"); }
        public DeviceStateRequest build() { throw new RuntimeException("stub"); }
    }

    public interface Callback {
        default void onRequestActivated(DeviceStateRequest request) {}
        default void onRequestSuspended(DeviceStateRequest request) {}
        default void onRequestCanceled(DeviceStateRequest request) {}
    }
}
