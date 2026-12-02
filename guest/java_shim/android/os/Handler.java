package android.os;

import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;

public class Handler {
    private static final class Entry {
        final Runnable r;
        final long dueMs;
        Entry(Runnable r, long dueMs) { this.r = r; this.dueMs = dueMs; }
    }

    private static final List<Entry> sQueue = new ArrayList<Entry>();

    public Handler() {}
    public Handler(Looper looper) {}

    public static void postImmediate(Runnable r) {
        if (r == null) return;
        synchronized (sQueue) { sQueue.add(new Entry(r, 0L)); }
    }

    public boolean post(Runnable r) {
        return postDelayed(r, 0L);
    }

    public boolean postDelayed(Runnable r, long delayMillis) {
        if (r == null) return false;
        long due = (delayMillis <= 0) ? 0L : (System.currentTimeMillis() + delayMillis);
        synchronized (sQueue) { sQueue.add(new Entry(r, due)); }
        return true;
    }

    public static void drainAll() {
        List<Runnable> ready = null;
        long now = System.currentTimeMillis();
        synchronized (sQueue) {
            Iterator<Entry> it = sQueue.iterator();
            while (it.hasNext()) {
                Entry e = it.next();
                if (e.dueMs <= now) {
                    if (ready == null) ready = new ArrayList<Runnable>();
                    ready.add(e.r);
                    it.remove();
                }
            }
        }
        if (ready != null) {
            for (Runnable r : ready) {
                try { r.run(); } catch (Throwable t) { t.printStackTrace(); }
            }
        }
    }
}
