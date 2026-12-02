package android.view;

public class Window {
    public static final int FEATURE_NO_TITLE = 1;
    private int flags;

    public boolean requestFeature(int featureId) { return true; }
    public void addFlags(int flags) { this.flags |= flags; }
    public void clearFlags(int flags) { this.flags &= ~flags; }
    public void setFlags(int flags, int mask) { this.flags = (this.flags & ~mask) | (flags & mask); }
}
