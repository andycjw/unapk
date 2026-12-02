package android.content;

import android.content.res.AssetManager;
import android.content.res.Resources;
import android.hardware.SensorManager;
import android.media.AudioManager;
import android.os.PowerManager;
import java.io.File;
import java.util.HashMap;
import java.util.Map;

public class Context {
    public static final String POWER_SERVICE = "power";
    public static final String WINDOW_SERVICE = "window";
    public static final String AUDIO_SERVICE = "audio";
    public static final String SENSOR_SERVICE = "sensor";
    public static final int MODE_PRIVATE = 0;

    private String pkg;
    private AssetManager assets;
    private Resources resources;
    private String dataDir;
    private final Map<String, SharedPreferences> prefsCache = new HashMap<String, SharedPreferences>();
    private final PowerManager powerManager = new PowerManager();
    private final AudioManager audioManager = new AudioManager();
    private final SensorManager sensorManager = new SensorManager();

    public Context() {}

    protected Context(String pkg, AssetManager assets, Resources resources, String dataDir) {
        this.pkg = pkg;
        this.assets = assets;
        this.resources = resources;
        this.dataDir = dataDir;
    }

    protected void copyFrom(Context other) {
        this.pkg = other.pkg;
        this.assets = other.assets;
        this.resources = other.resources;
        this.dataDir = other.dataDir;
    }

    public AssetManager getAssets() {
        return assets;
    }

    public Resources getResources() {
        return resources;
    }

    public String getPackageName() {
        return pkg != null ? pkg : "com.unapk.app";
    }

    public Context getApplicationContext() {
        return this;
    }

    public Object getSystemService(String name) {
        if (POWER_SERVICE.equals(name)) return powerManager;
        if (AUDIO_SERVICE.equals(name)) return audioManager;
        if (SENSOR_SERVICE.equals(name)) return sensorManager;
        return null;
    }

    public synchronized SharedPreferences getSharedPreferences(String name, int mode) {
        String key = (name == null || name.isEmpty()) ? "default" : name;
        SharedPreferences sp = prefsCache.get(key);
        if (sp == null) {
            String safe = key.replace('/', '_');
            File f = new File((dataDir != null ? dataDir : "/tmp") + "/shared_prefs/" + safe + ".properties");
            sp = new SharedPreferences.FileImpl(f);
            prefsCache.put(key, sp);
        }
        return sp;
    }
}
