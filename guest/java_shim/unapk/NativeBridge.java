package unapk;

public final class NativeBridge {
    private static boolean loaded = false;

    public static synchronized void ensureLoaded() {
        if (loaded) return;
        System.loadLibrary("GLESv2");
        System.loadLibrary("unapk_java");
        loaded = true;
    }

    public static native void swapBuffers();
    public static native void glTexSubImage2DBytes(int target, int level, int xoffset, int yoffset,
                                                   int width, int height, int format, int type, byte[] data);
    public static native byte[] decodePng(byte[] pngBytes, int[] outWH, boolean boundsOnly);

    public static native void paceFrame(long periodNs, long spinNs);

    public static native void startInput();
    public static native boolean pollInput(int[] outInt, float[] outFloat);
    public static native void sendJson(String json);

    public static native int soundLoadOgg(byte[] oggBytes);
    public static native int soundPlay(int soundId, float volL, float volR, int loop, float rate);
    public static native void soundStop(int streamId);
    public static native boolean soundUnload(int soundId);
    public static native void soundRelease();
}
