package android.graphics;

public class Canvas {
    private Bitmap bitmap;

    public Canvas() {}
    public Canvas(Bitmap bitmap) { this.bitmap = bitmap; }

    public void setBitmap(Bitmap bitmap) { this.bitmap = bitmap; }
    public void drawRect(float left, float top, float right, float bottom, Paint paint) {}
    public void drawText(String text, float x, float y, Paint paint) {}
}
