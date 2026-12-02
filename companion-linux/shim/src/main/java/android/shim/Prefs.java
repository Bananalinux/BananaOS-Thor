package android.shim;

import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.*;

/** SharedPreferences in a JSON file (shared_prefs/<name>.json), with Android's typing, apply/commit and listeners (on the main thread). */
public final class Prefs implements SharedPreferences {
    private static final Map<File, Prefs> open = new HashMap<>();

    public static synchronized Prefs get(File dir, String name) {
        File f = new File(dir, name + ".json");
        return open.computeIfAbsent(f, Prefs::new);
    }

    /** test hook: forget every open file (a new app's prefs) */
    public static synchronized void reset() { open.clear(); }

    private final File file;
    private final Map<String, Object> map = new HashMap<>();
    private final Set<OnSharedPreferenceChangeListener> listeners = Collections.synchronizedSet(Collections.newSetFromMap(new WeakHashMap<>()));

    private Prefs(File file) {
        this.file = file;
        if (file.isFile()) {
            try {
                JSONObject o = new JSONObject(Files.readString(file.toPath()));
                for (java.util.Iterator<String> it = o.keys(); it.hasNext(); ) { String k = it.next();
                    JSONObject v = o.getJSONObject(k);
                    String t = v.getString("t");
                    switch (t) {
                        case "b" -> map.put(k, v.getBoolean("v"));
                        case "i" -> map.put(k, v.getInt("v"));
                        case "l" -> map.put(k, v.getLong("v"));
                        case "f" -> map.put(k, (float) v.getDouble("v"));
                        case "s" -> map.put(k, v.getString("v"));
                        case "ss" -> { Set<String> s = new HashSet<>(); JSONArray a = v.getJSONArray("v"); for (int i = 0; i < a.length(); i++) s.add(a.getString(i)); map.put(k, s); }
                        default -> { }
                    }
                }
            } catch (IOException | org.json.JSONException | RuntimeException e) {
                android.util.Log.w("Prefs", "unreadable " + file + ": " + e.getMessage());
            }
        }
    }

    private synchronized void save() {
        JSONObject o;
        try { o = json(); } catch (org.json.JSONException e) { android.util.Log.w("Prefs", "can't save " + file + ": " + e.getMessage()); return; }
        try {
            file.getParentFile().mkdirs();
            File tmp = new File(file.getPath() + ".tmp");
            Files.writeString(tmp.toPath(), o.toString(), StandardCharsets.UTF_8);
            Files.move(tmp.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } catch (IOException ex) {
            android.util.Log.w("Prefs", "can't save " + file + ": " + ex.getMessage());
        }
    }

    private JSONObject json() throws org.json.JSONException {
        JSONObject o = new JSONObject();
        for (Map.Entry<String, Object> e : map.entrySet()) {
            Object v = e.getValue();
            JSONObject j = new JSONObject();
            if (v instanceof Boolean) j.put("t", "b");
            else if (v instanceof Integer) j.put("t", "i");
            else if (v instanceof Long) j.put("t", "l");
            else if (v instanceof Float) j.put("t", "f");
            else if (v instanceof String) j.put("t", "s");
            else if (v instanceof Set<?> s) { j.put("t", "ss"); j.put("v", new JSONArray(s)); o.put(e.getKey(), j); continue; }
            j.put("v", v);
            o.put(e.getKey(), j);
        }
        return o;
    }

    @Override public synchronized Map<String, ?> getAll() { return new HashMap<>(map); }
    @Override public synchronized String getString(String key, String defValue) { Object v = map.get(key); return v != null ? (String) v : defValue; }
    @SuppressWarnings("unchecked")
    @Override public synchronized Set<String> getStringSet(String key, Set<String> defValues) { Object v = map.get(key); return v != null ? (Set<String>) v : defValues; }
    @Override public synchronized int getInt(String key, int defValue) { Object v = map.get(key); return v != null ? (Integer) v : defValue; }
    @Override public synchronized long getLong(String key, long defValue) { Object v = map.get(key); return v != null ? (Long) v : defValue; }
    @Override public synchronized float getFloat(String key, float defValue) { Object v = map.get(key); return v != null ? (Float) v : defValue; }
    @Override public synchronized boolean getBoolean(String key, boolean defValue) { Object v = map.get(key); return v != null ? (Boolean) v : defValue; }
    @Override public synchronized boolean contains(String key) { return map.containsKey(key); }
    @Override public void registerOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener l) { listeners.add(l); }
    @Override public void unregisterOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener l) { listeners.remove(l); }

    @Override public Editor edit() { return new Ed(); }

    private final class Ed implements Editor {
        private final Map<String, Object> mods = new HashMap<>();
        private boolean clear;
        private final Object REMOVE = new Object();

        @Override public Editor putString(String key, String value) { mods.put(key, value == null ? REMOVE : value); return this; }
        @Override public Editor putStringSet(String key, Set<String> values) { mods.put(key, values == null ? REMOVE : new HashSet<>(values)); return this; }
        @Override public Editor putInt(String key, int value) { mods.put(key, value); return this; }
        @Override public Editor putLong(String key, long value) { mods.put(key, value); return this; }
        @Override public Editor putFloat(String key, float value) { mods.put(key, value); return this; }
        @Override public Editor putBoolean(String key, boolean value) { mods.put(key, value); return this; }
        @Override public Editor remove(String key) { mods.put(key, REMOVE); return this; }
        @Override public Editor clear() { clear = true; return this; }

        private List<String> commitToMemory() {
            List<String> changed = new ArrayList<>();
            synchronized (Prefs.this) {
                if (clear && !map.isEmpty()) { map.clear(); }
                for (Map.Entry<String, Object> e : mods.entrySet()) {
                    Object v = e.getValue();
                    if (v == REMOVE) { if (map.remove(e.getKey()) != null) changed.add(e.getKey()); }
                    else if (!v.equals(map.get(e.getKey()))) { map.put(e.getKey(), v); changed.add(e.getKey()); }
                }
            }
            return changed;
        }

        private void notifyListeners(List<String> keys, boolean cleared) {
            if (listeners.isEmpty() || (keys.isEmpty() && !cleared)) return;
            Runnable r = () -> {
                List<OnSharedPreferenceChangeListener> ls;
                synchronized (listeners) { ls = new ArrayList<>(listeners); }
                if (cleared) for (OnSharedPreferenceChangeListener l : ls) l.onSharedPreferenceChanged(Prefs.this, null);
                for (int i = keys.size() - 1; i >= 0; i--) for (OnSharedPreferenceChangeListener l : ls) l.onSharedPreferenceChanged(Prefs.this, keys.get(i));
            };
            if (Looper.getMainLooper().isCurrentThread()) r.run(); else new Handler(Looper.getMainLooper()).post(r);
        }

        @Override public boolean commit() { List<String> k = commitToMemory(); save(); notifyListeners(k, clear); return true; }
        @Override public void apply() { List<String> k = commitToMemory(); save(); notifyListeners(k, clear); }
    }
}
