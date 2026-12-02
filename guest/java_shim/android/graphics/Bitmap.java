package android.graphics;

public final class Bitmap {
    public enum Config {
        ALPHA_8, RGB_565, ARGB_4444, ARGB_8888
    }

    private final int width;
    private final int height;
    private final Config config;
    private byte[] rgba;
    private boolean recycled = false;

    public Bitmap(int width, int height, Config config, byte[] rgba) {
        this.width = width;
        this.height = height;
        this.config = config != null ? config : Config.ARGB_8888;
        this.rgba = (rgba != null) ? rgba : new byte[width * height * 4];
    }

    public static Bitmap createBitmap(int width, int height, Config config) {
        return new Bitmap(width, height, config, new byte[width * height * 4]);
    }

    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public Config getConfig() { return config; }
    public byte[] getRgbaBytes() { return rgba; }

    public void getPixels(int[] pixels, int offset, int stride, int x, int y, int w, int h) {
        if (rgba == null || pixels == null) return;
        for (int row = 0; row < h; row++) {
            int sy = y + row;
            if (sy < 0 || sy >= height) continue;
            for (int col = 0; col < w; col++) {
                int sx = x + col;
                if (sx < 0 || sx >= width) continue;
                int si = (sy * width + sx) * 4;
                int r = rgba[si] & 0xFF;
                int g = rgba[si + 1] & 0xFF;
                int b = rgba[si + 2] & 0xFF;
                int a = rgba[si + 3] & 0xFF;
                pixels[offset + row * stride + col] = (a << 24) | (r << 16) | (g << 8) | b;
            }
        }
    }

    public void recycle() {
        recycled = true;
        rgba = null;
    }

    public boolean isRecycled() { return recycled; }
}
