package android.os;

/** Power: wake locks are bookkeeping only (the Linux host keeps the screen on itself); no thermal throttling reported. */
public final class PowerManager {
    public static final int PARTIAL_WAKE_LOCK = 1, SCREEN_DIM_WAKE_LOCK = 6, SCREEN_BRIGHT_WAKE_LOCK = 10, FULL_WAKE_LOCK = 26, ACQUIRE_CAUSES_WAKEUP = 0x10000000;
    public static final int THERMAL_STATUS_NONE = 0, THERMAL_STATUS_LIGHT = 1, THERMAL_STATUS_MODERATE = 2, THERMAL_STATUS_SEVERE = 3,
        THERMAL_STATUS_CRITICAL = 4, THERMAL_STATUS_EMERGENCY = 5, THERMAL_STATUS_SHUTDOWN = 6;

    public PowerManager() {}

    public final class WakeLock {
        private int count; private boolean refCounted = true;
        public void acquire() { count++; }
        public void acquire(long timeout) { count++; }
        public void release() { if (count > 0) count = refCounted ? count - 1 : 0; }
        public void release(int flags) { release(); }
        public boolean isHeld() { return count > 0; }
        public void setReferenceCounted(boolean value) { refCounted = value; }
    }

    public WakeLock newWakeLock(int levelAndFlags, String tag) { return new WakeLock(); }
    public boolean isInteractive() { return true; }
    public boolean isScreenOn() { return true; }
    public boolean isPowerSaveMode() { return false; }
    public int getCurrentThermalStatus() { return THERMAL_STATUS_NONE; }
    public float getThermalHeadroom(int forecastSeconds) { return Float.NaN; }
}
