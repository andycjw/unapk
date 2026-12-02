package android.graphics;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import unapk.NativeBridge;

public class BitmapFactory {
    public static class Options {
        public boolean inJustDecodeBounds;
        public Bitmap.Config inPreferredConfig = Bitmap.Config.ARGB_8888;
        public int outWidth;
        public int outHeight;
    }

    public static Bitmap decodeStream(InputStream is) {
        return decodeStream(is, null, null);
    }

    public static Bitmap decodeStream(InputStream is, Rect outPadding, Options opts) {
        if (is == null) return null;
        try {
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            int n;
            while ((n = is.read(buf)) > 0) bos.write(buf, 0, n);
            byte[] raw = bos.toByteArray();
            int[] wh = new int[2];
            boolean boundsOnly = (opts != null && opts.inJustDecodeBounds);
            byte[] rgba = NativeBridge.decodePng(raw, wh, boundsOnly);
            if (opts != null) {
                opts.outWidth = wh[0];
                opts.outHeight = wh[1];
            }
            if (boundsOnly) return null;
            if (rgba == null || wh[0] <= 0 || wh[1] <= 0) return null;
            Bitmap.Config cfg = (opts != null && opts.inPreferredConfig != null)
                ? opts.inPreferredConfig : Bitmap.Config.ARGB_8888;
            return new Bitmap(wh[0], wh[1], cfg, rgba);
        } catch (Exception e) {
            System.err.println("[BitmapFactory] decodeStream failed: " + e);
            return null;
        }
    }
}
