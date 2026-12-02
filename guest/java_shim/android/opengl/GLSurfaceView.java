package android.opengl;

import android.app.Activity;
import android.content.Context;
import android.util.AttributeSet;
import android.view.View;
import javax.microedition.khronos.egl.EGL10;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.egl.EGLDisplay;
import javax.microedition.khronos.opengles.GL10;

public class GLSurfaceView extends View {
    public interface Renderer {
        void onSurfaceCreated(GL10 gl, EGLConfig config);
        void onSurfaceChanged(GL10 gl, int width, int height);
        void onDrawFrame(GL10 gl);
    }

    public interface EGLConfigChooser {
        EGLConfig chooseConfig(EGL10 egl, EGLDisplay display);
    }

    private Renderer renderer;
    private EGLConfigChooser configChooser;
    private int eglClientVersion = 2;

    public GLSurfaceView(Context context) {
        super(context);
        Activity.registerGLSurfaceView(this);
    }

    public GLSurfaceView(Context context, AttributeSet attrs) {
        super(context, attrs);
        Activity.registerGLSurfaceView(this);
    }

    public void setEGLContextClientVersion(int version) {
        this.eglClientVersion = version;
    }

    public void setEGLConfigChooser(EGLConfigChooser chooser) {
        this.configChooser = chooser;
    }

    public void setRenderer(Renderer renderer) {
        this.renderer = renderer;
    }

    public Renderer getRenderer() {
        return renderer;
    }

    public EGLConfigChooser getConfigChooser() {
        return configChooser;
    }

    public void onPause() {}
    public void onResume() {}

    public void performMeasure(int widthSpec, int heightSpec) {
        onMeasure(widthSpec, heightSpec);
    }
}
