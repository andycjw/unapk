/* Generic Rovio Ka3D (com.rovio.ka3d.*) native host for unapk.
 * Supports both 32-bit ARM (armeabi-v7a via qemu-arm) and ARM64 (arm64-v8a).
 * Works with classic Ka3D titles (Angry Birds Classic / Seasons / Rio / Space / Star Wars). */
#define HOST_BIONIC_NOSTDLIB
#include "host_common.h"
#include "host_jni.h"

/* libz.so (minimal z_stream for ZIP deflate decompression in readFile) */
typedef struct z_stream_s {
    const uint8_t *next_in;
    uint32_t avail_in;
    unsigned long total_in;
    uint8_t *next_out;
    uint32_t avail_out;
    unsigned long total_out;
    const char *msg;
    void *state;
    void *(*zalloc)(void *, uint32_t, uint32_t);
    void (*zfree)(void *, void *);
    void *opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
} z_stream;

extern int inflateInit2_(z_stream *strm, int windowBits, const char *version, int stream_size);
extern int inflate(z_stream *strm, int flush);
extern int inflateEnd(z_stream *strm);

/* ---- Asset file reader (supports .zip-wrapped assets + raw assets) ---- */
static uint8_t *read_raw_file(const char *path, size_t *out_len) {
    int fd = open(path, 0);
    if (fd < 0) return NULL;
    off_t sz = lseek(fd, 0, 2);
    if (sz <= 0 || sz > 64 * 1024 * 1024) { close(fd); return NULL; }
    lseek(fd, 0, 0);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { close(fd); return NULL; }
    size_t got = 0;
    while (got < (size_t)sz) {
        ssize_t r = read(fd, buf + got, (size_t)sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    *out_len = got;
    return buf;
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* Extract first entry from a ZIP file in memory (matches MyRenderer.readFileCompressed) */
static uint8_t *extract_first_zip_entry(const uint8_t *zip, size_t zlen, size_t *out_len) {
    if (zlen < 30 || rd32(zip) != 0x04034B50u) return NULL;
    uint16_t method = rd16(zip + 8);
    uint32_t comp_sz = rd32(zip + 18);
    uint32_t uncomp_sz = rd32(zip + 22);
    uint16_t name_len = rd16(zip + 26);
    uint16_t extra_len = rd16(zip + 28);
    size_t data_off = 30u + name_len + extra_len;
    if (data_off >= zlen) return NULL;
    size_t avail = zlen - data_off;
    if (comp_sz > 0 && comp_sz < avail) avail = comp_sz;

    if (method == 0) { /* STORED */
        uint8_t *out = (uint8_t *)malloc(avail);
        if (!out) return NULL;
        memcpy(out, zip + data_off, avail);
        *out_len = avail;
        return out;
    }
    if (method != 8) return NULL; /* only DEFLATE supported */

    size_t cap = (uncomp_sz > 0 && uncomp_sz < 64 * 1024 * 1024) ? (size_t)uncomp_sz : (avail * 4 + 65536);
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) return NULL;

    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = zip + data_off;
    zs.avail_in = (uint32_t)avail;
    if (inflateInit2_(&zs, -15, "1.2.8", (int)sizeof(z_stream)) != 0) {
        free(out);
        return NULL;
    }
    size_t total = 0;
    for (;;) {
        if (total == cap) {
            cap *= 2;
            uint8_t *nb = (uint8_t *)realloc(out, cap);
            if (!nb) { inflateEnd(&zs); free(out); return NULL; }
            out = nb;
        }
        zs.next_out = out + total;
        zs.avail_out = (uint32_t)(cap - total);
        int rc = inflate(&zs, 0);
        total = (size_t)zs.total_out;
        if (rc == 1) break; /* Z_STREAM_END */
        if (rc != 0) { inflateEnd(&zs); free(out); return NULL; }
        if (zs.avail_in == 0 && zs.avail_out > 0) break;
    }
    inflateEnd(&zs);
    *out_len = total;
    return out;
}

static void *ka3d_read_file(const char *rel) {
    if (!rel || !*rel) return NULL;
    while (*rel == '/') rel++;
    char path[512];
    size_t rlen = strlen(rel);
    int ends_zip = (rlen >= 4 && strcmp(rel + rlen - 4, ".zip") == 0);

    /* 1. Try <assets>/<rel>.zip (or <rel> if already .zip), matching MyRenderer.readFile */
    if (ends_zip) snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", rel);
    else snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s.zip", rel);
    size_t zlen = 0;
    uint8_t *zbuf = read_raw_file(path, &zlen);
    if (zbuf) {
        size_t ulen = 0;
        uint8_t *ubuf = extract_first_zip_entry(zbuf, zlen, &ulen);
        free(zbuf);
        if (ubuf) {
            void *ba = jni_mk_barr(ubuf, (int32_t)ulen);
            free(ubuf);
            return ba;
        }
    }

    /* 2. Fallback to raw uncompressed file under assets/ */
    snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", rel);
    size_t flen = 0;
    uint8_t *fbuf = read_raw_file(path, &flen);
    if (fbuf) {
        void *ba = jni_mk_barr(fbuf, (int32_t)flen);
        free(fbuf);
        return ba;
    }
    return NULL;
}

/* ---- AudioOutput.nativeMixData -> vsock:5003 pump ---- */
static void (*g_fn_mix_data)(void *env, void *obj, int64_t handle, void *barr, int32_t len) = NULL;
static volatile int64_t g_aud_handle = 0;
static volatile int32_t g_aud_rate = 44100;
static volatile int32_t g_aud_ch = 2;
static volatile int32_t g_aud_bits = 16;
static volatile float   g_aud_vol = 1.0f;
static volatile int     g_aud_playing = 0;
static volatile int     g_aud_paused = 0;
static int              g_aud_thread_started = 0;
static void            *g_aud_obj = NULL;

static void *audio_pump_thread(void *arg) {
    (void)arg;
    host_pin_to_allowed_top(1);
    const char *en = getenv("UNAPK_AUDIO_VSOCK");
    if (!en || en[0] != '1') return NULL;
    int fd = host_vsock_connect(HOST_AUDIO_VSOCK_PORT);
    if (fd < 0) return NULL;

    uint32_t rate = (uint32_t)(g_aud_rate > 0 ? g_aud_rate : 44100);
    uint16_t ch   = (uint16_t)(g_aud_ch > 0 ? g_aud_ch : 2);
    uint16_t bits = (uint16_t)(g_aud_bits > 0 ? g_aud_bits : 16);
    int frame_bytes = (int)ch * ((int)bits / 8);
    if (frame_bytes < 1) frame_bytes = 4;
    int chunk_frames = 1024;
    int chunk_bytes = chunk_frames * frame_bytes;
    dprintf(2, "[ka3d-audio] connected vsock:5003 rate=%u ch=%u bits=%u chunk=%dB\n",
            rate, ch, bits, chunk_bytes);

    JObj mix_arr;
    memset(&mix_arr, 0, sizeof(mix_arr));
    mix_arr.kind = JOK_BARR;
    mix_arr.is_global = 1;
    mix_arr.bytes = (uint8_t *)malloc((size_t)chunk_bytes);
    mix_arr.len = chunk_bytes;
    uint8_t *pkt = (uint8_t *)malloc((size_t)(12 + chunk_bytes));
    if (!mix_arr.bytes || !pkt) { close(fd); return NULL; }

    uint64_t chunk_ns = (1000000000ULL * (uint64_t)chunk_frames) / (uint64_t)rate;
    uint64_t next_ns = 0;

    for (;;) {
        if (!g_aud_playing || g_aud_paused || !g_fn_mix_data || g_aud_handle == 0) {
            next_ns = 0;
            usleep(15000);
            continue;
        }
        memset(mix_arr.bytes, 0, (size_t)chunk_bytes);
        g_fn_mix_data(&g_jni_env, g_aud_obj, g_aud_handle, &mix_arr, chunk_bytes);
        float vol = g_aud_vol;
        if (bits == 16 && vol < 0.999f) {
            int16_t *s = (int16_t *)mix_arr.bytes;
            int ns = chunk_bytes / 2;
            for (int i = 0; i < ns; i++) s[i] = (int16_t)((float)s[i] * vol);
        }
        host_audio_pack_hdr(pkt, rate, ch, bits, (uint32_t)chunk_bytes);
        memcpy(pkt + 12, mix_arr.bytes, (size_t)chunk_bytes);
        if (host_write_exact(fd, pkt, (size_t)(12 + chunk_bytes)) != 0) break;

        uint64_t cur = host_now_ns();
        if (next_ns == 0 || cur > next_ns + chunk_ns * 2) next_ns = cur + chunk_ns;
        else next_ns += chunk_ns;
        if (next_ns > cur) host_sleep_abs_ns(next_ns, 0);
    }
    free(mix_arr.bytes);
    free(pkt);
    close(fd);
    return NULL;
}

/* ---- Ka3D JNI hooks ---- */
static void *ka3d_on_new_object(void *cls, void *mid, va_list *ap, const jvalue *args) {
    (void)mid;
    JObj *cl = (JObj *)cls;
    const char *cname = (cl && cl->s1) ? cl->s1 : "Object";
    JObj *obj = jni_mk_obj(JOK_OBJ, cname, NULL, NULL);
    if (strcmp(cname, "com/rovio/ka3d/AudioOutput") == 0) {
        int64_t handle = 0;
        int32_t rate = 44100, ch = 2, bits = 16, buf_sz = 0;
        if (ap) {
            handle = va_arg(*ap, int64_t);
            rate   = va_arg(*ap, int32_t);
            ch     = va_arg(*ap, int32_t);
            bits   = va_arg(*ap, int32_t);
            buf_sz = va_arg(*ap, int32_t);
        } else if (args) {
            handle = args[0].j;
            rate   = args[1].i;
            ch     = args[2].i;
            bits   = args[3].i;
            buf_sz = args[4].i;
        }
        dprintf(1, "[ka3d] AudioOutput.<init>(handle=0x%llx rate=%d ch=%d bits=%d buf=%d)\n",
                (unsigned long long)handle, rate, ch, bits, buf_sz);
        g_aud_handle = handle;
        g_aud_rate = rate;
        g_aud_ch = ch;
        g_aud_bits = bits;
        g_aud_obj = obj;
        if (obj) obj->is_global = 1;
        if (!g_aud_thread_started) {
            g_aud_thread_started = 1;
            pthread_t tid = 0;
            pthread_create(&tid, NULL, audio_pump_thread, NULL);
        }
    }
    return obj;
}

static jvalue ka3d_on_call_method(int is_static, void *target, void *mid, va_list *ap, const jvalue *args) {
    (void)target;
    jvalue res;
    memset(&res, 0, sizeof(res));
    JObj *m = (JObj *)mid;
    const char *mn = (m && m->s1) ? m->s1 : "";
    const char *sig = (m && m->s2) ? m->s2 : "()V";

    if (is_static) {
        if (strcmp(mn, "getDefault") == 0) { res.l = jni_mk_obj(JOK_OBJ, "java/util/Locale", NULL, NULL); return res; }
        if (strcmp(mn, "getInstance") == 0) { res.l = jni_mk_obj(JOK_OBJ, "com/rovio/ka3d/App", NULL, NULL); return res; }
    } else {
        if (strcmp(mn, "readFile") == 0) {
            JObj *s = ap ? (JObj *)va_arg(*ap, void *) : (args ? (JObj *)args[0].l : NULL);
            res.l = ka3d_read_file((s && s->s1) ? s->s1 : "");
            return res;
        }
        if (strcmp(mn, "getUniqueId") == 0 || strcmp(mn, "getUniqueIdHash") == 0) {
            res.l = jni_mk_str("unapk-ka3d-0001");
            return res;
        }
        if (strcmp(mn, "toString") == 0) { res.l = jni_mk_str("en_US"); return res; }
        if (strcmp(mn, "put") == 0) { res.l = NULL; return res; }
        if (strcmp(mn, "startOutput") == 0) { g_aud_playing = 1; return res; }
        if (strcmp(mn, "stopOutput") == 0) { g_aud_playing = 0; return res; }
        if (strcmp(mn, "setMasterVolume") == 0) {
            if (ap) g_aud_vol = (float)va_arg(*ap, double);
            else if (args) g_aud_vol = args[0].f;
            return res;
        }
        if (strcmp(mn, "openURL") == 0) {
            JObj *s = ap ? (JObj *)va_arg(*ap, void *) : (args ? (JObj *)args[0].l : NULL);
            if (s && s->s1 && (strncmp(s->s1, "http://", 7) == 0 || strncmp(s->s1, "https://", 8) == 0)) {
                host_input_send_json("{\"t\":\"openurl\",\"url\":\"%s\"}", s->s1);
            }
            return res;
        }
    }

    const char *rp = sig;
    while (*rp && *rp != ')') rp++;
    if (*rp == ')') rp++;
    if (*rp == 'L') {
        res.l = (strncmp(rp, "Ljava/lang/String;", 18) == 0)
            ? jni_mk_str("")
            : (void *)jni_mk_obj(JOK_OBJ, "java/lang/Object", NULL, NULL);
    } else if (*rp == '[') {
        res.l = jni_mk_barr(NULL, 0);
    }
    return res;
}

/* ---- Pause/resume out-of-band input hook ---- */
static volatile int g_paused = 0;
static int ka3d_on_oob_evt(const HostInEvt *ev) {
    if (ev->kind == 7) { g_paused = 1; return 1; }
    if (ev->kind == 8) { g_paused = 0; return 1; }
    return 0;
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    double t0 = host_now_ms();
    host_pin_to_allowed_top(0);

    uint64_t pace_spin_ns = 0;
    {
        const char *se = getenv("UNAPK_SPIN_MS");
        if (se && *se) {
            long sv = strtol(se, NULL, 10);
            if (sv > 0) pace_spin_ns = (uint64_t)(sv > 5 ? 5 : sv) * 1000000ULL;
        }
    }

    HostJniHooks hooks = { "com/rovio/ka3d/MyRenderer", ka3d_on_new_object, ka3d_on_call_method };
    host_jni_init(&hooks);

    const char *we = getenv("UNAPK_W"), *he = getenv("UNAPK_H");
    int disp_w = (we && *we) ? (int)strtol(we, NULL, 10) : 854;
    int disp_h = (he && *he) ? (int)strtol(he, NULL, 10) : 480;
    const char *pkg = getenv("UNAPK_PKG");
    if (!pkg || !*pkg) pkg = "com.rovio.angrybirds";
    const char *lib_name = getenv("UNAPK_LIB");
    if (!lib_name || !*lib_name) lib_name = "libangrybirds.so";
    const char *fps_env = getenv("UNAPK_FPS");
    int target_fps = (fps_env && *fps_env) ? (int)strtol(fps_env, NULL, 10) : 60;
    if (target_fps < 0 || target_fps > 120) target_fps = 60;

    char save_dir[256];
    snprintf(save_dir, sizeof(save_dir), "/data/user/0/%s/files", pkg);
    host_mkdirs_p(save_dir);

    host_input_start("ka3d-input", ka3d_on_oob_evt);

    void *dpy = NULL, *surf = NULL, *ctx = NULL;
    host_egl_init(&dpy, &surf, &ctx);

    /* Allow pre-API-23 legacy .so text relocations on Android 6/7 Bionic linker */
    {
        void (*fn_set_sdk)(uint32_t) = dlsym((void *)-1, "android_set_application_target_sdk_version");
        if (!fn_set_sdk) {
            void *hdl = dlopen("libdl.so", RTLD_NOW);
            if (hdl) fn_set_sdk = dlsym(hdl, "android_set_application_target_sdk_version");
        }
        if (fn_set_sdk) fn_set_sdk(19);
    }

    char lib_path[256];
    snprintf(lib_path, sizeof(lib_path), "/mnt/work/app/lib/%s", lib_name);
    dprintf(1, "[ka3d_host] %s %dx%d dlopen %s...\n", pkg, disp_w, disp_h, lib_path);
    void *h = dlopen(lib_path, RTLD_NOW);
    if (!h) {
        dprintf(1, "[ka3d_host] FAIL dlopen %s: %s\n", lib_path, dlerror());
        return 1;
    }

    uint8_t (*fn_init)(void *, void *, int32_t, int32_t, void *) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativeInit");
    uint8_t (*fn_resize)(void *, void *, int32_t, int32_t) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativeResize");
    uint8_t (*fn_update)(void *, void *) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativeUpdate");
    void (*fn_input)(void *, void *, int32_t, float, float, int32_t) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativeInput");
    void (*fn_key)(void *, void *, int32_t, int32_t) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativeKeyInput");
    void (*fn_pause)(void *, void *) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativePause");
    void (*fn_resume)(void *, void *) = dlsym(h, "Java_com_rovio_ka3d_MyRenderer_nativeResume");
    g_fn_mix_data = dlsym(h, "Java_com_rovio_ka3d_AudioOutput_nativeMixData");

    if (!fn_init || !fn_update) {
        dprintf(1, "[ka3d_host] FAIL missing nativeInit/nativeUpdate symbols\n");
        return 1;
    }

    JObj *renderer = jni_mk_obj(JOK_OBJ, "com/rovio/ka3d/MyRenderer", NULL, NULL);
    if (renderer) renderer->is_global = 1;

    dprintf(1, "[ka3d_host] calling nativeInit(%d, %d, %s)...\n", disp_w, disp_h, save_dir);
    uint8_t ok = fn_init(&g_jni_env, renderer, disp_w, disp_h, jni_mk_str(save_dir));
    dprintf(1, "[ka3d_host] nativeInit -> %u\n", (unsigned)ok);
    if (!ok) return 1;
    if (fn_resize) fn_resize(&g_jni_env, renderer, disp_w, disp_h);

    dprintf(1, "[ka3d_host] entering main loop at %.1fms (fps=%d)\n", host_now_ms() - t0, target_fps);
    host_input_send_json("{\"t\":\"gstate\",\"frame\":0,\"type\":1,\"ms\":%.1f}", host_now_ms() - t0);

    const char *fdbg_env = getenv("UNAPK_FRAMEDBG");
    int fdbg = (fdbg_env && fdbg_env[0] == '1');
    int was_paused = 0;
    uint64_t period_ns = (target_fps > 0) ? (1000000000ULL / (uint64_t)target_fps) : 0;
    uint64_t next_ns = 0;
    uint64_t prev_f_ns = 0, sum_upd_ns = 0, max_upd_ns = 0, sum_swap_ns = 0, sum_per_ns = 0;
    int fdbg_n = 0, fdbg_over = 0;

    for (int frame = 0; ; frame++) {
        if (g_paused) {
            if (!was_paused) {
                was_paused = 1;
                g_aud_paused = 1;
                if (fn_pause) fn_pause(&g_jni_env, renderer);
                host_input_send_json("{\"t\":\"paused\",\"paused\":true}");
            }
            next_ns = 0;
            prev_f_ns = 0;
            usleep(30000);
            continue;
        } else if (was_paused) {
            was_paused = 0;
            g_aud_paused = 0;
            if (fn_resume) fn_resume(&g_jni_env, renderer);
            if (g_aud_handle) g_aud_playing = 1;
            host_input_send_json("{\"t\":\"paused\",\"paused\":false}");
        }

        HostInEvt ev;
        while (host_input_pop(&ev)) {
            if ((ev.kind == 0 || ev.kind == 1 || ev.kind == 2) && fn_input) {
                fn_input(&g_jni_env, renderer, ev.kind, ev.x, ev.y, host_map_ptr_id(ev.kind, ev.pid));
            } else if (ev.kind == 5 && fn_key) {
                fn_key(&g_jni_env, renderer, 4, 1);
                fn_key(&g_jni_env, renderer, 4, 0);
            }
        }

        uint64_t t_start = fdbg ? host_now_ns() : 0;
        if (!fn_update(&g_jni_env, renderer)) {
            dprintf(1, "[ka3d_host] nativeUpdate returned false at frame %d\n", frame);
            break;
        }
        uint64_t t_upd = fdbg ? host_now_ns() : 0;
        eglSwapBuffers(dpy, surf);
        uint64_t t_swap = fdbg ? host_now_ns() : 0;

        if (fdbg) {
            uint64_t du = t_upd - t_start;
            uint64_t ds = t_swap - t_upd;
            sum_upd_ns += du;
            if (du > max_upd_ns) max_upd_ns = du;
            sum_swap_ns += ds;
            if (prev_f_ns) {
                uint64_t dp = t_start - prev_f_ns;
                sum_per_ns += dp;
                if (dp > 17500000ULL) fdbg_over++;
            }
            prev_f_ns = t_start;
            if (++fdbg_n >= 120) {
                dprintf(1, "[fdbg] n=%d upd=%.2f/%.2fms swap=%.2fms per=%.2fms over17=%d nobjs=%d\n",
                        fdbg_n, (double)sum_upd_ns / (fdbg_n * 1e6), (double)max_upd_ns / 1e6,
                        (double)sum_swap_ns / (fdbg_n * 1e6),
                        (double)sum_per_ns / ((fdbg_n > 1 ? fdbg_n - 1 : 1) * 1e6),
                        fdbg_over, g_jni_nobjs);
                sum_upd_ns = max_upd_ns = sum_swap_ns = sum_per_ns = 0;
                fdbg_n = fdbg_over = 0;
            }
        }

        if (frame < 5 || (frame % 60 == 0)) {
            uint64_t swaps = 0;
            unapk_egl_stats(&swaps);
            host_input_send_json("{\"t\":\"stats\",\"frame\":%d,\"swaps\":%llu,\"gtype\":1}", frame, (unsigned long long)swaps);
        }

        host_pace_frame(&next_ns, period_ns, pace_spin_ns);
    }
    return 0;
}
