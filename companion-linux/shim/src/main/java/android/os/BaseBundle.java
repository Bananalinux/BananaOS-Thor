package android.os;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Set;

/** android.os.BaseBundle: a typed map. */
public class BaseBundle {
    final Map<String, Object> map = new LinkedHashMap<>();

    public BaseBundle() {}

    public int size() { return map.size(); }
    public boolean isEmpty() { return map.isEmpty(); }
    public void clear() { map.clear(); }
    public boolean containsKey(String key) { return map.containsKey(key); }
    public Object get(String key) { return map.get(key); }
    public void remove(String key) { map.remove(key); }
    public Set<String> keySet() { return map.keySet(); }
    public void putAll(PersistableBundle bundle) { map.putAll(bundle.map); }

    public void putBoolean(String key, boolean value) { map.put(key, value); }
    public void putInt(String key, int value) { map.put(key, value); }
    public void putLong(String key, long value) { map.put(key, value); }
    public void putDouble(String key, double value) { map.put(key, value); }
    public void putString(String key, String value) { map.put(key, value); }
    public void putStringArray(String key, String[] value) { map.put(key, value); }
    public void putIntArray(String key, int[] value) { map.put(key, value); }
    public void putLongArray(String key, long[] value) { map.put(key, value); }

    private <T> T typed(String key, Class<T> c, T def) { Object o = map.get(key); return c.isInstance(o) ? c.cast(o) : def; }
    public boolean getBoolean(String key) { return getBoolean(key, false); }
    public boolean getBoolean(String key, boolean def) { return typed(key, Boolean.class, def); }
    public int getInt(String key) { return getInt(key, 0); }
    public int getInt(String key, int def) { return typed(key, Integer.class, def); }
    public long getLong(String key) { return getLong(key, 0L); }
    public long getLong(String key, long def) { return typed(key, Long.class, def); }
    public double getDouble(String key) { return getDouble(key, 0.0); }
    public double getDouble(String key, double def) { return typed(key, Double.class, def); }
    public String getString(String key) { return typed(key, String.class, null); }
    public String getString(String key, String def) { String s = getString(key); return s == null ? def : s; }
    public String[] getStringArray(String key) { return typed(key, String[].class, null); }
    public int[] getIntArray(String key) { return typed(key, int[].class, null); }
    public long[] getLongArray(String key) { return typed(key, long[].class, null); }
    @SuppressWarnings("unchecked")
    public ArrayList<String> getStringArrayList(String key) { return typed(key, ArrayList.class, null); }
}
