package android.content;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.HashSet;
import java.util.Properties;
import java.util.Set;

public interface SharedPreferences {
    interface Editor {
        Editor putInt(String key, int value);
        Editor putLong(String key, long value);
        Editor putFloat(String key, float value);
        Editor putBoolean(String key, boolean value);
        Editor putString(String key, String value);
        Editor remove(String key);
        Editor clear();
        boolean commit();
        void apply();
    }

    int getInt(String key, int defValue);
    long getLong(String key, long defValue);
    float getFloat(String key, float defValue);
    boolean getBoolean(String key, boolean defValue);
    String getString(String key, String defValue);
    boolean contains(String key);
    Editor edit();

    final class FileImpl implements SharedPreferences {
        private final File file;
        private final Properties props = new Properties();

        public FileImpl(File file) {
            this.file = file;
            if (file != null && file.isFile()) {
                try (FileInputStream fis = new FileInputStream(file)) {
                    props.load(fis);
                } catch (Exception ignored) {}
            }
        }

        public synchronized int getInt(String key, int defValue) {
            String v = props.getProperty(key);
            if (v == null) return defValue;
            try { return Integer.parseInt(v.trim()); } catch (Exception e) { return defValue; }
        }
        public synchronized long getLong(String key, long defValue) {
            String v = props.getProperty(key);
            if (v == null) return defValue;
            try { return Long.parseLong(v.trim()); } catch (Exception e) { return defValue; }
        }
        public synchronized float getFloat(String key, float defValue) {
            String v = props.getProperty(key);
            if (v == null) return defValue;
            try { return Float.parseFloat(v.trim()); } catch (Exception e) { return defValue; }
        }
        public synchronized boolean getBoolean(String key, boolean defValue) {
            String v = props.getProperty(key);
            if (v == null) return defValue;
            return Boolean.parseBoolean(v.trim());
        }
        public synchronized String getString(String key, String defValue) {
            return props.getProperty(key, defValue);
        }
        public synchronized boolean contains(String key) {
            return props.containsKey(key);
        }
        public Editor edit() {
            return new Editor() {
                private final Properties pending = new Properties();
                private final Set<String> removed = new HashSet<String>();
                private boolean cleared = false;
                public Editor putInt(String k, int v) { removed.remove(k); pending.setProperty(k, Integer.toString(v)); return this; }
                public Editor putLong(String k, long v) { removed.remove(k); pending.setProperty(k, Long.toString(v)); return this; }
                public Editor putFloat(String k, float v) { removed.remove(k); pending.setProperty(k, Float.toString(v)); return this; }
                public Editor putBoolean(String k, boolean v) { removed.remove(k); pending.setProperty(k, Boolean.toString(v)); return this; }
                public Editor putString(String k, String v) {
                    if (v == null) return remove(k);
                    removed.remove(k); pending.setProperty(k, v); return this;
                }
                public Editor remove(String k) { pending.remove(k); removed.add(k); return this; }
                public Editor clear() { cleared = true; pending.clear(); removed.clear(); return this; }
                public void apply() { commit(); }
                public boolean commit() {
                    synchronized (FileImpl.this) {
                        if (cleared) props.clear();
                        for (String k : removed) props.remove(k);
                        for (String k : pending.stringPropertyNames()) props.setProperty(k, pending.getProperty(k));
                        if (file != null) {
                            try {
                                File parent = file.getParentFile();
                                if (parent != null) parent.mkdirs();
                                File tmp = new File(file.getAbsolutePath() + ".tmp");
                                try (FileOutputStream fos = new FileOutputStream(tmp)) {
                                    props.store(fos, "unapk SharedPreferences");
                                }
                                if (!tmp.renameTo(file)) {
                                    try (FileOutputStream fos = new FileOutputStream(file)) {
                                        props.store(fos, "unapk SharedPreferences");
                                    }
                                    tmp.delete();
                                }
                            } catch (Exception e) { return false; }
                        }
                        return true;
                    }
                }
            };
        }
    }
}
