package android.view;

public interface WindowManager {
    Display getDefaultDisplay();

    final class SimpleImpl implements WindowManager {
        private final Display display;
        public SimpleImpl(int w, int h) { this.display = new Display(w, h); }
        public Display getDefaultDisplay() { return display; }
    }
}
