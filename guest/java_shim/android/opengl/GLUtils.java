package android.opengl;

import android.graphics.Bitmap;
import unapk.NativeBridge;

public final class GLUtils {
    public static void texImage2D(int target, int level, Bitmap bitmap, int border) {
        if (bitmap == null) return;
        GLES20.glTexImage2D(target, level, GLES20.GL_RGBA, bitmap.getWidth(), bitmap.getHeight(),
                            border, GLES20.GL_RGBA, GLES20.GL_UNSIGNED_BYTE, null);
        texSubImage2D(target, level, 0, 0, bitmap, GLES20.GL_RGBA, GLES20.GL_UNSIGNED_BYTE);
    }

    public static void texSubImage2D(int target, int level, int xoffset, int yoffset, Bitmap bitmap) {
        texSubImage2D(target, level, xoffset, yoffset, bitmap, GLES20.GL_RGBA, GLES20.GL_UNSIGNED_BYTE);
    }

    public static void texSubImage2D(int target, int level, int xoffset, int yoffset,
                                     Bitmap bitmap, int format, int type) {
        if (bitmap == null) return;
        int w = bitmap.getWidth();
        int h = bitmap.getHeight();
        byte[] rgba = bitmap.getRgbaBytes();
        if (format == GLES20.GL_RGBA && type == GLES20.GL_UNSIGNED_BYTE) {
            NativeBridge.glTexSubImage2DBytes(target, level, xoffset, yoffset, w, h, format, type, rgba);
            return;
        }
        // Convert RGBA8888 to requested packed format (e.g. RGBA4444 or RGB565)
        if (type == GLES20.GL_UNSIGNED_SHORT_4_4_4_4) {
            byte[] out = new byte[w * h * 2];
            for (int i = 0, j = 0; i < w * h * 4; i += 4, j += 2) {
                int r = (rgba[i] & 0xF0) >> 4;
                int g = (rgba[i + 1] & 0xF0) >> 4;
                int b = (rgba[i + 2] & 0xF0) >> 4;
                int a = (rgba[i + 3] & 0xF0) >> 4;
                int v = (r << 12) | (g << 8) | (b << 4) | a;
                out[j] = (byte) (v & 0xFF);
                out[j + 1] = (byte) ((v >> 8) & 0xFF);
            }
            NativeBridge.glTexSubImage2DBytes(target, level, xoffset, yoffset, w, h, GLES20.GL_RGBA, type, out);
        } else if (type == GLES20.GL_UNSIGNED_SHORT_5_6_5) {
            byte[] out = new byte[w * h * 2];
            for (int i = 0, j = 0; i < w * h * 4; i += 4, j += 2) {
                int r = (rgba[i] & 0xFF) >> 3;
                int g = (rgba[i + 1] & 0xFF) >> 2;
                int b = (rgba[i + 2] & 0xFF) >> 3;
                int v = (r << 11) | (g << 5) | b;
                out[j] = (byte) (v & 0xFF);
                out[j + 1] = (byte) ((v >> 8) & 0xFF);
            }
            NativeBridge.glTexSubImage2DBytes(target, level, xoffset, yoffset, w, h, GLES20.GL_RGB, type, out);
        } else {
            NativeBridge.glTexSubImage2DBytes(target, level, xoffset, yoffset, w, h, GLES20.GL_RGBA, GLES20.GL_UNSIGNED_BYTE, rgba);
        }
    }
}
