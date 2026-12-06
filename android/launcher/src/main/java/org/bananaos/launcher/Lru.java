package org.bananaos.launcher;

import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Predicate;

/**
 * A small least-recently-used map, bounded by entry count (Apps' icons, Switcher's labels). get() moves the entry to the
 * young end without allocating; put() past the bound drops the oldest. Thread-safe (every method is synchronized), plain
 * Java so the host tests (tests/java) run it on a PC.
 */
final class Lru<K, V> {
    private final int max;
    private final LinkedHashMap<K, V> map;

    Lru(int max) {
        if (max < 1) throw new IllegalArgumentException("max < 1");
        this.max = max;
        this.map = new LinkedHashMap<K, V>(16, 0.75f, true) {
            @Override protected boolean removeEldestEntry(Map.Entry<K, V> eldest) { return size() > Lru.this.max; }
        };
    }

    synchronized V get(K k) { return map.get(k); }
    /** a null value removes the key */
    synchronized void put(K k, V v) { if (v == null) map.remove(k); else map.put(k, v); }
    synchronized void remove(K k) { map.remove(k); }
    synchronized void clear() { map.clear(); }
    synchronized int size() { return map.size(); }
    int max() { return max; }

    /** drops every entry whose key the test accepts (a package's icons after it changed) */
    synchronized void removeIf(Predicate<K> test) { map.keySet().removeIf(test); }
}
