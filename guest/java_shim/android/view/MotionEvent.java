package android.view;

public final class MotionEvent {
    public static final int ACTION_DOWN = 0;
    public static final int ACTION_UP = 1;
    public static final int ACTION_MOVE = 2;
    public static final int ACTION_CANCEL = 3;
    public static final int ACTION_MASK = 0xFF;

    private int action;
    private float x;
    private float y;
    private int pointerId;

    private MotionEvent(int action, float x, float y, int pointerId) {
        this.action = action;
        this.x = x;
        this.y = y;
        this.pointerId = pointerId;
    }

    public static MotionEvent create(int action, float x, float y, int pointerId) {
        return new MotionEvent(action, x, y, pointerId);
    }

    public static MotionEvent obtain(MotionEvent o) {
        if (o == null) return new MotionEvent(ACTION_CANCEL, 0, 0, 0);
        return new MotionEvent(o.action, o.x, o.y, o.pointerId);
    }

    public int getAction() { return action; }
    public int getPointerCount() { return 1; }
    public int getPointerId(int pointerIndex) { return pointerId; }
    public float getX() { return x; }
    public float getX(int pointerIndex) { return x; }
    public float getY() { return y; }
    public float getY(int pointerIndex) { return y; }
    public void recycle() {}
}
