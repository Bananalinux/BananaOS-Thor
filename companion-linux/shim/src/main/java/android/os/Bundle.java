package android.os;

import java.io.Serializable;
import java.util.ArrayList;

public final class Bundle extends BaseBundle implements Cloneable, Parcelable {
    public static final Bundle EMPTY = new Bundle();

    public Bundle() {}
    public Bundle(Bundle b) { if (b != null) map.putAll(b.map); }
    public Bundle(int capacity) {}

    public void putAll(Bundle b) { map.putAll(b.map); }
    public void putFloat(String key, float value) { map.put(key, value); }
    public void putChar(String key, char value) { map.put(key, value); }
    public void putByte(String key, byte value) { map.put(key, value); }
    public void putCharSequence(String key, CharSequence value) { map.put(key, value); }
    public void putBundle(String key, Bundle value) { map.put(key, value); }
    public void putParcelable(String key, Parcelable value) { map.put(key, value); }
    public void putSerializable(String key, Serializable value) { map.put(key, value); }
    public void putByteArray(String key, byte[] value) { map.put(key, value); }
    public void putFloatArray(String key, float[] value) { map.put(key, value); }
    public void putStringArrayList(String key, ArrayList<String> value) { map.put(key, value); }
    public void putIntegerArrayList(String key, ArrayList<Integer> value) { map.put(key, value); }

    public float getFloat(String key) { return getFloat(key, 0f); }
    public float getFloat(String key, float def) { Object o = map.get(key); return o instanceof Float f ? f : def; }
    public CharSequence getCharSequence(String key) { Object o = map.get(key); return o instanceof CharSequence c ? c : null; }
    public Bundle getBundle(String key) { Object o = map.get(key); return o instanceof Bundle b ? b : null; }
    @SuppressWarnings("unchecked")
    public <T extends Parcelable> T getParcelable(String key) { return (T) map.get(key); }
    public <T> T getParcelable(String key, Class<T> clazz) { Object o = map.get(key); return clazz.isInstance(o) ? clazz.cast(o) : null; }
    public Serializable getSerializable(String key) { Object o = map.get(key); return o instanceof Serializable s ? s : null; }
    public byte[] getByteArray(String key) { Object o = map.get(key); return o instanceof byte[] b ? b : null; }
    public float[] getFloatArray(String key) { Object o = map.get(key); return o instanceof float[] f ? f : null; }
    @SuppressWarnings("unchecked")
    public ArrayList<Integer> getIntegerArrayList(String key) { Object o = map.get(key); return o instanceof ArrayList ? (ArrayList<Integer>) o : null; }
    @Override public Object clone() { return new Bundle(this); }
    public Bundle deepCopy() { return new Bundle(this); }
    @Override public String toString() { return "Bundle" + map; }
}
