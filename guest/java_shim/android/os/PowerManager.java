package android.os;

public class PowerManager {
    public final class WakeLock {
        private boolean held = false;
        public void acquire() { held = true; }
        public void release() { held = false; }
        public boolean isHeld() { return held; }
    }

    public WakeLock newWakeLock(int levelAndFlags, String tag) {
        return new WakeLock();
    }
}
