package android.os;

/** The battery, read from /sys/class/power_supply on Linux when there is one. */
public class BatteryManager {
    public static final int BATTERY_PROPERTY_CHARGE_COUNTER = 1, BATTERY_PROPERTY_CURRENT_NOW = 2, BATTERY_PROPERTY_CURRENT_AVERAGE = 3,
        BATTERY_PROPERTY_CAPACITY = 4, BATTERY_PROPERTY_ENERGY_COUNTER = 5, BATTERY_PROPERTY_STATUS = 6;
    public static final int BATTERY_STATUS_UNKNOWN = 1, BATTERY_STATUS_CHARGING = 2, BATTERY_STATUS_DISCHARGING = 3, BATTERY_STATUS_NOT_CHARGING = 4, BATTERY_STATUS_FULL = 5;
    public static final String EXTRA_LEVEL = "level", EXTRA_SCALE = "scale", EXTRA_STATUS = "status", EXTRA_PLUGGED = "plugged", EXTRA_TEMPERATURE = "temperature";

    public BatteryManager() {}

    private static java.io.File supply() {
        java.io.File[] l = new java.io.File("/sys/class/power_supply").listFiles();
        if (l != null) for (java.io.File f : l) if (new java.io.File(f, "capacity").canRead()) return f;
        return null;
    }
    private static String read(String name) {
        java.io.File s = supply();
        if (s == null) return null;
        try { return java.nio.file.Files.readString(new java.io.File(s, name).toPath()).trim(); } catch (Exception e) { return null; }
    }
    public int getIntProperty(int id) {
        if (id == BATTERY_PROPERTY_CAPACITY) { String c = read("capacity"); return c == null ? Integer.MIN_VALUE : Integer.parseInt(c); }
        if (id == BATTERY_PROPERTY_STATUS) { String s = read("status"); return s == null ? BATTERY_STATUS_UNKNOWN : s.equals("Charging") ? BATTERY_STATUS_CHARGING : s.equals("Full") ? BATTERY_STATUS_FULL : BATTERY_STATUS_DISCHARGING; }
        return Integer.MIN_VALUE;
    }
    public long getLongProperty(int id) { return getIntProperty(id); }
    public boolean isCharging() { String s = read("status"); return "Charging".equals(s) || "Full".equals(s); }
}
