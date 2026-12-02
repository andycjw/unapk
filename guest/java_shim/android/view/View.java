package android.view;

import android.content.Context;
import android.util.AttributeSet;

public class View {
    public interface OnTouchListener {
        boolean onTouch(View v, MotionEvent event);
    }

    public static class MeasureSpec {
        private static final int MODE_MASK = 0x3 << 30;
        public static final int UNSPECIFIED = 0 << 30;
        public static final int EXACTLY = 1 << 30;
        public static final int AT_MOST = 2 << 30;

        public static int getMode(int measureSpec) { return measureSpec & MODE_MASK; }
        public static int getSize(int measureSpec) { return measureSpec & ~MODE_MASK; }
        public static int makeMeasureSpec(int size, int mode) { return (size & ~MODE_MASK) | (mode & MODE_MASK); }
    }

    protected final Context context;
    private OnTouchListener touchListener;
    private int measuredWidth;
    private int measuredHeight;
    private int visibility;

    public View(Context context) { this.context = context; }
    public View(Context context, AttributeSet attrs) { this.context = context; }

    public Context getContext() { return context; }
    public boolean isInEditMode() { return false; }
    public void setOnTouchListener(OnTouchListener l) { this.touchListener = l; }
    public OnTouchListener getOnTouchListener() { return touchListener; }
    public void setVisibility(int visibility) { this.visibility = visibility; }
    public int getVisibility() { return visibility; }
    public void refreshDrawableState() {}

    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        setMeasuredDimension(MeasureSpec.getSize(widthMeasureSpec), MeasureSpec.getSize(heightMeasureSpec));
    }

    protected final void setMeasuredDimension(int measuredWidth, int measuredHeight) {
        this.measuredWidth = measuredWidth;
        this.measuredHeight = measuredHeight;
    }

    public int getMeasuredWidth() { return measuredWidth; }
    public int getMeasuredHeight() { return measuredHeight; }
}
