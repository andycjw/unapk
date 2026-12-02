package android.content.res;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.util.HashMap;
import java.util.Map;
import java.util.Properties;

public class Resources {
    private final File apkAssetsRoot;
    private final Map<Integer, String> rawIndex = new HashMap<Integer, String>();

    public Resources(String assetsDir) {
        File f = new File(assetsDir);
        this.apkAssetsRoot = f.getParentFile() != null ? f.getParentFile() : f;
        File idx = new File(apkAssetsRoot, "res/raw_index.txt");
        if (idx.isFile()) {
            Properties props = new Properties();
            try (FileInputStream fis = new FileInputStream(idx)) {
                props.load(fis);
                for (String k : props.stringPropertyNames()) {
                    try {
                        int id = (int) Long.parseLong(k.trim(), 16);
                        rawIndex.put(id, props.getProperty(k).trim());
                    } catch (Exception ignored) {}
                }
            } catch (Exception ignored) {}
        }
    }

    public InputStream openRawResource(int id) {
        String rel = rawIndex.get(id);
        if (rel != null) {
            File f = new File(apkAssetsRoot, rel);
            if (f.isFile()) {
                try { return new FileInputStream(f); } catch (Exception ignored) {}
            }
        }
        return new ByteArrayInputStream(new byte[0]);
    }
}
