// Compile-only stand-in (tests/build.sh; never packaged): frameworks/base lineage-24.0
// core/java/android/hardware/devicestate/DeviceStateManager.java (@SystemApi; requestBaseStateOverride and
// cancelBaseStateOverride are @TestApi and need CONTROL_DEVICE_STATE)
package android.hardware.devicestate;

import java.util.List;
import java.util.concurrent.Executor;

public final class DeviceStateManager {
    public List<DeviceState> getSupportedDeviceStates() { throw new RuntimeException("stub"); }
    public void requestBaseStateOverride(DeviceStateRequest request, Executor executor, DeviceStateRequest.Callback callback) { throw new RuntimeException("stub"); }
    public void cancelBaseStateOverride() { throw new RuntimeException("stub"); }
    public void registerCallback(Executor executor, DeviceStateCallback callback) { throw new RuntimeException("stub"); }
    public void unregisterCallback(DeviceStateCallback callback) { throw new RuntimeException("stub"); }

    public interface DeviceStateCallback {
        default void onSupportedStatesChanged(List<DeviceState> supportedStates) {}
        void onDeviceStateChanged(DeviceState state);
    }
}
