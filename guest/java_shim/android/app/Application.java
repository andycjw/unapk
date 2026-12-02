package android.app;

import android.content.Context;
import android.content.res.AssetManager;
import android.content.res.Resources;

public class Application extends Context {
    public Application(String pkg, String assetsRoot, String dataDir) {
        super(pkg, new AssetManager(assetsRoot), new Resources(assetsRoot), dataDir);
    }
}
