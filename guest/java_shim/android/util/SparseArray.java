package android.util;

import java.util.TreeMap;

public class SparseArray<E> {
    private final TreeMap<Integer, E> map = new TreeMap<Integer, E>();

    public SparseArray() {}
    public SparseArray(int initialCapacity) {}

    public E get(int key) { return map.get(key); }
    public E get(int key, E valueIfKeyNotFound) {
        E v = map.get(key);
        return v != null ? v : valueIfKeyNotFound;
    }
    public void put(int key, E value) { map.put(key, value); }
    public void delete(int key) { map.remove(key); }
    public void remove(int key) { map.remove(key); }
    public int size() { return map.size(); }
    public void clear() { map.clear(); }

    public E valueAt(int index) {
        int i = 0;
        for (E v : map.values()) {
            if (i++ == index) return v;
        }
        return null;
    }

    public int keyAt(int index) {
        int i = 0;
        for (Integer k : map.keySet()) {
            if (i++ == index) return k.intValue();
        }
        return 0;
    }
}
