package android.app;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.os.Handler;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import unapk.NativeBridge;

public class Activity extends Context {
    private static Application sApp;
    private static int sDispW = 576;
    private static int sDispH = 1024;
    private static GLSurfaceView sPrimaryGsv;

    private final Window window = new Window();
    private final WindowManager windowManager = new WindowManager.SimpleImpl(sDispW, sDispH);

    public static void initGlobal(Application app, int w, int h) {
        sApp = app;
        sDispW = w;
        sDispH = h;
    }

    public static void registerGLSurfaceView(GLSurfaceView gsv) {
        sPrimaryGsv = gsv;
    }

    public static GLSurfaceView getPrimaryGLSurfaceView() {
        return sPrimaryGsv;
    }

    public Activity() {
        if (sApp != null) copyFrom(sApp);
    }

    public Application getApplication() {
        return sApp;
    }

    public Window getWindow() {
        return window;
    }

    public WindowManager getWindowManager() {
        return windowManager;
    }

    @Override
    public Object getSystemService(String name) {
        if (WINDOW_SERVICE.equals(name)) return windowManager;
        return super.getSystemService(name);
    }

    protected void onCreate(Bundle savedInstanceState) {}
    protected void onStart() {}
    protected void onResume() {}
    protected void onPause() {}
    protected void onStop() {}
    protected void onDestroy() {}
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {}
    public void onWindowFocusChanged(boolean hasFocus) {}
    public boolean onKeyDown(int keyCode, KeyEvent event) { return false; }

    public void performCreate() { onCreate(null); }
    public void performStart() { onStart(); }
    public void performResume() { onResume(); }
    public void performPause() { onPause(); }
    public void performStop() { onStop(); }

    public void setContentView(int layoutResID) {}
    public void setContentView(View view) {}
    public void setContentView(View view, ViewGroup.LayoutParams params) {}
    public void setRequestedOrientation(int requestedOrientation) {}
    public void setVolumeControlStream(int streamType) {}
    public void finish() {}

    public void runOnUiThread(Runnable action) {
        if (action != null) Handler.postImmediate(action);
    }

    public void startActivity(Intent intent) {
        if (intent == null) return;
        if (intent.getData() != null) {
            String url = intent.getData().toString();
            if (url != null && (url.startsWith("http://") || url.startsWith("https://"))) {
                String esc = url.replace("\\", "\\\\").replace("\"", "\\\"");
                NativeBridge.sendJson("{\"t\":\"openurl\",\"url\":\"" + esc + "\"}");
            }
        }
    }

    public void startActivityForResult(Intent intent, int requestCode) {
        startActivity(intent);
    }

    @Override
    public SharedPreferences getSharedPreferences(String name, int mode) {
        return super.getSharedPreferences(name, mode);
    }
}
