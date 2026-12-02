package android.view;

import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

/** Input devices the host registers (the Thor's touchscreen and pad); the companion reads ids, names and sources. */
public final class InputDevice implements android.os.Parcelable {
    public static final int SOURCE_CLASS_BUTTON = 0x1, SOURCE_CLASS_POINTER = 0x2, SOURCE_CLASS_JOYSTICK = 0x10;
    public static final int SOURCE_UNKNOWN = 0, SOURCE_KEYBOARD = 0x101, SOURCE_DPAD = 0x201, SOURCE_GAMEPAD = 0x401, SOURCE_TOUCHSCREEN = 0x1002,
        SOURCE_MOUSE = 0x2002, SOURCE_STYLUS = 0x4002, SOURCE_TOUCHPAD = 0x100008, SOURCE_JOYSTICK = 0x1000010, SOURCE_ANY = 0xffffff00;
    public static final int KEYBOARD_TYPE_NONE = 0, KEYBOARD_TYPE_NON_ALPHABETIC = 1, KEYBOARD_TYPE_ALPHABETIC = 2;

    private static final Map<Integer, InputDevice> devices = new ConcurrentHashMap<>();

    private final int id, vendorId, productId, sources;
    private final String name;

    public InputDevice(int id, String name, int vendorId, int productId, int sources) {
        this.id = id; this.name = name; this.vendorId = vendorId; this.productId = productId; this.sources = sources;
    }

    /** the host adds / removes devices */
    public static void register(InputDevice d) { devices.put(d.id, d); }
    public static void unregister(int id) { devices.remove(id); }

    public static InputDevice getDevice(int id) { return devices.get(id); }
    public static int[] getDeviceIds() { return devices.keySet().stream().mapToInt(Integer::intValue).sorted().toArray(); }

    public int getId() { return id; }
    public String getName() { return name; }
    public String getDescriptor() { return name + ":" + vendorId + ":" + productId; }
    public int getVendorId() { return vendorId; }
    public int getProductId() { return productId; }
    public int getSources() { return sources; }
    public boolean supportsSource(int source) { return (sources & source) == source; }
    public boolean isVirtual() { return id < 0; }
    public boolean isExternal() { return true; }
    public boolean isEnabled() { return true; }
    public int getKeyboardType() { return (sources & SOURCE_KEYBOARD) == SOURCE_KEYBOARD ? KEYBOARD_TYPE_NON_ALPHABETIC : KEYBOARD_TYPE_NONE; }
    public boolean[] hasKeys(int... keys) { boolean[] r = new boolean[keys.length]; java.util.Arrays.fill(r, (sources & SOURCE_GAMEPAD) != 0); return r; }
    @Override public String toString() { return "InputDevice{" + id + " " + name + "}"; }
}
