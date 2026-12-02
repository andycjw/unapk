/* Generic Rovio Ka3D (com.rovio.ka3d) native host for unapk.
 * Supports classic Rovio titles (Angry Birds Classic, Seasons, Rio, Space, etc.)
 * on 32-bit armeabi-v7a (via qemu-arm) or arm64-v8a.
 * Reuses libGLESv1_CM -> libGLESv2 (vsock:5000), libEGL, liblog, libz,
 * streams mixed PCM from AudioOutput.nativeMixData -> vsock:5003,
 * and handles live touch/key/pause/openurl over vsock:5002.
 */
#include <stddef.h>
#include <stdarg.h>

typedef unsigned char uint8_t;
typedef signed char int8_t;
typedef unsigned short uint16_t;
typedef short int16_t;
typedef unsigned int uint32_t;
typedef int int32_t;
typedef unsigned long long uint64_t;
typedef long long int64_t;
typedef long ssize_t;
typedef long off_t;
typedef long pthread_t;

struct timespec { long tv_sec; long tv_nsec; };
struct structors_t { void (*preinit_array)(void); void (*init_array)(void); void (*fini_array)(void); };

extern void __libc_init(void *raw_args, void (*onexit)(void), int (*slingshot)(int, char **, char **), const struct structors_t *structors) __attribute__((noreturn));
extern int dprintf(int fd, const char *fmt, ...);
extern int snprintf(char *buf, size_t sz, const char *fmt, ...);
extern int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap);
extern void *malloc(size_t sz);
extern void *calloc(size_t n, size_t sz);
extern void *realloc(void *p, size_t sz);
extern void free(void *p);
extern void *memcpy(void *d, const void *s, size_t n);
extern void *memset(void *s, int c, size_t n);
extern size_t strlen(const char *s);
extern int strcmp(const char *a, const char *b);
extern int strncmp(const char *a, const char *b, size_t n);
extern char *strdup(const char *s);
extern char *getenv(const char *name);
extern long strtol(const char *nptr, char **endptr, int base);
extern int clock_gettime(int clk_id, struct timespec *tp);
extern int clock_nanosleep(int clk_id, int flags, const struct timespec *req, struct timespec *rem);
extern int usleep(unsigned int usec);
extern int mkdir(const char *path, unsigned int mode);
extern int open(const char *path, int flags, ...);
extern ssize_t read(int fd, void *buf, size_t count);
extern ssize_t write(int fd, const void *buf, size_t count);
extern off_t lseek(int fd, off_t offset, int whence);
extern int close(int fd);
extern int socket(int domain, int type, int protocol);
extern int connect(int fd, const void *addr, uint32_t addrlen);
extern void *dlopen(const char *filename, int flag);
extern void *dlsym(void *handle, const char *symbol);
extern const char *dlerror(void);
extern int pthread_mutex_init(void *m, const void *attr);
extern int pthread_mutex_lock(void *m);
extern int pthread_mutex_unlock(void *m);
extern int pthread_create(pthread_t *thr, const void *attr, void *(*fn)(void *), void *arg);
extern int sched_getaffinity(int pid, size_t cpusetsize, void *mask);
extern int sched_setaffinity(int pid, size_t cpusetsize, const void *mask);

/* libEGL.so */
extern void *eglGetDisplay(void *nat);
extern unsigned int eglInitialize(void *dpy, int *maj, int *min);
extern unsigned int eglChooseConfig(void *dpy, const int *attrib, void **configs, int config_size, int *num_config);
extern void *eglCreateWindowSurface(void *dpy, void *cfg, void *win, const int *attrib);
extern void *eglCreateContext(void *dpy, void *cfg, void *share, const int *attrib);
extern unsigned int eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx);
extern unsigned int eglSwapBuffers(void *dpy, void *surf);
extern void unapk_egl_stats(uint64_t *swaps);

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
    void *zalloc;
    void *zfree;
    void *opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
} z_stream;

extern int inflateInit2_(z_stream *strm, int windowBits, const char *version, int stream_size);
extern int inflate(z_stream *strm, int flush);
extern int inflateEnd(z_stream *strm);

#define CLOCK_MONOTONIC 1
#define TIMER_ABSTIME 1
#define RTLD_NOW 2
#define AF_VSOCK 40
#define SOCK_STREAM 1
#define VMADDR_CID_HOST 2
#define INPUT_VSOCK_PORT 5002
#define AUDIO_VSOCK_PORT 5003

int main(int argc, char **argv, char **envp);
#if defined(__aarch64__)
__asm__(
    ".global _start\n"
    ".type _start, %function\n"
    "_start:\n"
    "  mov x0, sp\n"
    "  mov x1, #0\n"
    "  adrp x2, main\n"
    "  add x2, x2, :lo12:main\n"
    "  sub sp, sp, #32\n"
    "  stp xzr, xzr, [sp]\n"
    "  stp xzr, xzr, [sp, #16]\n"
    "  mov x3, sp\n"
    "  bl __libc_init\n"
);
#elif defined(__arm__)
__asm__(
    ".arm\n"
    ".global _start\n"
    ".type _start, %function\n"
    "_start:\n"
    "  mov r0, sp\n"
    "  mov r1, #0\n"
    "  ldr r2, 1f\n"
    "2:\n"
    "  add r2, pc, r2\n"
    "  sub sp, sp, #16\n"
    "  mov r3, #0\n"
    "  str r3, [sp, #0]\n"
    "  str r3, [sp, #4]\n"
    "  str r3, [sp, #8]\n"
    "  mov r3, sp\n"
    "  bl __libc_init\n"
    "1:\n"
    "  .word main - (2b + 8)\n"
);
#endif

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t g_pace_spin_ns = 0;
static uint32_t g_allowed_mask[4] = {0, 0, 0, 0};

/* Pin to the n-th allowed CPU from the top (n=0 -> highest CPU, avoiding CPU 0
 * which handles kernel/virtio/timer IRQs; n=1 -> second-highest CPU). */
static int pin_to_allowed_top(int from_top) {
    uint32_t m[4] = { g_allowed_mask[0], g_allowed_mask[1], g_allowed_mask[2], g_allowed_mask[3] };
    if (!(m[0] | m[1] | m[2] | m[3])) {
        if (sched_getaffinity(0, sizeof(m), m) != 0) return -1;
        memcpy(g_allowed_mask, m, sizeof(m));
    }
    int cpus[128], ncpus = 0;
    for (int cpu = 0; cpu < 128; cpu++) {
        if (m[cpu >> 5] & (1u << (cpu & 31))) cpus[ncpus++] = cpu;
    }
    if (ncpus <= 0) return -1;
    int idx = ncpus - 1 - from_top;
    if (idx < 0) idx = 0;
    int target = cpus[idx];
    uint32_t one[4] = {0, 0, 0, 0};
    one[target >> 5] = (1u << (target & 31));
    sched_setaffinity(0, sizeof(one), one);
    return target;
}

static void sleep_abs_ns(uint64_t deadline_ns) {
    uint64_t cur = now_ns();
    if (cur >= deadline_ns) return;
    if (g_pace_spin_ns > 0 && deadline_ns - cur > g_pace_spin_ns) {
        uint64_t wake_ns = deadline_ns - g_pace_spin_ns;
        struct timespec ts = { (long)(wake_ns / 1000000000ULL), (long)(wake_ns % 1000000000ULL) };
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && now_ns() < wake_ns) {}
    } else if (g_pace_spin_ns == 0) {
        struct timespec ts = { (long)(deadline_ns / 1000000000ULL), (long)(deadline_ns % 1000000000ULL) };
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && now_ns() < deadline_ns) {}
        return;
    }
    while (now_ns() < deadline_ns) {}
}

static void mkdirs_p(const char *path) {
    char tmp[512];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return;
    memcpy(tmp, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') { tmp[i] = 0; mkdir(tmp, 0755); tmp[i] = '/'; }
    }
    mkdir(tmp, 0755);
}

/* ---- vsock helpers ---- */
struct sockaddr_vm_k {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

static int read_exact(int fd, void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    size_t off = 0;
    while (off < n) {
        ssize_t r = read(fd, p + off, n - off);
        if (r <= 0) return -1;
        off += (size_t)r;
    }
    return 0;
}

static int write_exact(int fd, const void *src, size_t n) {
    const uint8_t *p = (const uint8_t *)src;
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, p + off, n - off);
        if (w <= 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

static int g_in_fd = -1;
static uint64_t g_tx_mtx[8];

static void input_send_json(const char *fmt, ...) {
    int fd = g_in_fd;
    if (fd < 0) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof(buf) - 1) n = (int)(sizeof(buf) - 2);
    buf[n++] = '\n';
    pthread_mutex_lock(g_tx_mtx);
    if (g_in_fd >= 0) write_exact(g_in_fd, buf, (size_t)n);
    pthread_mutex_unlock(g_tx_mtx);
}

/* ---- Minimal JNIEnv + JavaVM for com.rovio.ka3d ---- */
typedef union {
    uint8_t z; int8_t b; uint16_t c; int16_t s;
    int32_t i; int64_t j; float f; double d; void *l;
} jvalue;

enum { OK_CLS = 1, OK_OBJ = 2, OK_STR = 3, OK_BARR = 4, OK_MID = 5 };
typedef struct {
    int kind;
    int is_global;
    char *s1;
    char *s2;
    char *s3;
    uint8_t *bytes;
    int32_t len;
} JObj;

#define MAX_JOBJS 32768
static JObj *g_objs[MAX_JOBJS];
static int g_nobjs = 0;
static JObj *g_cls_cache[64];
static int g_ncls = 0;
static uint64_t g_jni_mtx[8];

static void *g_jni_env;
static void *g_java_vm;
static void *g_jni_table[256];
static void *g_vm_table[16];

static JObj *mk_obj(int kind, const char *s1, const char *s2, const char *s3) {
    JObj *o = (JObj *)calloc(1, sizeof(JObj));
    if (!o) return NULL;
    o->kind = kind;
    if (s1) o->s1 = strdup(s1);
    if (s2) o->s2 = strdup(s2);
    if (s3) o->s3 = strdup(s3);
    pthread_mutex_lock(g_jni_mtx);
    if (g_nobjs < MAX_JOBJS) g_objs[g_nobjs++] = o;
    pthread_mutex_unlock(g_jni_mtx);
    return o;
}

static void *mk_str(const char *s) { return mk_obj(OK_STR, s ? s : "", NULL, NULL); }

static void *mk_cls(const char *nm) {
    if (!nm) nm = "java/lang/Object";
    pthread_mutex_lock(g_jni_mtx);
    for (int i = 0; i < g_ncls; i++) {
        if (g_cls_cache[i]->s1 && strcmp(g_cls_cache[i]->s1, nm) == 0) {
            void *r = g_cls_cache[i];
            pthread_mutex_unlock(g_jni_mtx);
            return r;
        }
    }
    pthread_mutex_unlock(g_jni_mtx);
    JObj *c = mk_obj(OK_CLS, nm, NULL, NULL);
    if (c) {
        c->is_global = 1;
        pthread_mutex_lock(g_jni_mtx);
        if (g_ncls < 64) g_cls_cache[g_ncls++] = c;
        pthread_mutex_unlock(g_jni_mtx);
    }
    return c;
}

static void *mk_barr(const uint8_t *data, int32_t len) {
    if (len < 0) len = 0;
    JObj *o = mk_obj(OK_BARR, NULL, NULL, NULL);
    if (!o) return NULL;
    o->bytes = (uint8_t *)malloc((size_t)(len > 0 ? len : 1));
    if (!o->bytes) { o->len = 0; return o; }
    if (data && len > 0) memcpy(o->bytes, data, (size_t)len);
    else if (len > 0) memset(o->bytes, 0, (size_t)len);
    o->len = len;
    return o;
}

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
            void *ba = mk_barr(ubuf, (int32_t)ulen);
            free(ubuf);
            return ba;
        }
    }

    /* 2. Fallback to raw uncompressed file under assets/ */
    snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", rel);
    size_t flen = 0;
    uint8_t *fbuf = read_raw_file(path, &flen);
    if (fbuf) {
        void *ba = mk_barr(fbuf, (int32_t)flen);
        free(fbuf);
        return ba;
    }
    return NULL;
}

/* ---- AudioOutput nativeMixData -> vsock:5003 pump ---- */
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
    pin_to_allowed_top(1);
    const char *en = getenv("UNAPK_AUDIO_VSOCK");
    if (!en || en[0] != '1') return NULL;
    int fd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    struct sockaddr_vm_k svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK;
    svm.svm_cid = VMADDR_CID_HOST;
    svm.svm_port = AUDIO_VSOCK_PORT;
    if (connect(fd, &svm, sizeof(svm)) != 0) {
        close(fd);
        return NULL;
    }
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
    mix_arr.kind = OK_BARR;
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
        uint32_t pay = (uint32_t)chunk_bytes;
        memcpy(pkt + 0, &rate, 4);
        memcpy(pkt + 4, &ch, 2);
        memcpy(pkt + 6, &bits, 2);
        memcpy(pkt + 8, &pay, 4);
        memcpy(pkt + 12, mix_arr.bytes, (size_t)chunk_bytes);
        if (write_exact(fd, pkt, (size_t)(12 + chunk_bytes)) != 0) break;

        uint64_t cur = now_ns();
        if (next_ns == 0 || cur > next_ns + chunk_ns * 2) next_ns = cur + chunk_ns;
        else next_ns += chunk_ns;
        if (next_ns > cur) {
            struct timespec ts = { (long)(next_ns / 1000000000ULL), (long)(next_ns % 1000000000ULL) };
            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && now_ns() < next_ns) {}
        }
    }
    free(mix_arr.bytes);
    free(pkt);
    close(fd);
    return NULL;
}

/* ---- JNI table implementation ---- */
static int32_t jni_GetVersion(void *e) { (void)e; return 0x00010006; }
static void *jni_unimpl_stub(void *e, ...) { (void)e; return NULL; }
static void *jni_FindClass(void *e, const char *nm) { (void)e; return mk_cls(nm); }
static void *jni_GetSuperclass(void *e, void *c) { (void)e;(void)c; return mk_cls("java/lang/Object"); }
static uint8_t jni_IsAssignableFrom(void *e, void *a, void *b) { (void)e;(void)a;(void)b; return 1; }
static int32_t jni_Throw(void *e, void *x) { (void)e;(void)x; return 0; }
static int32_t jni_ThrowNew(void *e, void *c, const char *m) { (void)e;(void)c; dprintf(2, "[jni] ThrowNew: %s\n", m?m:""); return 0; }
static void *jni_ExceptionOccurred(void *e) { (void)e; return NULL; }
static void jni_ExceptionDescribe(void *e) { (void)e; }
static void jni_ExceptionClear(void *e) { (void)e; }
static uint8_t jni_ExceptionCheck(void *e) { (void)e; return 0; }
static int32_t jni_PushLocalFrame(void *e, int32_t c) { (void)e;(void)c; return 0; }
static void *jni_PopLocalFrame(void *e, void *r) { (void)e; return r; }
static void *jni_NewGlobalRef(void *e, void *o) { (void)e; if (o) ((JObj *)o)->is_global = 1; return o; }
static void jni_DeleteGlobalRef(void *e, void *o) { (void)e;(void)o; }
static void jni_DeleteLocalRef(void *e, void *o) {
    (void)e;
    JObj *j = (JObj *)o;
    if (!j || j->is_global || j->kind != OK_BARR) return;
    /* Free temporary readFile byte[] buffers to keep 32-bit guest RAM low */
    if (j->bytes) { free(j->bytes); j->bytes = NULL; j->len = 0; }
}
static uint8_t jni_IsSameObject(void *e, void *a, void *b) { (void)e; return a == b ? 1 : 0; }
static void *jni_NewLocalRef(void *e, void *o) { (void)e; return o; }
static int32_t jni_EnsureLocalCapacity(void *e, int32_t c) { (void)e;(void)c; return 0; }
static void *jni_AllocObject(void *e, void *c) { (void)e; JObj *cl = (JObj *)c; return mk_obj(OK_OBJ, cl ? cl->s1 : "Object", NULL, NULL); }
static void *jni_GetObjectClass(void *e, void *o) {
    (void)e;
    JObj *j = (JObj *)o;
    if (j && j->kind == OK_OBJ && j->s1) return mk_cls(j->s1);
    if (j && j->kind == OK_STR) return mk_cls("java/lang/String");
    return mk_cls("com/rovio/ka3d/MyRenderer");
}
static uint8_t jni_IsInstanceOf(void *e, void *o, void *c) { (void)e;(void)o;(void)c; return 1; }
static void *jni_GetMethodID(void *e, void *c, const char *nm, const char *sig) {
    (void)e; JObj *cl = (JObj *)c;
    return mk_obj(OK_MID, nm ? nm : "", sig ? sig : "", (cl && cl->s1) ? cl->s1 : "");
}
static void *jni_GetStaticMethodID(void *e, void *c, const char *nm, const char *sig) {
    return jni_GetMethodID(e, c, nm, sig);
}
static void *jni_GetFieldID(void *e, void *c, const char *nm, const char *sig) {
    return jni_GetMethodID(e, c, nm, sig);
}

static void *jni_NewObjectV(void *e, void *cls, void *mid, va_list ap) {
    (void)e; (void)mid;
    JObj *cl = (JObj *)cls;
    const char *cname = (cl && cl->s1) ? cl->s1 : "Object";
    JObj *obj = mk_obj(OK_OBJ, cname, NULL, NULL);
    if (strcmp(cname, "com/rovio/ka3d/AudioOutput") == 0) {
        int64_t handle = va_arg(ap, int64_t);
        int32_t rate   = va_arg(ap, int32_t);
        int32_t ch     = va_arg(ap, int32_t);
        int32_t bits   = va_arg(ap, int32_t);
        int32_t buf_sz = va_arg(ap, int32_t);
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
static void *jni_NewObject(void *e, void *cls, void *mid, ...) {
    va_list ap; va_start(ap, mid);
    void *r = jni_NewObjectV(e, cls, mid, ap);
    va_end(ap);
    return r;
}
static void *jni_NewObjectA(void *e, void *cls, void *mid, const jvalue *args) {
    (void)e; (void)mid;
    JObj *cl = (JObj *)cls;
    const char *cname = (cl && cl->s1) ? cl->s1 : "Object";
    JObj *obj = mk_obj(OK_OBJ, cname, NULL, NULL);
    if (strcmp(cname, "com/rovio/ka3d/AudioOutput") == 0 && args) {
        g_aud_handle = args[0].j;
        g_aud_rate   = args[1].i;
        g_aud_ch     = args[2].i;
        g_aud_bits   = args[3].i;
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

static void *jni_CallObjectMethodV(void *e, void *obj, void *mid, va_list ap) {
    (void)e; (void)obj;
    JObj *m = (JObj *)mid;
    const char *mn = (m && m->s1) ? m->s1 : "";
    if (strcmp(mn, "readFile") == 0) {
        JObj *s = (JObj *)va_arg(ap, void *);
        return ka3d_read_file((s && s->s1) ? s->s1 : "");
    }
    if (strcmp(mn, "getUniqueId") == 0 || strcmp(mn, "getUniqueIdHash") == 0) {
        return mk_str("unapk-ka3d-0001");
    }
    if (strcmp(mn, "toString") == 0) {
        return mk_str("en_US");
    }
    if (strcmp(mn, "put") == 0) {
        return NULL;
    }
    return mk_str("");
}
static void *jni_CallObjectMethod(void *e, void *o, void *m, ...) {
    va_list ap; va_start(ap, m); void *r = jni_CallObjectMethodV(e, o, m, ap); va_end(ap); return r;
}
static void *jni_CallObjectMethodA(void *e, void *o, void *m, const jvalue *args) {
    (void)e;(void)o;
    JObj *md = (JObj *)m;
    const char *mn = (md && md->s1) ? md->s1 : "";
    if (strcmp(mn, "readFile") == 0 && args) {
        JObj *s = (JObj *)args[0].l;
        return ka3d_read_file((s && s->s1) ? s->s1 : "");
    }
    if (strcmp(mn, "getUniqueId") == 0 || strcmp(mn, "getUniqueIdHash") == 0) return mk_str("unapk-ka3d-0001");
    if (strcmp(mn, "toString") == 0) return mk_str("en_US");
    return NULL;
}

static uint8_t jni_CallBooleanMethodV(void *e, void *o, void *m, va_list ap) {
    (void)e;(void)o;(void)m;(void)ap;
    return 0; /* isSilentProfile() -> false */
}
static uint8_t jni_CallBooleanMethod(void *e, void *o, void *m, ...) {
    va_list ap; va_start(ap, m); uint8_t r = jni_CallBooleanMethodV(e,o,m,ap); va_end(ap); return r;
}
static int32_t jni_CallIntMethodV(void *e, void *o, void *m, va_list ap) { (void)e;(void)o;(void)m;(void)ap; return 0; }
static int32_t jni_CallIntMethod(void *e, void *o, void *m, ...) { return 0; }
static int64_t jni_CallLongMethodV(void *e, void *o, void *m, va_list ap) { (void)e;(void)o;(void)m;(void)ap; return 0; }
static int64_t jni_CallLongMethod(void *e, void *o, void *m, ...) { return 0; }
static float   jni_CallFloatMethodV(void *e, void *o, void *m, va_list ap) { (void)e;(void)o;(void)m;(void)ap; return 0.0f; }
static float   jni_CallFloatMethod(void *e, void *o, void *m, ...) { return 0.0f; }

static void jni_CallVoidMethodV(void *e, void *o, void *mid, va_list ap) {
    (void)e; (void)o;
    JObj *m = (JObj *)mid;
    const char *mn = (m && m->s1) ? m->s1 : "";
    if (strcmp(mn, "startOutput") == 0) {
        g_aud_playing = 1;
    } else if (strcmp(mn, "stopOutput") == 0) {
        g_aud_playing = 0;
    } else if (strcmp(mn, "setMasterVolume") == 0) {
        double v = va_arg(ap, double);
        g_aud_vol = (float)v;
    } else if (strcmp(mn, "openURL") == 0) {
        JObj *s = (JObj *)va_arg(ap, void *);
        if (s && s->s1 && (strncmp(s->s1, "http://", 7) == 0 || strncmp(s->s1, "https://", 8) == 0)) {
            input_send_json("{\"t\":\"openurl\",\"url\":\"%s\"}", s->s1);
        }
    }
}
static void jni_CallVoidMethod(void *e, void *o, void *m, ...) {
    va_list ap; va_start(ap, m); jni_CallVoidMethodV(e, o, m, ap); va_end(ap);
}
static void jni_CallVoidMethodA(void *e, void *o, void *m, const jvalue *args) {
    (void)e;(void)o;
    JObj *md = (JObj *)m;
    const char *mn = (md && md->s1) ? md->s1 : "";
    if (strcmp(mn, "startOutput") == 0) g_aud_playing = 1;
    else if (strcmp(mn, "stopOutput") == 0) g_aud_playing = 0;
    else if (strcmp(mn, "setMasterVolume") == 0 && args) g_aud_vol = args[0].f;
}

static void *jni_CallStaticObjectMethodV(void *e, void *c, void *mid, va_list ap) {
    (void)e; (void)c; (void)ap;
    JObj *m = (JObj *)mid;
    const char *mn = (m && m->s1) ? m->s1 : "";
    if (strcmp(mn, "getDefault") == 0) return mk_obj(OK_OBJ, "java/util/Locale", NULL, NULL);
    if (strcmp(mn, "getInstance") == 0) return mk_obj(OK_OBJ, "com/rovio/ka3d/App", NULL, NULL);
    return mk_obj(OK_OBJ, "java/lang/Object", NULL, NULL);
}
static void *jni_CallStaticObjectMethod(void *e, void *c, void *m, ...) {
    va_list ap; va_start(ap, m); void *r = jni_CallStaticObjectMethodV(e, c, m, ap); va_end(ap); return r;
}
static void jni_CallStaticVoidMethodV(void *e, void *c, void *m, va_list ap) { (void)e;(void)c;(void)m;(void)ap; }
static void jni_CallStaticVoidMethod(void *e, void *c, void *m, ...) { (void)e;(void)c;(void)m; }
static uint8_t jni_CallStaticBooleanMethod(void *e, void *c, void *m, ...) { (void)e;(void)c;(void)m; return 0; }
static int32_t jni_CallStaticIntMethod(void *e, void *c, void *m, ...) { (void)e;(void)c;(void)m; return 0; }

/* Strings & Arrays */
static void *jni_NewString(void *e, const uint16_t *u, int32_t len) {
    (void)e;
    if (!u || len <= 0) return mk_str("");
    char *s = (char *)malloc((size_t)len + 1);
    if (!s) return mk_str("");
    for (int32_t i = 0; i < len; i++) s[i] = (u[i] < 128) ? (char)u[i] : '?';
    s[len] = 0;
    void *r = mk_str(s);
    free(s);
    return r;
}
static int32_t jni_GetStringLength(void *e, void *s) { (void)e; JObj *j = (JObj *)s; return (j && j->s1) ? (int32_t)strlen(j->s1) : 0; }
static const uint16_t *jni_GetStringChars(void *e, void *s, uint8_t *iscopy) {
    (void)e; if (iscopy) *iscopy = 1;
    JObj *j = (JObj *)s;
    const char *cs = (j && j->s1) ? j->s1 : "";
    size_t n = strlen(cs);
    uint16_t *u = (uint16_t *)malloc((n + 1) * 2);
    if (!u) return NULL;
    for (size_t i = 0; i <= n; i++) u[i] = (uint8_t)cs[i];
    return u;
}
static void jni_ReleaseStringChars(void *e, void *s, const uint16_t *chars) { (void)e;(void)s; if (chars) free((void *)chars); }
static void jni_GetStringUTFRegion(void *e, void *s, int32_t start, int32_t len, char *buf) {
    (void)e; JObj *j = (JObj *)s;
    const char *cs = (j && j->s1) ? j->s1 : "";
    int32_t n = (int32_t)strlen(cs);
    if (!buf || start < 0 || len < 0) return;
    if (start > n) start = n;
    if (start + len > n) len = n - start;
    memcpy(buf, cs + start, (size_t)len);
    buf[len] = 0;
}
static void *jni_NewStringUTF(void *e, const char *s) { (void)e; return mk_str(s); }
static int32_t jni_GetStringUTFLength(void *e, void *s) { (void)e; JObj *j = (JObj *)s; return (j && j->s1) ? (int32_t)strlen(j->s1) : 0; }
static const char *jni_GetStringUTFChars(void *e, void *s, uint8_t *iscopy) {
    (void)e; if (iscopy) *iscopy = 0;
    JObj *j = (JObj *)s;
    return (j && j->s1) ? j->s1 : "";
}
static void jni_ReleaseStringUTFChars(void *e, void *s, const char *c) { (void)e;(void)s;(void)c; }
static int32_t jni_GetArrayLength(void *e, void *a) { (void)e; JObj *j = (JObj *)a; return j ? j->len : 0; }
static void *jni_NewByteArray(void *e, int32_t len) { (void)e; return mk_barr(NULL, len); }
static int8_t *jni_GetByteArrayElements(void *e, void *a, uint8_t *iscopy) {
    (void)e; if (iscopy) *iscopy = 0;
    JObj *j = (JObj *)a;
    return j ? (int8_t *)j->bytes : NULL;
}
static void jni_ReleaseByteArrayElements(void *e, void *a, int8_t *el, int32_t mode) { (void)e;(void)a;(void)el;(void)mode; }
static void jni_GetByteArrayRegion(void *e, void *a, int32_t start, int32_t len, int8_t *buf) {
    (void)e; JObj *j = (JObj *)a;
    if (!j || !j->bytes || !buf || start < 0 || len <= 0) return;
    if (start + len > j->len) len = j->len - start;
    if (len > 0) memcpy(buf, j->bytes + start, (size_t)len);
}
static void jni_SetByteArrayRegion(void *e, void *a, int32_t start, int32_t len, const int8_t *buf) {
    (void)e; JObj *j = (JObj *)a;
    if (!j || !j->bytes || !buf || start < 0 || len <= 0) return;
    if (start + len > j->len) len = j->len - start;
    if (len > 0) memcpy(j->bytes + start, buf, (size_t)len);
}
static void *jni_GetPrimitiveArrayCritical(void *e, void *a, uint8_t *ic) {
    return jni_GetByteArrayElements(e, a, ic);
}
static void jni_ReleasePrimitiveArrayCritical(void *e, void *a, void *el, int32_t m) { (void)e;(void)a;(void)el;(void)m; }
static int32_t jni_GetJavaVM(void *e, void **vm) { (void)e; if (vm) *vm = &g_java_vm; return 0; }

static int32_t vm_GetEnv(void *vm, void **penv, int32_t ver) { (void)vm;(void)ver; if (penv) *penv = &g_jni_env; return 0; }
static int32_t vm_AttachCurrentThread(void *vm, void **penv, void *a) { (void)vm;(void)a; if (penv) *penv = &g_jni_env; return 0; }
static int32_t vm_DetachCurrentThread(void *vm) { (void)vm; return 0; }
static int32_t vm_DestroyJavaVM(void *vm) { (void)vm; return 0; }

static void init_jni(void) {
    pthread_mutex_init(g_jni_mtx, NULL);
    pthread_mutex_init(g_tx_mtx, NULL);
    for (int i = 0; i < 256; i++) g_jni_table[i] = (void *)jni_unimpl_stub;
    g_jni_table[4]   = (void *)jni_GetVersion;
    g_jni_table[6]   = (void *)jni_FindClass;
    g_jni_table[10]  = (void *)jni_GetSuperclass;
    g_jni_table[11]  = (void *)jni_IsAssignableFrom;
    g_jni_table[13]  = (void *)jni_Throw;
    g_jni_table[14]  = (void *)jni_ThrowNew;
    g_jni_table[15]  = (void *)jni_ExceptionOccurred;
    g_jni_table[16]  = (void *)jni_ExceptionDescribe;
    g_jni_table[17]  = (void *)jni_ExceptionClear;
    g_jni_table[19]  = (void *)jni_PushLocalFrame;
    g_jni_table[20]  = (void *)jni_PopLocalFrame;
    g_jni_table[21]  = (void *)jni_NewGlobalRef;
    g_jni_table[22]  = (void *)jni_DeleteGlobalRef;
    g_jni_table[23]  = (void *)jni_DeleteLocalRef;
    g_jni_table[24]  = (void *)jni_IsSameObject;
    g_jni_table[25]  = (void *)jni_NewLocalRef;
    g_jni_table[26]  = (void *)jni_EnsureLocalCapacity;
    g_jni_table[27]  = (void *)jni_AllocObject;
    g_jni_table[28]  = (void *)jni_NewObject;
    g_jni_table[29]  = (void *)jni_NewObjectV;
    g_jni_table[30]  = (void *)jni_NewObjectA;
    g_jni_table[31]  = (void *)jni_GetObjectClass;
    g_jni_table[32]  = (void *)jni_IsInstanceOf;
    g_jni_table[33]  = (void *)jni_GetMethodID;
    g_jni_table[34]  = (void *)jni_CallObjectMethod;
    g_jni_table[35]  = (void *)jni_CallObjectMethodV;
    g_jni_table[36]  = (void *)jni_CallObjectMethodA;
    g_jni_table[37]  = (void *)jni_CallBooleanMethod;
    g_jni_table[38]  = (void *)jni_CallBooleanMethodV;
    g_jni_table[49]  = (void *)jni_CallIntMethod;
    g_jni_table[50]  = (void *)jni_CallIntMethodV;
    g_jni_table[52]  = (void *)jni_CallLongMethod;
    g_jni_table[53]  = (void *)jni_CallLongMethodV;
    g_jni_table[55]  = (void *)jni_CallFloatMethod;
    g_jni_table[56]  = (void *)jni_CallFloatMethodV;
    g_jni_table[61]  = (void *)jni_CallVoidMethod;
    g_jni_table[62]  = (void *)jni_CallVoidMethodV;
    g_jni_table[63]  = (void *)jni_CallVoidMethodA;
    g_jni_table[94]  = (void *)jni_GetFieldID;
    g_jni_table[113] = (void *)jni_GetStaticMethodID;
    g_jni_table[114] = (void *)jni_CallStaticObjectMethod;
    g_jni_table[115] = (void *)jni_CallStaticObjectMethodV;
    g_jni_table[117] = (void *)jni_CallStaticBooleanMethod;
    g_jni_table[129] = (void *)jni_CallStaticIntMethod;
    g_jni_table[141] = (void *)jni_CallStaticVoidMethod;
    g_jni_table[142] = (void *)jni_CallStaticVoidMethodV;
    g_jni_table[163] = (void *)jni_NewString;
    g_jni_table[164] = (void *)jni_GetStringLength;
    g_jni_table[165] = (void *)jni_GetStringChars;
    g_jni_table[166] = (void *)jni_ReleaseStringChars;
    g_jni_table[167] = (void *)jni_NewStringUTF;
    g_jni_table[168] = (void *)jni_GetStringUTFLength;
    g_jni_table[169] = (void *)jni_GetStringUTFChars;
    g_jni_table[170] = (void *)jni_ReleaseStringUTFChars;
    g_jni_table[171] = (void *)jni_GetArrayLength;
    g_jni_table[176] = (void *)jni_NewByteArray;
    g_jni_table[184] = (void *)jni_GetByteArrayElements;
    g_jni_table[192] = (void *)jni_ReleaseByteArrayElements;
    g_jni_table[200] = (void *)jni_GetByteArrayRegion;
    g_jni_table[208] = (void *)jni_SetByteArrayRegion;
    g_jni_table[219] = (void *)jni_GetJavaVM;
    g_jni_table[221] = (void *)jni_GetStringUTFRegion;
    g_jni_table[222] = (void *)jni_GetPrimitiveArrayCritical;
    g_jni_table[223] = (void *)jni_ReleasePrimitiveArrayCritical;
    g_jni_table[228] = (void *)jni_ExceptionCheck;
    g_jni_env = g_jni_table;

    memset(g_vm_table, 0, sizeof(g_vm_table));
    g_vm_table[3] = (void *)vm_DestroyJavaVM;
    g_vm_table[4] = (void *)vm_AttachCurrentThread;
    g_vm_table[5] = (void *)vm_DetachCurrentThread;
    g_vm_table[6] = (void *)vm_GetEnv;
    g_java_vm = g_vm_table;
}

/* ---- Live vsock:5002 input queue ---- */
typedef struct {
    int32_t kind;
    float x, y;
    int32_t pid;
} InEvt;

#define IN_CAP 256
static InEvt g_in_q[IN_CAP];
static int g_in_head = 0, g_in_tail = 0;
static uint64_t g_in_mtx[8];
static volatile int g_paused = 0;
static int32_t g_ptr_slot[8] = {-1, -1, -1, -1, -1, -1, -1, -1};

/* Remap browser PointerEvent IDs (mouse=1, touch=2+) to Android 0-based slots */
static int32_t map_ptr_id(int32_t kind, int32_t raw_pid) {
    if (kind == 0) {
        for (int i = 0; i < 8; i++) if (g_ptr_slot[i] == raw_pid) return i;
        for (int i = 0; i < 8; i++) if (g_ptr_slot[i] < 0) { g_ptr_slot[i] = raw_pid; return i; }
        return 0;
    }
    for (int i = 0; i < 8; i++) {
        if (g_ptr_slot[i] == raw_pid) {
            if (kind == 1) g_ptr_slot[i] = -1;
            return i;
        }
    }
    return 0;
}

static void *input_thread_fn(void *arg) {
    pin_to_allowed_top(1);
    int fd = (int)(long)arg;
    for (;;) {
        uint8_t hdr[11];
        if (read_exact(fd, hdr, sizeof(hdr)) != 0) break;
        InEvt ev;
        ev.kind = (int32_t)hdr[0];
        memcpy(&ev.x, hdr + 1, 4);
        memcpy(&ev.y, hdr + 5, 4);
        ev.pid = 0;
        uint16_t slen = (uint16_t)(hdr[9] | (hdr[10] << 8));
        if (slen > 0) {
            char tbuf[32];
            uint16_t keep = (slen < sizeof(tbuf) - 1) ? slen : (uint16_t)(sizeof(tbuf) - 1);
            if (read_exact(fd, tbuf, keep) != 0) break;
            tbuf[keep] = 0;
            ev.pid = (int32_t)strtol(tbuf, NULL, 10);
            uint16_t rem = slen - keep;
            while (rem > 0) {
                uint8_t sink[64];
                uint16_t take = rem > sizeof(sink) ? (uint16_t)sizeof(sink) : rem;
                if (read_exact(fd, sink, take) != 0) { rem = 0; break; }
                rem -= take;
            }
        }
        if (ev.kind == 7) { g_paused = 1; continue; }
        if (ev.kind == 8) { g_paused = 0; continue; }
        pthread_mutex_lock(g_in_mtx);
        int next = (g_in_tail + 1) % IN_CAP;
        if (next != g_in_head) { g_in_q[g_in_tail] = ev; g_in_tail = next; }
        pthread_mutex_unlock(g_in_mtx);
    }
    pthread_mutex_lock(g_tx_mtx);
    g_in_fd = -1;
    close(fd);
    pthread_mutex_unlock(g_tx_mtx);
    return NULL;
}

static void start_input(void) {
    int fd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_vm_k svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK;
    svm.svm_cid = VMADDR_CID_HOST;
    svm.svm_port = INPUT_VSOCK_PORT;
    if (connect(fd, &svm, sizeof(svm)) != 0) {
        close(fd);
        return;
    }
    g_in_fd = fd;
    dprintf(2, "[ka3d-input] connected vsock:5002\n");
    pthread_t tid = 0;
    pthread_create(&tid, NULL, input_thread_fn, (void *)(long)fd);
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    double t0 = now_ms();
    pin_to_allowed_top(0);
    {
        const char *se = getenv("UNAPK_SPIN_MS");
        if (se && *se) {
            long sv = strtol(se, NULL, 10);
            if (sv <= 0) g_pace_spin_ns = 0;
            else if (sv > 5) g_pace_spin_ns = 5000000ULL;
            else g_pace_spin_ns = (uint64_t)sv * 1000000ULL;
        }
    }
    init_jni();
    pthread_mutex_init(g_in_mtx, NULL);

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
    mkdirs_p(save_dir);

    start_input();

    void *dpy = eglGetDisplay(NULL);
    int maj = 0, min = 0;
    eglInitialize(dpy, &maj, &min);
    void *cfg = NULL; int ncfg = 0;
    eglChooseConfig(dpy, NULL, &cfg, 1, &ncfg);
    void *surf = eglCreateWindowSurface(dpy, cfg, (void *)0x1111, NULL);
    void *ctx = eglCreateContext(dpy, cfg, NULL, NULL);
    eglMakeCurrent(dpy, surf, surf, ctx);

    /* Allow pre-API-23 legacy .so text relocations on Android 6/7 Bionic linker */
    {
        void (*fn_set_sdk)(uint32_t) = dlsym((void *)-1 /* RTLD_NEXT */, "android_set_application_target_sdk_version");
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

    JObj *renderer = mk_obj(OK_OBJ, "com/rovio/ka3d/MyRenderer", NULL, NULL);
    if (renderer) renderer->is_global = 1;

    dprintf(1, "[ka3d_host] calling nativeInit(%d, %d, %s)...\n", disp_w, disp_h, save_dir);
    uint8_t ok = fn_init(&g_jni_env, renderer, disp_w, disp_h, mk_str(save_dir));
    dprintf(1, "[ka3d_host] nativeInit -> %u\n", (unsigned)ok);
    if (!ok) return 1;
    if (fn_resize) fn_resize(&g_jni_env, renderer, disp_w, disp_h);

    dprintf(1, "[ka3d_host] entering main loop at %.1fms (fps=%d)\n", now_ms() - t0, target_fps);
    input_send_json("{\"t\":\"gstate\",\"frame\":0,\"type\":1,\"ms\":%.1f}", now_ms() - t0);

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
                input_send_json("{\"t\":\"paused\",\"paused\":true}");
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
            input_send_json("{\"t\":\"paused\",\"paused\":false}");
        }

        for (;;) {
            InEvt ev;
            pthread_mutex_lock(g_in_mtx);
            int has = (g_in_head != g_in_tail);
            if (has) { ev = g_in_q[g_in_head]; g_in_head = (g_in_head + 1) % IN_CAP; }
            pthread_mutex_unlock(g_in_mtx);
            if (!has) break;
            if ((ev.kind == 0 || ev.kind == 1 || ev.kind == 2) && fn_input) {
                int32_t slot = map_ptr_id(ev.kind, ev.pid);
                fn_input(&g_jni_env, renderer, ev.kind, ev.x, ev.y, slot);
            } else if (ev.kind == 5 && fn_key) {
                fn_key(&g_jni_env, renderer, 4, 1);
                fn_key(&g_jni_env, renderer, 4, 0);
            }
        }

        uint64_t t_start = fdbg ? now_ns() : 0;
        if (!fn_update(&g_jni_env, renderer)) {
            dprintf(1, "[ka3d_host] nativeUpdate returned false at frame %d\n", frame);
            break;
        }
        uint64_t t_upd = fdbg ? now_ns() : 0;
        eglSwapBuffers(dpy, surf);
        uint64_t t_swap = fdbg ? now_ns() : 0;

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
                        fdbg_over, g_nobjs);
                sum_upd_ns = max_upd_ns = sum_swap_ns = sum_per_ns = 0;
                fdbg_n = fdbg_over = 0;
            }
        }

        if (frame < 5 || (frame % 60 == 0)) {
            uint64_t swaps = 0;
            unapk_egl_stats(&swaps);
            input_send_json("{\"t\":\"stats\",\"frame\":%d,\"swaps\":%llu,\"gtype\":1}", frame, (unsigned long long)swaps);
        }

        if (period_ns > 0) {
            uint64_t cur = now_ns();
            if (next_ns == 0 || cur > next_ns + period_ns * 2) next_ns = cur + period_ns;
            else next_ns += period_ns;
            if (next_ns > cur) sleep_abs_ns(next_ns);
        }
    }
    return 0;
}
