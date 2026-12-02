package android.content.res;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;

public class AssetManager {
    private final File root;

    public AssetManager(String rootPath) {
        this.root = new File(rootPath);
    }

    private File resolve(String fileName) {
        String clean = fileName;
        while (clean.startsWith("/")) clean = clean.substring(1);
        return new File(root, clean);
    }

    public InputStream open(String fileName) throws IOException {
        File f = resolve(fileName);
        if (!f.isFile()) throw new IOException("Asset not found: " + f.getAbsolutePath());
        return new FileInputStream(f);
    }

    public AssetFileDescriptor openFd(String fileName) throws IOException {
        File f = resolve(fileName);
        if (!f.isFile()) throw new IOException("Asset not found: " + f.getAbsolutePath());
        return new AssetFileDescriptor(f);
    }
}
