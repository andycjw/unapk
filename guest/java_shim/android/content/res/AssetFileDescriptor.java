package android.content.res;

import java.io.File;
import java.io.IOException;

public class AssetFileDescriptor {
    private final File file;

    public AssetFileDescriptor(File file) {
        this.file = file;
    }

    public File getFile() {
        return file;
    }

    public long getStartOffset() { return 0; }
    public long getLength() { return file != null ? file.length() : 0; }
    public void close() throws IOException {}
}
