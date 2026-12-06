/* unity_host.c — Unity player host: lifecycle, looper, input dispatch and the
 * render/pacing loop. The JNI runtime, UnityWebRequest streaming, UniWebView
 * bridge and Terra Battle probes live in the included internal headers.
 * Built -nostdlib on Bionic (ARM64); see scripts/setup.sh. */
#define HOST_BIONIC_NOSTDLIB 1
#define HOST_IN_TEXT_CAP 1024
#include "host_common.h"

/* unity-specific externs beyond host_common */
typedef unsigned long uintptr_t;
extern int access(const char *path, int mode);
extern int rename(const char *oldpath, const char *newpath);
extern ssize_t send(int fd, const void *buf, size_t len, int flags);
extern ssize_t recv(int fd, void *buf, size_t len, int flags);
extern int strncasecmp(const char *a, const char *b, size_t n);
extern int pthread_cond_init(void *c, const void *attr);
extern int pthread_cond_wait(void *c, void *m);
extern int pthread_cond_signal(void *c);
extern pthread_t pthread_self(void);
struct dl_phdr_info {
    uint64_t dlpi_addr;
    const char *dlpi_name;
    const void *dlpi_phdr;
    uint16_t dlpi_phnum;
};
extern int dl_iterate_phdr(int (*cb)(struct dl_phdr_info *, size_t, void *), void *data);
extern void unapk_gles_stats(uint64_t *draws, uint64_t *tex, uint64_t *progs);
extern void unapk_gles_flush(void);

static const char *g_pkg = "com.example.app";
static const char *g_ver = "1.0.0";
static int g_ver_code = 1;
static int g_disp_w = 720;
static int g_disp_h = 1280;
static void *g_il2cpp_handle = NULL;
static int g_target_fps = 60;
static int g_tb_probe = 0;
static char g_data_dir[256];
static char g_files_dir[256];
static char g_cache_dir[256];
static char g_code_cache_dir[256];
static char g_obb_dir[256];
static char g_prefs_dir[256];
static char g_prefs_path[256];
static char g_prefs_legacy_path[256];


static void init_app_config(void) {
    const char *e;
    if ((e = getenv("UNAPK_PKG")) && *e) g_pkg = e;
    if ((e = getenv("UNAPK_VER")) && *e) g_ver = e;
    if ((e = getenv("UNAPK_VER_CODE")) && *e) g_ver_code = (int)strtol(e, NULL, 10);
    if ((e = getenv("UNAPK_W")) && *e) { int v = (int)strtol(e, NULL, 10); if (v > 0 && v <= 8192) g_disp_w = v; }
    if ((e = getenv("UNAPK_H")) && *e) { int v = (int)strtol(e, NULL, 10); if (v > 0 && v <= 8192) g_disp_h = v; }
    if ((e = getenv("UNAPK_FPS")) && *e) g_target_fps = (int)strtol(e, NULL, 10);
    if (g_target_fps < 0 || g_target_fps > 120) g_target_fps = 60;
    if ((e = getenv("UNAPK_TB_PROBE")) && e[0] == '1') g_tb_probe = 1;
    snprintf(g_data_dir, sizeof(g_data_dir), "/data/user/0/%s", g_pkg);
    snprintf(g_files_dir, sizeof(g_files_dir), "%s/files", g_data_dir);
    snprintf(g_cache_dir, sizeof(g_cache_dir), "%s/cache", g_data_dir);
    snprintf(g_code_cache_dir, sizeof(g_code_cache_dir), "%s/code_cache", g_data_dir);
    snprintf(g_obb_dir, sizeof(g_obb_dir), "%s/obb", g_data_dir);
    snprintf(g_prefs_dir, sizeof(g_prefs_dir), "%s/shared_prefs", g_data_dir);
    snprintf(g_prefs_path, sizeof(g_prefs_path), "%s/prefs.txt", g_prefs_dir);
    snprintf(g_prefs_legacy_path, sizeof(g_prefs_legacy_path), "%s/tb_prefs.txt", g_prefs_dir);
}


static double parse_nonneg_double(const char *s) {
    if (!s || !*s) return -1.0;
    double v = 0.0, frac = 0.0, div = 1.0;
    int seen = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10.0 + (*s++ - '0'); seen = 1; }
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') { frac = frac * 10.0 + (*s++ - '0'); div *= 10.0; seen = 1; }
    }
    return seen ? (v + frac / div) : -1.0;
}

/* ms-deadline sleep over the shared ns primitive (spin=0 == pure TIMER_ABSTIME wait) */
static inline void sleep_abs_ms(double deadline_ms) {
    host_sleep_abs_ns((uint64_t)(deadline_ms * 1e6), 0);
}

/* Pin via the shared top-down helper, capturing the pre-pin wide mask once
 * (feeds host_unpin_inherited_maincpu) — same capture semantics as the
 * original pin_to_allowed_nth, with the standardized cpu ordering. */
static int unity_pin_capture(int from_top) {
    unsigned long m = 0;
    if (!g_host_wide_mask && sched_getaffinity(0, sizeof(m), &m) == 0 && m) g_host_wide_mask = m;
    return host_pin_to_allowed_top(from_top);
}

#include "unity_jni.h"
#include "unity_webview.h"
#include "unity_uwr.h"
#include "probes/terra_battle.h"

/* Discover base addresses of libunity.so and libil2cpp.so */
typedef struct { uint64_t ub; uint64_t ib; } LibBases;
static int phdr_cb(struct dl_phdr_info *info, size_t size, void *data) {
    (void)size;
    LibBases *b = (LibBases *)data;
    if (info->dlpi_name) {
        if (strstr(info->dlpi_name, "libunity.so")) b->ub = info->dlpi_addr;
        else if (strstr(info->dlpi_name, "libil2cpp.so")) b->ib = info->dlpi_addr;
    }
    return 0;
}

static volatile int g_paused = 0;

/* The app's cpuset is narrower than online cpus (under unapk the app gets
 * 4-7 while 0-3 belong to the kernel side), so affinity requests must pick
 * from the thread's own allowed mask, not a hardcoded cpu index. Pins the
 * calling thread to the n-th cpu in its allowed set; returns that cpu. */
/* UNAPK_FRAMEDBG=1: per-frame timing aggregates (render call ms, frame
 * period, lag between the looper's vsync post and the next render entry). */
static volatile double g_vs_post_ms = 0.0;
static int g_framedbg = 0;
/* Tail spin window (ms) after clock_nanosleep to absorb unkernel timer
 * overshoot (~2-3ms). Set UNAPK_SPIN_MS=0 on mobile to save battery/CPU. */
static double g_pace_spin_ms = 2.5;
/* Tail spin window (ms) after clock_nanosleep to absorb unkernel timer
 * overshoot (~2-3ms). Set UNAPK_SPIN_MS=0 on mobile to save battery/CPU. */


static void *looper_thread_fn(void *arg) {
    (void)arg;
    unity_pin_capture(1);
    double last_sweep_ms = 0.0;
    for (;;) {
        double now0 = host_now_ms();
        if (now0 - last_sweep_ms > 2000.0) { last_sweep_ms = now0; host_unpin_inherited_maincpu(); }
        pthread_mutex_lock(loop_mtx);
        while (loop_head == loop_tail) {
            pthread_cond_wait(loop_cond, loop_mtx);
        }
        LoopItem item = loop_q[loop_head];
        loop_head = (loop_head + 1) % LOOP_CAP;
        pthread_mutex_unlock(loop_mtx);

        if (item.kind == LOOP_VSYNC) {
            static double next_vsync_ms = 0.0;
            double period = (g_target_fps > 0) ? (1000.0 / (double)g_target_fps) : 16.666;
            double now = host_now_ms();
            if (next_vsync_ms <= 0.0 || now - next_vsync_ms > 100.0) next_vsync_ms = now + period;
            else next_vsync_ms += period;
            if (next_vsync_ms > now) {
                /* same wake-overshoot fix as the frame pacer; skip spin when uncapped (fps=0) */
                double spin = (g_target_fps > 0) ? g_pace_spin_ms : 0.0;
                if (spin > 0.0) {
                    if (next_vsync_ms - now > spin) sleep_abs_ms(next_vsync_ms - spin);
                    while (host_now_ms() < next_vsync_ms) {}
                } else {
                    sleep_abs_ms(next_vsync_ms);
                }
            }
            while (g_paused) { usleep(50000); next_vsync_ms = 0.0; }
        }
        lock();
        void *proxy = NULL;
        const char *decl = NULL, *mname = NULL, *sig = NULL;
        void *box_args = NULL;
        int free_box = 0;
        if (item.kind == LOOP_MSG) {
            JObj *mo = get_obj(item.obj);
            KVPair *mcb = obj_find_kv_locked(mo, "callback");
            KVPair *tk = obj_find_kv_locked(mo, "target");
            void *tgt = tk ? (void *)(uintptr_t)tk->val : NULL;
            void *cb = (mcb && mcb->val) ? (void *)(uintptr_t)mcb->val : NULL;
            if (cb) {
                proxy = cb; decl = "java/lang/Runnable"; mname = "run"; sig = "()V";
                box_args = mk_array_locked("[Ljava/lang/Object;", 8, 0);
                free_box = 1;
            } else if (tgt) {
                KVPair *hcb = obj_find_kv_locked(get_obj(tgt), "callback");
                if (hcb && hcb->val) {
                    proxy = (void *)(uintptr_t)hcb->val;
                    decl = "android/os/Handler$Callback"; mname = "handleMessage";
                    sig = "(Landroid/os/Message;)Z";
                } else {
                    proxy = tgt;
                    decl = "android/os/Handler"; mname = "handleMessage";
                    sig = "(Landroid/os/Message;)V";
                }
                box_args = mk_array_locked("[Ljava/lang/Object;", 8, 1);
                ref_inc_locked(item.obj);
                ((void **)get_obj(box_args)->arr_data)[0] = item.obj;
                free_box = 1;
            }
        } else if (item.kind == LOOP_RUN) {
            proxy = item.obj;
            decl = "java/lang/Runnable"; mname = "run"; sig = "()V";
            box_args = mk_array_locked("[Ljava/lang/Object;", 8, 0);
            free_box = 1;
        } else if (item.kind == LOOP_VSYNC) {
            static void *g_vsync_long = NULL;
            static void *g_vsync_arr = NULL;
            proxy = item.obj;
            decl = "android/view/Choreographer$FrameCallback"; mname = "doFrame"; sig = "(J)V";
            if (!g_vsync_long) { g_vsync_long = alloc_obj_locked(OBJ_STUB, "java/lang/Long", "ns"); pin_obj_locked(g_vsync_long); }
            if (!g_vsync_arr) {
                g_vsync_arr = mk_array_locked("[Ljava/lang/Object;", 8, 1);
                pin_obj_locked(g_vsync_arr);
                ((void **)get_obj(g_vsync_arr)->arr_data)[0] = g_vsync_long;
            }
            double vp = host_now_ms();
            obj_set_u64_locked(get_obj(g_vsync_long), "longVal", (uint64_t)(vp * 1000000.0));
            g_vs_post_ms = vp;
            box_args = g_vsync_arr;
        }
        JObj *po = get_obj(proxy);
        KVPair *pk = obj_find_kv_locked(po, "jb_ptr");
        int64_t jb_ptr = pk ? (int64_t)pk->val : 0;
        void *decl_obj = decl ? intern_cls_locked(decl) : NULL;
        void *meth = (pk && decl) ? mk_method_obj_locked(decl, mname, sig) : NULL;
        void *jb_cls = g_jnibridge_cls ? g_jnibridge_cls : intern_cls_locked("bitter/jnibridge/JNIBridge");
        g_jnibridge_cls = jb_cls;
        unlock();

        if (pk && fn_jniBridgeInvoke && meth) {
            fn_jniBridgeInvoke(&g_jni_env, jb_cls, jb_ptr, decl_obj, meth, box_args);
        }
        lock();
        if (free_box && box_args) ref_dec_locked(box_args);
        ref_dec_locked(item.obj);
        unlock();
    }
    return NULL;
}


typedef struct { int active, x, y, frame; } TapEvt;
static void parse_tap(const char *env_name, TapEvt *out) {
    out->active = 0;
    const char *s = getenv(env_name);
    if (!s || !*s) return;
    char *e1 = NULL, *e2 = NULL;
    int x = (int)strtol(s, &e1, 10);
    if (!e1 || *e1 != ',') return;
    int y = (int)strtol(e1 + 1, &e2, 10);
    int fr = (e2 && *e2 == ',') ? (int)strtol(e2 + 1, NULL, 10) : 30;
    out->active = 1; out->x = x; out->y = y; out->frame = fr;
}

static void inject_motion(int action, float fx, float fy, uint64_t down_ms) {
    if (!fn_nativeInjectEvent) return;
    lock();
    void *ev = alloc_obj_locked(OBJ_STUB, "android/view/MotionEvent", "mev");
    JObj *o = get_obj(ev);
    obj_set_u64_locked(o, "action", (uint64_t)action);
    obj_set_f32_locked(o, "x", fx);
    obj_set_f32_locked(o, "y", fy);
    uint64_t t = (uint64_t)host_now_ms();
    obj_set_u64_locked(o, "eventTime", t);
    obj_set_u64_locked(o, "downTime", down_ms ? down_ms : t);
    unlock();
    int r = fn_nativeInjectEvent(&g_jni_env, g_unity_player, ev);
    lock(); ref_dec_locked(ev); unlock();
    if (action != 2) dprintf(1, "[inject] a=%d (%.1f,%.1f) -> %d\n", action, fx, fy, r);
}

static void inject_key(int action, int keycode) {
    if (!fn_nativeInjectEvent) return;
    lock();
    void *ev = alloc_obj_locked(OBJ_STUB, "android/view/KeyEvent", "kev");
    JObj *o = get_obj(ev);
    obj_set_u64_locked(o, "action", (uint64_t)action);
    obj_set_u64_locked(o, "keyCode", (uint64_t)keycode);
    obj_set_u64_locked(o, "eventTime", (uint64_t)host_now_ms());
    unlock();
    int r = fn_nativeInjectEvent(&g_jni_env, g_unity_player, ev);
    lock(); ref_dec_locked(ev); unlock();
    dprintf(1, "[inject-key] a=%d kc=%d -> %d\n", action, keycode, r);
}

static void inject_tap(int action, int x, int y, uint64_t down_ms) {
    inject_motion(action, (float)x * ((float)g_disp_w / 1080.0f), (float)y * ((float)g_disp_h / 1920.0f), down_ms);
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    double t0 = host_now_ms();
    init_app_config();
    host_mkdirs_p(g_files_dir);
    host_mkdirs_p(g_cache_dir);
    host_mkdirs_p(g_code_cache_dir);
    host_mkdirs_p(g_obb_dir);
    host_mkdirs_p(g_prefs_dir);

    init_jni_tables();
    lock(); load_prefs_locked(); unlock();
    pthread_t looper_tid = 0;
    pthread_create(&looper_tid, NULL, looper_thread_fn, NULL);
    const char *in_vsock = getenv("UNAPK_INPUT_VSOCK");
    if (in_vsock && in_vsock[0] == '1') {
        host_input_start("unity", NULL);
    } else {
        HOST_MTX_INIT(g_host_in_mtx);
        HOST_MTX_INIT(g_host_tx_mtx);
    }

    TapEvt taps[16];
    int ntaps = 0;
    const char *tapl = getenv("TAPL");
    if (tapl && *tapl) {
        const char *p = tapl;
        while (*p && ntaps < 16) {
            char *e1 = NULL, *e2 = NULL, *e3 = NULL;
            int x = (int)strtol(p, &e1, 10);
            if (!e1 || *e1 != ',') break;
            int y = (int)strtol(e1 + 1, &e2, 10);
            if (!e2 || *e2 != ',') break;
            int fr = (int)strtol(e2 + 1, &e3, 10);
            taps[ntaps].active = 1; taps[ntaps].x = x; taps[ntaps].y = y; taps[ntaps].frame = fr;
            ntaps++;
            p = (*e3 == ';') ? (e3 + 1) : e3;
        }
    } else {
        parse_tap("TAP", &taps[0]);
        parse_tap("TAPSEL", &taps[1]);
        parse_tap("TAP2", &taps[2]);
        parse_tap("TAP3", &taps[3]);
        ntaps = 4;
    }

    const char *uidiag_env = getenv("UNAPK_UIDIAG");
    int enable_uidiag = (uidiag_env && uidiag_env[0] == '1');
    { const char *fd = getenv("UNAPK_FRAMEDBG"); g_framedbg = (fd && fd[0] == '1'); }
    {
        const char *se = getenv("UNAPK_SPIN_MS");
        double sv = parse_nonneg_double(se);
        if (sv >= 0.0) g_pace_spin_ms = (sv > 5.0) ? 5.0 : sv;
    }
    const char *nf_env = getenv("NFRAMES");
    if (!nf_env) nf_env = getenv("UNAPK_FRAMES");
    int nframes = nf_env ? (int)strtol(nf_env, NULL, 10) : 60;

    dprintf(1, "[unity_host] pkg=%s ver=%s %dx%d dlopen libmain + libunity...\n", g_pkg, g_ver, g_disp_w, g_disp_h);
    void *hm = dlopen("/mnt/work/app/lib/libmain.so", RTLD_NOW);
    if (!hm) { dprintf(1, "[unity_host] FAIL libmain: %s\n", dlerror()); return 1; }
    void *hu = dlopen("/mnt/work/app/lib/libunity.so", RTLD_NOW);
    if (!hu) { dprintf(1, "[unity_host] FAIL libunity: %s\n", dlerror()); return 2; }

    int (*jni_onload)(void *, void *) = dlsym(hu, "JNI_OnLoad");
    if (!jni_onload) { dprintf(1, "[unity_host] FAIL JNI_OnLoad\n"); return 3; }
    int ver = jni_onload(&g_java_vm, NULL);
    dprintf(1, "[unity_host] JNI_OnLoad -> 0x%x in %.1f ms (render=%p)\n", ver, host_now_ms() - t0, fn_nativeRender);

    if (fn_initJni) {
        dprintf(1, "[unity_host] calling initJni...\n");
        fn_initJni(&g_jni_env, g_unity_player, g_activity);
    }
    if (fn_nativeInitWebRequest) {
        lock(); g_uwr_cls = intern_cls_locked("com/unity3d/player/UnityWebRequest"); unlock();
        dprintf(1, "[unity_host] calling nativeInitWebRequest...\n");
        fn_nativeInitWebRequest(&g_jni_env, g_unity_player, g_uwr_cls);
    }
    if (fn_nativeRecreateGfxState) {
        dprintf(1, "[unity_host] calling nativeRecreateGfxState...\n");
        fn_nativeRecreateGfxState(&g_jni_env, g_unity_player, 0, g_surface);
    }
    if (fn_nativeResume) {
        dprintf(1, "[unity_host] calling nativeResume...\n");
        fn_nativeResume(&g_jni_env, g_unity_player);
    }
    if (fn_nativeFocusChanged) {
        dprintf(1, "[unity_host] calling nativeFocusChanged(1)...\n");
        fn_nativeFocusChanged(&g_jni_env, g_unity_player, 1);
    }

    void (*fn_set_tfr)(int) = NULL;
    void (*fn_set_vs)(int) = NULL;
    int fps_icalls_resolved = 0;
    double last_fps_apply = 0.0;

    uint64_t il_logged = 0;
    uint64_t last_draws = 0, last_swaps = 0;
    uint32_t last_gtype = 0xffffffffu;
    uint64_t tap_down_ms[16] = {0};
    uint64_t live_down_ms = 0;
    int hold_frames = 15;
    for (int i = 0; nframes <= 0 || i < nframes; i++) {
        double ft0 = host_now_ms();
        int do_ui_log = (i == 84 || (nframes > 0 && i == nframes - 1) || (i >= 100 && i % 50 == 0));
        for (int t = 0; t < ntaps; t++) {
            if (taps[t].active && i == taps[t].frame) {
                tap_down_ms[t] = (uint64_t)host_now_ms();
                inject_tap(0, taps[t].x, taps[t].y, tap_down_ms[t]);
            }
            if (taps[t].active && i == taps[t].frame + hold_frames) {
                inject_tap(1, taps[t].x, taps[t].y, tap_down_ms[t]);
            }
            if (taps[t].active && (i == taps[t].frame + 5 || i == taps[t].frame + hold_frames + 10)) do_ui_log = 1;
        }
        /* Drain live browser input events from vsock:5002 */
        for (;;) {
            HostInEvt ev;
            if (!host_input_pop(&ev)) break;
            if (ev.kind == 0) {
                live_down_ms = (uint64_t)host_now_ms();
                inject_motion(0, ev.x, ev.y, live_down_ms);
            } else if (ev.kind == 1) {
                inject_motion(1, ev.x, ev.y, live_down_ms);
                do_ui_log = 1;
            } else if (ev.kind == 2) {
                inject_motion(2, ev.x, ev.y, live_down_ms);
            } else if (ev.kind == 3) {
                dprintf(1, "[input-text] commit '%s'\n", ev.text);
                if (fn_nativeSetInputString) {
                    lock(); void *js = mk_str_utf8_locked(ev.text); unlock();
                    fn_nativeSetInputString(&g_jni_env, g_unity_player, js);
                    lock(); ref_dec_locked(js); unlock();
                }
                if (fn_nativeSoftInputClosed) fn_nativeSoftInputClosed(&g_jni_env, g_unity_player);
                do_ui_log = 1;
            } else if (ev.kind == 4) {
                dprintf(1, "[input-text] cancel\n");
                if (fn_nativeSoftInputCanceled) fn_nativeSoftInputCanceled(&g_jni_env, g_unity_player);
                if (fn_nativeSoftInputClosed) fn_nativeSoftInputClosed(&g_jni_env, g_unity_player);
            } else if (ev.kind == 5) {
                inject_key(0, 4);
                inject_key(1, 4);
            } else if (ev.kind == 6) {
                do_ui_log = 1;
                g_last_tree_sel = 0;
            } else if (ev.kind == 7) {
                if (!g_paused) {
                    g_paused = 1;
                    dprintf(1, "[unity_host] background pause\n");
                    if (fn_nativeFocusChanged) fn_nativeFocusChanged(&g_jni_env, g_unity_player, 0);
                    if (fn_nativePause) fn_nativePause(&g_jni_env, g_unity_player);
                    host_input_send_json("{\"t\":\"paused\",\"paused\":true}");
                }
            } else if (ev.kind == 8) {
                if (g_paused) {
                    g_paused = 0;
                    dprintf(1, "[unity_host] foreground resume\n");
                    if (fn_nativeResume) fn_nativeResume(&g_jni_env, g_unity_player);
                    if (fn_nativeFocusChanged) fn_nativeFocusChanged(&g_jni_env, g_unity_player, 1);
                    host_input_send_json("{\"t\":\"paused\",\"paused\":false}");
                }
            } else if (ev.kind == 9) {
                dprintf(1, "[alert-click] button='%s'\n", ev.text);
                if (fn_nativeUnitySendMessage) {
                    size_t blen = strlen(ev.text);
                    lock();
                    void *up_cls = intern_cls_locked("com/unity3d/player/UnityPlayer");
                    void *js_obj = mk_str_utf8_locked("EtceteraAndroidManager");
                    void *js_mth = mk_str_utf8_locked("alertButtonClicked");
                    void *jb_msg = mk_array_locked("[B", 1, blen);
                    if (jb_msg && blen > 0) memcpy(get_obj(jb_msg)->arr_data, ev.text, blen);
                    unlock();
                    fn_nativeUnitySendMessage(&g_jni_env, up_cls, js_obj, js_mth, jb_msg);
                    lock();
                    ref_dec_locked(js_obj);
                    ref_dec_locked(js_mth);
                    ref_dec_locked(jb_msg);
                    unlock();
                }
            } else if (ev.kind == 10) {
                /* page -> webview event: text is "<name>@<method>@<param>" */
                dprintf(2, "[wv] event %s\n", ev.text);
                wv_deliver(ev.text);
            }
        }
        /* Deliver queued UniWebView events fired from inside dispatch */
        for (;;) {
            char mmsg[1024];
            lock();
            int has = (wv_ev_head != wv_ev_tail);
            if (has) {
                memcpy(mmsg, wv_ev_q[wv_ev_head], sizeof(mmsg));
                wv_ev_head = (wv_ev_head + 1) % WV_EV_CAP;
            }
            unlock();
            if (!has) break;
            wv_deliver(mmsg);
        }
        static double next_frame_ms = 0.0;
        if (g_paused) {
            next_frame_ms = 0.0;
            usleep(50000);
            if (nframes > 0) i--;
            continue;
        }

        static double s_lag = 0, s_rms = 0, s_per = 0, s_lagmx = 0, s_rmx = 0;
        static int s_n = 0, s_over = 0;
        static double s_prev_ft0 = 0;
        double r0 = g_framedbg ? host_now_ms() : 0;
        int r = fn_nativeRender ? fn_nativeRender(&g_jni_env, g_unity_player) : -1;
        if (g_framedbg) {
            double rms = host_now_ms() - r0;
            double lag = (g_vs_post_ms > 0) ? (r0 - g_vs_post_ms) : 0;
            double per = (s_prev_ft0 > 0) ? (ft0 - s_prev_ft0) : 0;
            s_lag += lag; s_rms += rms; s_per += per; s_n++;
            if (lag > s_lagmx) s_lagmx = lag;
            if (rms > s_rmx) s_rmx = rms;
            if (per > 17.0) s_over++;
            s_prev_ft0 = ft0;
            if (s_n >= 300) {
                dprintf(1, "[fdbg] n=%d render=%.2f/%.1fms lag=%.2f/%.1fms period=%.2fms over17=%d\n",
                        s_n, s_rms / s_n, s_rmx, s_lag / s_n, s_lagmx, s_per / s_n, s_over);
                s_lag = s_rms = s_per = s_lagmx = s_rmx = 0; s_n = s_over = 0;
            }
        }
        /* Pin UnityMain to its first allowed cpu once worker/FMOD threads have spawned so that vCPU's JIT cache stays warm */
        if (i == 5) g_host_main_cpu = unity_pin_capture(0);
        /* Uncap Unity's limiter regardless of g_target_fps — at fps=0 our own
         * pacer is off, but without this override the game's quality level
         * leaves vSyncCount=2, which self-paces to every other vsync (30fps). */
        if (g_il2cpp_handle && !fps_icalls_resolved) {
            void *(*resolve_icall)(const char *) = (void *(*)(const char *))dlsym(g_il2cpp_handle, "il2cpp_resolve_icall");
            if (resolve_icall) {
                fn_set_tfr = (void (*)(int))resolve_icall("UnityEngine.Application::set_targetFrameRate");
                fn_set_vs  = (void (*)(int))resolve_icall("UnityEngine.QualitySettings::set_vSyncCount");
            }
            if (fn_set_tfr || fn_set_vs) {
                fps_icalls_resolved = 1;
                dprintf(1, "[fps] override resolved tfr=%d vs=%d\n", !!fn_set_tfr, !!fn_set_vs);
            }
        }
        /* Leave Unity's internal frame limiter uncapped: it pads nativeRender
         * to its own clock which stacks badly with our outer pacer (measured:
         * 60fps target -> ~19ms frames). Re-applied every 500ms — game code
         * resets vSyncCount via icalls we can't see (vSyncCount=2 -> locked
         * 30fps; a frame-based poll would leave it stuck for seconds at
         * low fps, so poll by wall clock). */
        if (fps_icalls_resolved && ft0 - last_fps_apply > 500.0) {
            last_fps_apply = ft0;
            if (fn_set_vs) fn_set_vs(0);
            if (fn_set_tfr) fn_set_tfr(240);
        }
        LibBases lb = {0, il_logged};
        if (!il_logged) dl_iterate_phdr(phdr_cb, &lb);
        if (lb.ib && !il_logged) {
            il_logged = lb.ib;
            dprintf(1, "[unity_host@%d] t=%.1fms libunity=0x%lx libil2cpp=0x%lx loaded!\n",
                    i, host_now_ms() - t0, lb.ub, lb.ib);
        }
        uint32_t gt = read_game_state(lb.ib);
        if (gt != last_gtype) {
            last_gtype = gt;
            dprintf(1, "[gstate@%d] t=%.1fms type=%u\n", i, host_now_ms() - t0, gt);
            host_input_send_json("{\"t\":\"gstate\",\"frame\":%d,\"type\":%u,\"ms\":%.1f}", i, gt, host_now_ms() - t0);
        }
        if (enable_uidiag && do_ui_log && lb.ib) log_ui_diag(lb.ib, i);
        uint64_t draws = 0, tex = 0, progs = 0, swaps = 0;
        unapk_gles_stats(&draws, &tex, &progs);
        unapk_egl_stats(&swaps);
        if (i < 5 || (i % 60 == 0) || (nframes > 0 && (i % 10 == 0 || i == nframes - 1))) {
            dprintf(1, "[frame %d] t=%.1fms ret=%d draws=%lu swaps=%lu tex=%lu progs=%lu gtype=%u objs=%d/%d\n",
                    i, host_now_ms() - t0, r, draws, swaps, tex, progs, gt, live_objs, nobjs);
            host_input_send_json("{\"t\":\"stats\",\"frame\":%d,\"draws\":%lu,\"swaps\":%lu,\"tex\":%lu,\"progs\":%lu,\"gtype\":%u,\"objs\":%d}",
                            i, draws, swaps, tex, progs, gt, live_objs);
            last_draws = draws;
            last_swaps = swaps;
        }
        if (nframes <= 0 && swaps > 10 && g_target_fps > 0) {
            /* Advance on a fixed phase grid so constant clock_nanosleep wake
             * overshoot (~2-3ms under unkernel) becomes a constant phase offset
             * instead of per-frame drift — keeps 60.0fps average even with
             * UNAPK_SPIN_MS=0. Reset after a hitch/pause to avoid burst catch-up. */
            double period = 1000.0 / (double)g_target_fps;
            if (period < 7.5) period = 7.5;
            double now = host_now_ms();
            if (next_frame_ms <= 0.0 || now - next_frame_ms > period * 1.5) {
                next_frame_ms = (ft0 + period > now) ? (ft0 + period) : now;
            } else {
                next_frame_ms += period;
            }
            if (next_frame_ms > now) {
                double spin = g_pace_spin_ms;
                if (spin > 0.0) {
                    if (next_frame_ms - now > spin) sleep_abs_ms(next_frame_ms - spin);
                    while (host_now_ms() < next_frame_ms) {}
                } else {
                    sleep_abs_ms(next_frame_ms);
                }
            }
        } else if (nframes > 0) {
            usleep(1000);
        }
    }
    dprintf(1, "[unity_host] done %d frames in %.1f ms (final gtype=%u)\n", nframes, host_now_ms() - t0, last_gtype);
    unapk_gles_flush();
    _exit(0);
}
