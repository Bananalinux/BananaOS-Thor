// Compile-only stand-in (tests/compile.sh; never packaged): packages/modules/Wifi framework/java/android/net/wifi/
// WifiManager.java. connect(WifiConfiguration, ActionListener) is a system API (NETWORK_SETTINGS or
// NETWORK_SETUP_WIZARD): this copy, first on the class path, holds only what FirstRunProvider calls.
package android.net.wifi;

import java.util.List;

public class WifiManager {
    public static final String UNKNOWN_SSID = "<unknown ssid>";

    public interface ActionListener {
        void onSuccess();
        void onFailure(int reason);
    }

    public boolean isWifiEnabled() { throw new RuntimeException("stub"); }
    public boolean setWifiEnabled(boolean enabled) { throw new RuntimeException("stub"); }
    public WifiInfo getConnectionInfo() { throw new RuntimeException("stub"); }
    public boolean startScan() { throw new RuntimeException("stub"); }
    public List<ScanResult> getScanResults() { throw new RuntimeException("stub"); }
    public static int calculateSignalLevel(int rssi, int numLevels) { throw new RuntimeException("stub"); }
    public void connect(WifiConfiguration config, ActionListener listener) { throw new RuntimeException("stub"); }
}
