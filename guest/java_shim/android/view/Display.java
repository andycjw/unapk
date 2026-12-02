package android.view;

import android.util.DisplayMetrics;

public class Display {
    private final int width;
    private final int height;

    public Display(int width, int height) {
        this.width = width;
        this.height = height;
    }

    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public int getRotation() { return 0; }
    public void getMetrics(DisplayMetrics outMetrics) {
        if (outMetrics != null) {
            outMetrics.widthPixels = width;
            outMetrics.heightPixels = height;
            outMetrics.density = 2.0f;
            outMetrics.densityDpi = 320;
        }
    }
}
