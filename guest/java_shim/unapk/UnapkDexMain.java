package unapk;

import android.app.Activity;
import android.app.Application;
import android.opengl.GLES20;
import android.opengl.GLSurfaceView;
import android.os.Handler;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import java.io.File;
import java.util.Locale;
import javax.microedition.khronos.egl.EGL10;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.egl.EGLDisplay;
import javax.microedition.khronos.opengles.GL10;

public final class UnapkDexMain {
    private static int envInt(String name, int def) {
        String s = System.getenv(name);
        if (s == null || s.isEmpty()) return def;
        try { return Integer.parseInt(s.trim()); } catch (Exception e) { return def; }
    }

    private static String envStr(String name, String def) {
        String s = System.getenv(name);
        return (s == null || s.isEmpty()) ? def : s;
    }

    public static void main(String[] args) throws Exception {
        long t0 = System.nanoTime();
        NativeBridge.ensureLoaded();
        NativeBridge.startInput();

        int dispW = envInt("UNAPK_W", 576);
        int dispH = envInt("UNAPK_H", 1024);
        int targetFps = envInt("UNAPK_FPS", 60);
        String pkg = envStr("UNAPK_PKG", "com.unapk.app");
        String activityName = (args.length > 0 && args[0] != null && !args[0].isEmpty())
            ? args[0] : envStr("UNAPK_ACTIVITY", "");
        if (activityName.isEmpty()) {
            System.err.println("[dex_host] ERROR: no mainActivity specified");
            System.exit(1);
        }

        String dataDir = "/data/user/0/" + pkg;
        new File(dataDir + "/shared_prefs").mkdirs();
        new File(dataDir + "/files").mkdirs();
        Application app = new Application(pkg, "/mnt/work/app/apk_assets/assets", dataDir);
        Activity.initGlobal(app, dispW, dispH);

        System.out.println("[dex_host] starting " + activityName + " " + dispW + "x" + dispH + " fps=" + targetFps);
        Class<?> cls = Class.forName(activityName);
        Activity act = (Activity) cls.getDeclaredConstructor().newInstance();
        act.performCreate();
        act.performStart();
        act.performResume();
        Handler.drainAll();

        GLSurfaceView gsv = Activity.getPrimaryGLSurfaceView();
        if (gsv == null) {
            System.err.println("[dex_host] ERROR: Activity did not register a GLSurfaceView");
            System.exit(1);
        }

        // Measure surface at display dimensions (EXACTLY = 0x40000000)
        gsv.performMeasure(0x40000000 | dispW, 0x40000000 | dispH);
        GLSurfaceView.Renderer renderer = gsv.getRenderer();
        if (renderer == null) {
            System.err.println("[dex_host] ERROR: GLSurfaceView has no Renderer");
            System.exit(1);
        }

        final EGLConfig defaultCfg = new EGLConfig() {};
        EGL10 egl = new EGL10() {
            public boolean eglChooseConfig(EGLDisplay d, int[] al, EGLConfig[] cfgs, int sz, int[] num) {
                if (num != null && num.length > 0) num[0] = 1;
                if (cfgs != null && sz > 0) cfgs[0] = defaultCfg;
                return true;
            }
            public boolean eglGetConfigAttrib(EGLDisplay d, EGLConfig c, int attr, int[] val) {
                if (val == null || val.length == 0) return false;
                switch (attr) {
                    case EGL_RED_SIZE: case EGL_GREEN_SIZE: case EGL_BLUE_SIZE: case EGL_ALPHA_SIZE: val[0] = 8; break;
                    case EGL_DEPTH_SIZE: val[0] = 24; break;
                    case EGL_STENCIL_SIZE: val[0] = 8; break;
                    case EGL_SAMPLE_BUFFERS: case EGL_SAMPLES: val[0] = 0; break;
                    default: val[0] = 1; break;
                }
                return true;
            }
        };
        EGLDisplay dpy = new EGLDisplay() {};
        EGLConfig cfg = defaultCfg;
        GLSurfaceView.EGLConfigChooser chooser = gsv.getConfigChooser();
        if (chooser != null) {
            EGLConfig chosen = chooser.chooseConfig(egl, dpy);
            if (chosen != null) cfg = chosen;
        }
        GL10 gl10 = new GL10() {};

        renderer.onSurfaceCreated(gl10, cfg);
        renderer.onSurfaceChanged(gl10, dispW, dispH);
        GLES20.glViewport(0, 0, dispW, dispH);
        act.onWindowFocusChanged(true);
        Handler.drainAll();

        double bootMs = (System.nanoTime() - t0) / 1e6;
        System.out.printf("[dex_host] entering main loop at %.1fms%n", bootMs);
        NativeBridge.sendJson(String.format(Locale.US, "{\"t\":\"gstate\",\"frame\":0,\"type\":1,\"ms\":%.1f}", bootMs));

        int[] evInt = new int[2];
        float[] evFloat = new float[2];
        boolean paused = false;
        long swaps = 0;
        double periodNs = (targetFps > 0) ? (1e9 / targetFps) : 0.0;
        double nextNs = 0.0;

        for (int frame = 0; ; frame++) {
            Handler.drainAll();
            while (NativeBridge.pollInput(evInt, evFloat)) {
                int kind = evInt[0];
                int pid = evInt[1];
                float x = evFloat[0];
                float y = evFloat[1];
                if (kind == 7) {
                    if (!paused) {
                        paused = true;
                        act.performPause();
                        NativeBridge.sendJson("{\"t\":\"paused\",\"paused\":true}");
                    }
                } else if (kind == 8) {
                    if (paused) {
                        paused = false;
                        act.performResume();
                        act.onWindowFocusChanged(true);
                        NativeBridge.sendJson("{\"t\":\"paused\",\"paused\":false}");
                    }
                } else if (kind == 0 || kind == 1 || kind == 2) {
                    // kind: 0=DOWN, 1=UP, 2=MOVE
                    int action = (kind == 0) ? MotionEvent.ACTION_DOWN
                               : (kind == 1) ? MotionEvent.ACTION_UP
                               : MotionEvent.ACTION_MOVE;
                    MotionEvent me = MotionEvent.create(action, x, y, pid);
                    View.OnTouchListener tl = gsv.getOnTouchListener();
                    if (tl != null) tl.onTouch(gsv, me);
                } else if (kind == 5) {
                    act.onKeyDown(KeyEvent.KEYCODE_BACK, new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BACK));
                } else if (kind == 11) {
                    // Desktop keyboard convenience: Space(5) or Up(1) -> tap center
                    int code = (int) x;
                    int down = (int) y;
                    if (code == 5 || code == 1) {
                        int action = (down != 0) ? MotionEvent.ACTION_DOWN : MotionEvent.ACTION_UP;
                        MotionEvent me = MotionEvent.create(action, dispW * 0.5f, dispH * 0.5f, 0);
                        View.OnTouchListener tl = gsv.getOnTouchListener();
                        if (tl != null) tl.onTouch(gsv, me);
                    }
                }
            }

            if (paused) {
                nextNs = 0.0;
                Thread.sleep(30);
                continue;
            }

            renderer.onDrawFrame(gl10);
            NativeBridge.swapBuffers();
            swaps++;

            if (frame < 5 || (frame % 60 == 0)) {
                NativeBridge.sendJson("{\"t\":\"stats\",\"frame\":" + frame + ",\"swaps\":" + swaps + ",\"gtype\":1}");
            }

            if (periodNs > 0.0) {
                double now = System.nanoTime();
                if (nextNs <= 0.0 || now - nextNs > periodNs * 1.5) nextNs = now + periodNs;
                else nextNs += periodNs;
                double waitNs = nextNs - now;
                if (waitNs > 100000.0) {
                    long ms = (long) (waitNs / 1e6);
                    int ns = (int) (waitNs - ms * 1e6);
                    Thread.sleep(ms, ns);
                }
            }
        }
    }
}
