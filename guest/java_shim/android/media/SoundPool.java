package android.media;

import android.content.res.AssetFileDescriptor;
import android.os.Handler;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import unapk.NativeBridge;

public class SoundPool {
    public interface OnLoadCompleteListener {
        void onLoadComplete(SoundPool soundPool, int sampleId, int status);
    }

    private OnLoadCompleteListener loadListener;

    public SoundPool(int maxStreams, int streamType, int srcQuality) {
        NativeBridge.ensureLoaded();
    }

    public void setOnLoadCompleteListener(OnLoadCompleteListener listener) {
        this.loadListener = listener;
    }

    public int load(AssetFileDescriptor afd, int priority) {
        if (afd == null || afd.getFile() == null) return 0;
        try {
            File f = afd.getFile();
            ByteArrayOutputStream bos = new ByteArrayOutputStream((int) f.length());
            try (FileInputStream fis = new FileInputStream(f)) {
                byte[] buf = new byte[16384];
                int n;
                while ((n = fis.read(buf)) > 0) bos.write(buf, 0, n);
            }
            final int sid = NativeBridge.soundLoadOgg(bos.toByteArray());
            final OnLoadCompleteListener cb = loadListener;
            if (sid > 0 && cb != null) {
                Handler.postImmediate(new Runnable() {
                    public void run() { cb.onLoadComplete(SoundPool.this, sid, 0); }
                });
            }
            return sid;
        } catch (Exception e) {
            System.err.println("[SoundPool] load failed: " + e);
            return 0;
        }
    }

    public int play(int soundID, float leftVolume, float rightVolume, int priority, int loop, float rate) {
        return NativeBridge.soundPlay(soundID, leftVolume, rightVolume, loop, rate);
    }

    public void stop(int streamID) {
        NativeBridge.soundStop(streamID);
    }

    public boolean unload(int soundID) {
        return NativeBridge.soundUnload(soundID);
    }

    public void release() {
        NativeBridge.soundRelease();
    }
}
