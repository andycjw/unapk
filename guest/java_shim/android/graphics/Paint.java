package android.graphics;

public class Paint {
    public static class FontMetrics {
        public float top;
        public float ascent = -12.0f;
        public float descent = 4.0f;
        public float bottom = 4.0f;
        public float leading = 0.0f;
    }

    public FontMetrics getFontMetrics() { return new FontMetrics(); }
}
