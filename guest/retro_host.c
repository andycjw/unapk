/* Generic Retro Engine (RSDK / libRetroEngineJNI.so) host for unapk.
 * Reuses host_common.h, host_jni.h, and unapk's Bionic shims (libGLESv1_CM ->
 * libGLESv2 vsock, libEGL, libOpenSLES, libandroid, liblog). */
#define HOST_BIONIC_NOSTDLIB
#include "host_common.h"
#include "host_jni.h"

/* ---- RetroEngineOnline / F2F / Sega Java JNI callbacks ---- */
static volatile int g_video_req = 0;
static char g_video_name[256];
static volatile int g_wv_req = 0;
static char g_wv_url[256];
static volatile int g_url_req = 0;
static char g_open_url[512];
static void (*g_fn_readDataAssert)(void *, void *, void *, void *, int64_t, int64_t) = NULL;

static jvalue retro_on_call_method(int is_static, void *target, void *mid, va_list *ap, const jvalue *args) {
    (void)is_static; (void)target;
    jvalue res;
    memset(&res, 0, sizeof(res));
    JObj *m = (JObj *)mid;
    const char *cls = (m && m->s3) ? m->s3 : "?";
    const char *name = (m && m->s1) ? m->s1 : "?";
    const char *sig = (m && m->s2) ? m->s2 : "()V";

    if (strcmp(name, "playIntroMovie") == 0) {
        void *jstr = ap ? va_arg(*ap, void *) : (args ? args[0].l : NULL);
        const char *vn = hjni_GetStringUTFChars(&g_jni_env, jstr, NULL);
        if (vn && *vn) {
            snprintf(g_video_name, sizeof(g_video_name), "%s", vn);
            g_video_req = 1;
            dprintf(2, "[retro-jni] playIntroMovie(%s)\n", g_video_name);
        }
        return res;
    }
    if (strcmp(name, "showWebView") == 0 || strcmp(name, "openWebView") == 0 || strcmp(name, "showWebsite") == 0) {
        int32_t id = ap ? va_arg(*ap, int32_t) : (args ? args[0].i : 0);
        const char *url = (id == 0)
            ? "file:///android_asset/Legal/Term_US.html"
            : "file:///android_asset/Legal/Privacy_US.html";
        snprintf(g_wv_url, sizeof(g_wv_url), "%s", url);
        g_wv_req = 1;
        dprintf(2, "[retro-jni] %s(%d) -> %s\n", name, id, g_wv_url);
        return res;
    }
    if (strcmp(name, "showURL") == 0) {
        void *jstr = ap ? va_arg(*ap, void *) : (args ? args[0].l : NULL);
        const char *u = hjni_GetStringUTFChars(&g_jni_env, jstr, NULL);
        dprintf(2, "[retro-jni] showURL(%s)\n", u ? u : "");
        if (u && *u) {
            snprintf(g_open_url, sizeof(g_open_url), "%s", u);
            g_url_req = 1;
        }
        return res;
    }
    if (strcmp(name, "getLanguageCode") == 0) {
        res.l = jni_mk_str("en");
        return res;
    }
    if (strcmp(name, "readDataInAssert") == 0 || strcmp(name, "readDataInAsset") == 0) {
        void *jfn = ap ? va_arg(*ap, void *) : (args ? args[0].l : NULL);
        const char *fn = hjni_GetStringUTFChars(&g_jni_env, jfn, NULL);
        if (fn && *fn && g_fn_readDataAssert) {
            while (*fn == '/') fn++;
            char path[512];
            snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", fn);
            int fd = open(path, 0);
            if (fd >= 0) {
                int64_t flen = (int64_t)lseek(fd, 0, 2);
                close(fd);
                g_fn_readDataAssert(&g_jni_env, jni_mk_cls("com/sega/f2fextension/F2FAndroidJNI"),
                                    jfn, jni_mk_str(path), 0, flen);
            }
        }
        return res;
    }

    static int log_cnt = 0;
    if (log_cnt < 80) {
        dprintf(2, "[retro-jni] %s.%s %s\n", cls, name, sig);
        log_cnt++;
    }

    if (strcmp(name, "isValid") == 0 || strcmp(name, "isPremium") == 0 ||
        strcmp(name, "isRemoveAds") == 0 || strcmp(name, "hasRemoveAds") == 0) {
        res.z = 1;
        return res;
    }
    if (strcmp(name, "isInterstitialReady") == 0 || strcmp(name, "IsPopupAvailable") == 0 ||
        strcmp(name, "IsNativeAdAvailable") == 0 || strcmp(name, "IsExitPopup") == 0 ||
        strcmp(name, "IsResumePopup") == 0) {
        res.z = 0;
        return res;
    }
    if (strcmp(name, "getInternetState") == 0) { res.i = 0; return res; }
    if (strcmp(name, "getClassLoader") == 0) {
        res.l = jni_mk_obj(JOK_OBJ, "java/lang/ClassLoader", NULL, NULL);
        return res;
    }
    if (strcmp(name, "loadClass") == 0) { res.l = jni_mk_cls("java/lang/Object"); return res; }

    const char *rp = sig;
    while (*rp && *rp != ')') rp++;
    if (*rp == ')') rp++;
    if (*rp == 'L') {
        if (strncmp(rp, "Ljava/lang/String;", 18) == 0) res.l = jni_mk_str("");
        else if (strncmp(rp, "Lcom/sega/RESULT;", 17) == 0) res.l = jni_mk_obj(JOK_OBJ, "com/sega/RESULT", NULL, NULL);
        else res.l = jni_mk_obj(JOK_OBJ, "java/lang/Object", NULL, NULL);
    } else if (*rp == '[') {
        res.l = jni_mk_barr(NULL, 0);
    }
    return res;
}

/* ---- Out-of-band input hooks (pause, video cutscene done, legal webview closed) ---- */
static volatile int g_paused = 0;
static volatile int g_video_playing = 0;
static volatile int g_wv_open = 0;

static int retro_on_oob_evt(const HostInEvt *ev) {
    if (ev->kind == 7)  { g_paused = 1; return 1; }
    if (ev->kind == 8)  { g_paused = 0; return 1; }
    if (ev->kind == 12) { g_video_playing = 0; return 1; }
    if (ev->kind == 13) { g_wv_open = 0; return 1; }
    return 0;
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    double t0 = host_now_ms();
    host_pin_to_allowed_top(0);

    HostJniHooks hooks = { "java/lang/Object", NULL, retro_on_call_method };
    host_jni_init(&hooks);

    const char *we = getenv("UNAPK_W"), *he = getenv("UNAPK_H");
    int disp_w = (we && *we) ? (int)strtol(we, NULL, 10) : 854;
    int disp_h = (he && *he) ? (int)strtol(he, NULL, 10) : 480;
    const char *pkg = getenv("UNAPK_PKG");
    if (!pkg || !*pkg) pkg = "com.sega.soniccd.classic";
    const char *ver = getenv("UNAPK_VER");
    if (!ver || !*ver) ver = "4.0.0";
    const char *fps_env = getenv("UNAPK_FPS");
    int target_fps = (fps_env && *fps_env) ? (int)strtol(fps_env, NULL, 10) : 60;
    if (target_fps < 0 || target_fps > 120) target_fps = 60;

    char save_dir[256];
    snprintf(save_dir, sizeof(save_dir), "/data/user/0/%s/files", pkg);
    host_mkdirs_p(save_dir);

    host_input_start("retro-input", retro_on_oob_evt);

    void *dpy = NULL, *surf = NULL, *ctx = NULL;
    host_egl_init(&dpy, &surf, &ctx);

    dprintf(1, "[retro_host] %s v%s %dx%d dlopen libRetroEngineJNI.so...\n", pkg, ver, disp_w, disp_h);
    void *h = dlopen("/mnt/work/app/lib/libRetroEngineJNI.so", RTLD_NOW);
    if (!h) {
        dprintf(1, "[retro_host] FAIL dlopen libRetroEngineJNI.so: %s\n", dlerror());
        return 1;
    }

    int (*fn_JNI_OnLoad)(void *, void *) = dlsym(h, "JNI_OnLoad");
    if (fn_JNI_OnLoad) {
        int jv = fn_JNI_OnLoad(&g_java_vm, NULL);
        dprintf(1, "[retro_host] JNI_OnLoad -> 0x%x\n", jv);
    }

    void (*fn_setAPKDirectory)(void *, void *, void *, int64_t, int64_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setAPKDirectory");
    void (*fn_setSaveFileName)(void *, void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setSaveFileName");
    void (*fn_setScreenDimensions)(void *, void *, int32_t, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setScreenDimensions");
    void (*fn_setBitDepth)(void *, void *, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setBitDepth");
    void (*fn_setGameDeviceType)(void *, void *, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setGameDeviceType");
    void (*fn_setGameLanguage)(void *, void *, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setGameLanguage");
    void (*fn_setRefreshRateRatio)(void *, void *, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setRefreshRateRatio");
    void (*fn_setVersionNumber)(void *, void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setVersionNumber");
    void (*fn_bindJavaObject2JNI)(void *, void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_bindJavaObject2JNI");
    void (*fn_bindJavaENV)(void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_bindJavaENV");
    void (*fn_startup)(void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_startup");
    void (*fn_createAudio)(void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_createAudioBufferQueue");
    void (*fn_startAudio)(void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_startAudioBufferQueue");
    void (*fn_stopAudio)(void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_stopAudioBufferQueue");
    void (*fn_processMainLoop)(void *, void *) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_processMainLoop");
    void (*fn_addTouch)(void *, void *, float, float, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_addTouch");
    void (*fn_setTouch)(void *, void *, float, float, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setTouch");
    void (*fn_removeTouch)(void *, void *, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_removeTouch");
    void (*fn_setKeyData)(void *, void *, int32_t, int32_t) = dlsym(h, "Java_com_christianwhitehead_rsdk_RetroEngine_setKeyData");
    g_fn_readDataAssert = dlsym(h, "Java_com_sega_f2fextension_F2FAndroidJNI_readDataAssert");

    const char *rsdk_path = "/mnt/work/app/apk_assets/assets/Data.rsdk.xmf";
    int rfd = open(rsdk_path, 0);
    int64_t rsdk_len = 0;
    if (rfd >= 0) {
        rsdk_len = (int64_t)lseek(rfd, 0, 2);
        close(rfd);
    }
    dprintf(1, "[retro_host] Data.rsdk.xmf len=%lld\n", (long long)rsdk_len);

    void *re_cls = jni_mk_cls("com/christianwhitehead/rsdk/RetroEngine");
    void *re_online = jni_mk_obj(JOK_OBJ, "com/christianwhitehead/rsdk/RetroEngineOnline", NULL, NULL);

    if (fn_setGameLanguage)     fn_setGameLanguage(&g_jni_env, re_cls, 0);
    if (fn_setGameDeviceType)   fn_setGameDeviceType(&g_jni_env, re_cls, 0);
    if (fn_setVersionNumber)    fn_setVersionNumber(&g_jni_env, re_cls, jni_mk_str(ver));
    if (fn_setBitDepth)         fn_setBitDepth(&g_jni_env, re_cls, 32);
    if (fn_setRefreshRateRatio) fn_setRefreshRateRatio(&g_jni_env, re_cls, 1);
    if (fn_setScreenDimensions) fn_setScreenDimensions(&g_jni_env, re_cls, disp_w, disp_h);
    if (fn_setAPKDirectory)     fn_setAPKDirectory(&g_jni_env, re_cls, jni_mk_str(rsdk_path), 0, rsdk_len);
    if (fn_setSaveFileName)     fn_setSaveFileName(&g_jni_env, re_cls, jni_mk_str(save_dir));
    if (fn_bindJavaObject2JNI)  fn_bindJavaObject2JNI(&g_jni_env, re_cls, re_online);

    dprintf(1, "[retro_host] startup #1 (StartupRetroEngine)...\n");
    if (fn_startup) fn_startup(&g_jni_env, re_cls);
    dprintf(1, "[retro_host] createAudioBufferQueue...\n");
    if (fn_createAudio) fn_createAudio(&g_jni_env, re_cls);
    dprintf(1, "[retro_host] startup #2 (InitRenderDevice)...\n");
    if (fn_startup) fn_startup(&g_jni_env, re_cls);
    dprintf(1, "[retro_host] startAudioBufferQueue...\n");
    if (fn_startAudio) fn_startAudio(&g_jni_env, re_cls);
    if (fn_setScreenDimensions) fn_setScreenDimensions(&g_jni_env, re_cls, disp_w, disp_h);

    dprintf(1, "[retro_host] entering main loop at %.1fms (fps=%d)\n", host_now_ms() - t0, target_fps);
    host_input_send_json("{\"t\":\"gstate\",\"frame\":0,\"type\":1,\"ms\":%.1f}", host_now_ms() - t0);

    int was_paused = 0;
    uint64_t period_ns = (target_fps > 0) ? (1000000000ULL / (uint64_t)target_fps) : 0;
    uint64_t next_ns = 0;

    for (int frame = 0; ; frame++) {
        if (g_video_req) {
            g_video_req = 0;
            g_video_playing = 1;
            host_input_send_json("{\"t\":\"video\",\"src\":\"%s\"}", g_video_name);
        }
        if (g_wv_req) {
            g_wv_req = 0;
            g_wv_open = 1;
            host_input_send_json("{\"t\":\"wv\",\"op\":\"init\",\"name\":\"legal\",\"x\":0,\"y\":0,\"w\":%d,\"h\":%d,\"closeBtn\":true}", disp_w, disp_h);
            host_input_send_json("{\"t\":\"wv\",\"op\":\"load\",\"name\":\"legal\",\"url\":\"%s\"}", g_wv_url);
        }
        if (g_url_req) {
            g_url_req = 0;
            host_input_send_json("{\"t\":\"openurl\",\"url\":\"%s\"}", g_open_url);
        }
        int hold = g_paused || g_video_playing || g_wv_open;
        if (hold) {
            if (!was_paused) {
                was_paused = 1;
                if (fn_stopAudio) fn_stopAudio(&g_jni_env, re_cls);
                if (g_paused) host_input_send_json("{\"t\":\"paused\",\"paused\":true}");
            }
            next_ns = 0;
            usleep(30000);
            continue;
        } else if (was_paused) {
            was_paused = 0;
            if (fn_startAudio) fn_startAudio(&g_jni_env, re_cls);
            host_input_send_json("{\"t\":\"paused\",\"paused\":false}");
        }

        int back_pulse = 0;
        HostInEvt ev;
        while (host_input_pop(&ev)) {
            if (ev.kind == 0 && fn_addTouch) fn_addTouch(&g_jni_env, re_cls, ev.x, ev.y, ev.pid);
            else if (ev.kind == 2 && fn_setTouch) fn_setTouch(&g_jni_env, re_cls, ev.x, ev.y, ev.pid);
            else if (ev.kind == 1 && fn_removeTouch) fn_removeTouch(&g_jni_env, re_cls, ev.pid);
            else if (ev.kind == 5) back_pulse = 1;
            else if (ev.kind == 11 && fn_setKeyData) fn_setKeyData(&g_jni_env, re_cls, (int32_t)ev.x, (int32_t)ev.y);
        }

        if (fn_bindJavaENV) fn_bindJavaENV(&g_jni_env, re_cls);
        if (back_pulse && fn_setKeyData) fn_setKeyData(&g_jni_env, re_cls, 6, 1);
        if (fn_processMainLoop) fn_processMainLoop(&g_jni_env, re_cls);
        if (back_pulse && fn_setKeyData) fn_setKeyData(&g_jni_env, re_cls, 6, 0);
        eglSwapBuffers(dpy, surf);

        if (frame < 5 || (frame % 60 == 0)) {
            uint64_t swaps = 0;
            unapk_egl_stats(&swaps);
            host_input_send_json("{\"t\":\"stats\",\"frame\":%d,\"swaps\":%llu,\"gtype\":1}", frame, (unsigned long long)swaps);
        }

        host_pace_frame(&next_ns, period_ns, 0);
    }
    return 0;
}
