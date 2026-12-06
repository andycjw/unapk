/* Shared host runtime helpers for unapk guest hosts (Bionic ARM64/ARM32 & musl).
 * Define HOST_BIONIC_NOSTDLIB before including when building -nostdlib Bionic binaries
 * (e.g. ka3d_host.c, retro_host.c). Leave undefined for musl/standard-libc shared libs
 * (e.g. libunapk_java.c). */
#ifndef UNAPK_HOST_COMMON_H
#define UNAPK_HOST_COMMON_H

#include <stddef.h>
#include <stdarg.h>

#ifdef HOST_BIONIC_NOSTDLIB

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
typedef unsigned long pthread_t;
typedef uint64_t host_mutex_t[8];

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
extern void _exit(int status) __attribute__((noreturn));

/* libEGL.so */
extern void *eglGetDisplay(void *nat);
extern unsigned int eglInitialize(void *dpy, int *maj, int *min);
extern unsigned int eglChooseConfig(void *dpy, const int *attrib, void **configs, int config_size, int *num_config);
extern void *eglCreateWindowSurface(void *dpy, void *cfg, void *win, const int *attrib);
extern void *eglCreateContext(void *dpy, void *cfg, void *share, const int *attrib);
extern unsigned int eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx);
extern unsigned int eglSwapBuffers(void *dpy, void *surf);
extern void unapk_egl_stats(uint64_t *swaps);

#define CLOCK_MONOTONIC 1
#define TIMER_ABSTIME 1
#define RTLD_NOW 2
#define SOCK_STREAM 1

#define HOST_MTX_INIT(m)   pthread_mutex_init((m), NULL)
#define HOST_MTX_LOCK(m)   pthread_mutex_lock((m))
#define HOST_MTX_UNLOCK(m) pthread_mutex_unlock((m))

/* Dual-architecture Bionic CRT entry point (ARM64 + ARM32 PIE) */
#ifndef HOST_NO_CRT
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
#endif /* HOST_NO_CRT */

static void host_mkdirs_p(const char *path) {
    char tmp[512];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return;
    memcpy(tmp, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') { tmp[i] = 0; mkdir(tmp, 0755); tmp[i] = '/'; }
    }
    mkdir(tmp, 0755);
}

static void host_egl_init(void **out_dpy, void **out_surf, void **out_ctx) {
    void *dpy = eglGetDisplay(NULL);
    int maj = 0, min = 0;
    eglInitialize(dpy, &maj, &min);
    void *cfg = NULL;
    int ncfg = 0;
    eglChooseConfig(dpy, NULL, &cfg, 1, &ncfg);
    void *surf = eglCreateWindowSurface(dpy, cfg, (void *)0x1111, NULL);
    void *ctx = eglCreateContext(dpy, cfg, NULL, NULL);
    eglMakeCurrent(dpy, surf, surf, ctx);
    if (out_dpy) *out_dpy = dpy;
    if (out_surf) *out_surf = surf;
    if (out_ctx) *out_ctx = ctx;
}

#else /* Standard libc (musl / glibc) */

typedef pthread_mutex_t host_mutex_t;
#define HOST_MTX_INIT(m)   pthread_mutex_init(&(m), NULL)
#define HOST_MTX_LOCK(m)   pthread_mutex_lock(&(m))
#define HOST_MTX_UNLOCK(m) pthread_mutex_unlock(&(m))

#endif /* HOST_BIONIC_NOSTDLIB */

extern int sched_getaffinity(int pid, size_t cpusetsize, void *mask);
extern int sched_setaffinity(int pid, size_t cpusetsize, const void *mask);

static uint32_t g_host_allowed_mask[4] = {0, 0, 0, 0};

/* Pin calling thread to the n-th allowed CPU from the top (0 = highest CPU,
 * avoiding CPU 0 which handles kernel/virtio/timer IRQs; 1 = second-highest). */
static inline int host_pin_to_allowed_top(int from_top) {
    uint32_t m[4] = {
        g_host_allowed_mask[0], g_host_allowed_mask[1],
        g_host_allowed_mask[2], g_host_allowed_mask[3]
    };
    if (!(m[0] | m[1] | m[2] | m[3])) {
        if (sched_getaffinity(0, sizeof(m), m) != 0) return -1;
        memcpy(g_host_allowed_mask, m, sizeof(m));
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

#ifdef HOST_BIONIC_NOSTDLIB
extern long sysconf(int name);
extern int getpid(void);
extern char *strstr(const char *h, const char *n);
struct host_bionic_dirent {
    uint64_t d_ino;
    int64_t d_off;
    uint16_t d_reclen;
    uint8_t d_type;
    char d_name[256];
};
extern void *opendir(const char *name);
extern struct host_bionic_dirent *readdir(void *dirp);
extern int closedir(void *dirp);

static unsigned long g_host_wide_mask = 0;
static int g_host_main_cpu = -1;

/* UnityMain-style main threads are pinned to one cpu for JIT-cache locality, but
 * threads spawned afterwards inherit that mask and then contend with the main
 * thread on the same vCPU. Sweep any task still masked to the main cpu back to
 * the process-wide mask. Threads that deliberately self-pin elsewhere don't
 * match, so they're left alone. */
static inline void host_unpin_inherited_maincpu(void) {
    /* no-op when the wide mask is a single cpu (nothing to spread onto) */
    if (g_host_main_cpu < 0 || !(g_host_wide_mask & (g_host_wide_mask - 1))) return;
    void *d = opendir("/proc/self/task");
    if (!d) return;
    int main_tid = getpid();
    struct host_bionic_dirent *de;
    char path[80], buf[4096];
    while ((de = readdir(d))) {
        if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
        long tid = strtol(de->d_name, NULL, 10);
        if (tid == main_tid) continue;
        snprintf(path, sizeof(path), "/proc/self/task/%s/status", de->d_name);
        int fd = open(path, 0);
        if (fd < 0) continue;
        int n = (int)read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n <= 0) continue;
        buf[n] = 0;
        const char *cp = strstr(buf, "Cpus_allowed_list:");
        if (!cp) continue;
        cp += 18;
        while (*cp == ' ' || *cp == '\t') cp++;
        char *end = NULL;
        long cpn = strtol(cp, &end, 10);
        if (end == cp || (*end != '\n' && *end != '\r' && *end != 0)) continue;
        if (cpn != g_host_main_cpu) continue;
        sched_setaffinity((int)tid, sizeof(g_host_wide_mask), &g_host_wide_mask);
        dprintf(2, "[affinity] unpinned tid=%ld (was cpu%d-only)\n", tid, g_host_main_cpu);
    }
    closedir(d);
}

#endif /* HOST_BIONIC_NOSTDLIB (dir-walking extras) */

/* ---- Monotonic clock & sleep ---- */
static inline double host_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static inline uint64_t host_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static inline void host_sleep_abs_ns(uint64_t deadline_ns, uint64_t spin_ns) {
    uint64_t cur = host_now_ns();
    if (cur >= deadline_ns) return;
    if (spin_ns > 0 && deadline_ns - cur > spin_ns) {
        uint64_t wake_ns = deadline_ns - spin_ns;
        struct timespec ts = { (long)(wake_ns / 1000000000ULL), (long)(wake_ns % 1000000000ULL) };
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && host_now_ns() < wake_ns) {}
    } else if (spin_ns == 0) {
        struct timespec ts = { (long)(deadline_ns / 1000000000ULL), (long)(deadline_ns % 1000000000ULL) };
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && host_now_ns() < deadline_ns) {}
        return;
    }
    while (host_now_ns() < deadline_ns) {}
}

/* Drift-free frame pacer: sleeps only when the frame finished ahead of its deadline.
 * Never injects a full-period penalty sleep after a slow frame or warmup spike. */
static inline void host_pace_frame(uint64_t *next_ns, uint64_t period_ns, uint64_t spin_ns) {
    if (period_ns == 0) return;
    uint64_t cur = host_now_ns();
    if (*next_ns == 0) {
        *next_ns = cur;
        return;
    }
    *next_ns += period_ns;
    if (cur >= *next_ns) {
        *next_ns = cur;
    } else {
        host_sleep_abs_ns(*next_ns, spin_ns);
    }
}

/* ---- AF_VSOCK transport helpers ---- */
#define HOST_AF_VSOCK         40
#define HOST_VMADDR_CID_HOST  2
#define HOST_INPUT_VSOCK_PORT 5002
#define HOST_AUDIO_VSOCK_PORT 5003

struct host_sockaddr_vm {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

static int host_read_exact(int fd, void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    size_t off = 0;
    while (off < n) {
        ssize_t r = read(fd, p + off, n - off);
        if (r <= 0) return -1;
        off += (size_t)r;
    }
    return 0;
}

static int host_write_exact(int fd, const void *src, size_t n) {
    const uint8_t *p = (const uint8_t *)src;
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, p + off, n - off);
        if (w <= 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

static int host_vsock_connect(uint32_t port) {
    int fd = socket(HOST_AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct host_sockaddr_vm svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = HOST_AF_VSOCK;
    svm.svm_cid = HOST_VMADDR_CID_HOST;
    svm.svm_port = port;
    if (connect(fd, (const void *)&svm, sizeof(svm)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/* ---- Live vsock:5002 input/control channel ---- */
/* Payload bytes beyond the x/y floats (text commits, key strings, pointer ids)
 * are captured into text[]; HOST_IN_TEXT_CAP is compile-time tunable per host. */
#ifndef HOST_IN_TEXT_CAP
#define HOST_IN_TEXT_CAP 32
#endif
typedef struct {
    int32_t kind;
    float x, y;
    int32_t pid;
    char text[HOST_IN_TEXT_CAP];
} HostInEvt;

#define HOST_IN_CAP 256
static HostInEvt g_host_in_q[HOST_IN_CAP];
static int g_host_in_head = 0, g_host_in_tail = 0;
static host_mutex_t g_host_in_mtx;
static host_mutex_t g_host_tx_mtx;
static volatile int g_host_in_fd = -1;
static int (*g_host_in_oob_cb)(const HostInEvt *ev) = NULL;
static int32_t g_host_ptr_slot[8] = {-1, -1, -1, -1, -1, -1, -1, -1};

/* Remap browser PointerEvent IDs (mouse=1, touch=2+) to Android 0-based slots */
static int32_t host_map_ptr_id(int32_t kind, int32_t raw_pid) {
    if (kind == 0) {
        for (int i = 0; i < 8; i++) if (g_host_ptr_slot[i] == raw_pid) return i;
        for (int i = 0; i < 8; i++) if (g_host_ptr_slot[i] < 0) { g_host_ptr_slot[i] = raw_pid; return i; }
        return 0;
    }
    for (int i = 0; i < 8; i++) {
        if (g_host_ptr_slot[i] == raw_pid) {
            if (kind == 1) g_host_ptr_slot[i] = -1;
            return i;
        }
    }
    return 0;
}

static int host_read_input_evt(int fd, HostInEvt *ev) {
    uint8_t hdr[11];
    if (host_read_exact(fd, hdr, sizeof(hdr)) != 0) return -1;
    ev->kind = (int32_t)hdr[0];
    memcpy(&ev->x, hdr + 1, 4);
    memcpy(&ev->y, hdr + 5, 4);
    ev->pid = 0;
    ev->text[0] = 0;
    uint16_t slen = (uint16_t)(hdr[9] | (hdr[10] << 8));
    if (slen > 0) {
        uint16_t keep = (slen < sizeof(ev->text) - 1) ? slen : (uint16_t)(sizeof(ev->text) - 1);
        if (host_read_exact(fd, ev->text, keep) != 0) return -1;
        ev->text[keep] = 0;
        ev->pid = (int32_t)strtol(ev->text, NULL, 10);
        uint16_t rem = slen - keep;
        while (rem > 0) {
            uint8_t sink[64];
            uint16_t take = rem > sizeof(sink) ? (uint16_t)sizeof(sink) : rem;
            if (host_read_exact(fd, sink, take) != 0) return -1;
            rem -= take;
        }
    }
    return 0;
}

static void *host_input_thread_fn(void *arg) {
    host_pin_to_allowed_top(1);
    int fd = (int)(long)arg;
    for (;;) {
        HostInEvt ev;
        if (host_read_input_evt(fd, &ev) != 0) break;
        if (g_host_in_oob_cb && g_host_in_oob_cb(&ev)) continue;
        HOST_MTX_LOCK(g_host_in_mtx);
        int next = (g_host_in_tail + 1) % HOST_IN_CAP;
        if (next != g_host_in_head) { g_host_in_q[g_host_in_tail] = ev; g_host_in_tail = next; }
        HOST_MTX_UNLOCK(g_host_in_mtx);
    }
    HOST_MTX_LOCK(g_host_tx_mtx);
    g_host_in_fd = -1;
    close(fd);
    HOST_MTX_UNLOCK(g_host_tx_mtx);
    return NULL;
}

static int host_input_start(const char *tag, int (*oob_cb)(const HostInEvt *)) {
    HOST_MTX_INIT(g_host_in_mtx);
    HOST_MTX_INIT(g_host_tx_mtx);
    g_host_in_oob_cb = oob_cb;
    int fd = host_vsock_connect(HOST_INPUT_VSOCK_PORT);
    if (fd < 0) return -1;
    HOST_MTX_LOCK(g_host_tx_mtx);
    g_host_in_fd = fd;
    HOST_MTX_UNLOCK(g_host_tx_mtx);
    dprintf(2, "[%s] connected vsock:%u\n", tag ? tag : "input", HOST_INPUT_VSOCK_PORT);
    pthread_t tid = 0;
    pthread_create(&tid, NULL, host_input_thread_fn, (void *)(long)fd);
    return 0;
}

static int host_input_pop(HostInEvt *out) {
    HOST_MTX_LOCK(g_host_in_mtx);
    int has = (g_host_in_head != g_host_in_tail);
    if (has) {
        *out = g_host_in_q[g_host_in_head];
        g_host_in_head = (g_host_in_head + 1) % HOST_IN_CAP;
    }
    HOST_MTX_UNLOCK(g_host_in_mtx);
    return has;
}

static void host_input_send_line(const char *s, size_t len) {
    if (!s || len == 0 || len >= 4095) return;
    int fd = g_host_in_fd;
    if (fd < 0) return;
    char pkt[4096];
    memcpy(pkt, s, len);
    pkt[len] = '\n';
    HOST_MTX_LOCK(g_host_tx_mtx);
    if (g_host_in_fd >= 0) host_write_exact(g_host_in_fd, pkt, len + 1);
    HOST_MTX_UNLOCK(g_host_tx_mtx);
}

static void host_input_send_json(const char *fmt, ...) {
    int fd = g_host_in_fd;
    if (fd < 0) return;
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n <= 0) { va_end(ap2); return; }
    char *buf = malloc((size_t)n + 2);
    if (!buf) { va_end(ap2); return; }
    vsnprintf(buf, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    HOST_MTX_LOCK(g_host_tx_mtx);
    if (g_host_in_fd >= 0) {
        buf[n] = '\n';
        host_write_exact(fd, buf, (size_t)n + 1);
    }
    HOST_MTX_UNLOCK(g_host_tx_mtx);
    free(buf);
}

/* Escape a string for embedding inside a JSON string literal (no surrounding quotes). */
static inline void json_escape_str(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    size_t o = 0;
    if (!src) { dst[0] = 0; return; }
    for (size_t i = 0; src[i] && o + 2 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') { dst[o++] = '\\'; dst[o++] = (char)c; }
        else if (c == '\n') { dst[o++] = '\\'; dst[o++] = 'n'; }
        else if (c == '\r') { dst[o++] = '\\'; dst[o++] = 'r'; }
        else if (c == '\t') { dst[o++] = '\\'; dst[o++] = 't'; }
        else if (c >= 0x20) { dst[o++] = (char)c; }
    }
    dst[o] = 0;
}

/* ---- Audio vsock:5003 12-byte PCM packet framing ---- */
static inline void host_audio_pack_hdr(uint8_t *dst, uint32_t rate, uint16_t ch, uint16_t bits, uint32_t bytes) {
    memcpy(dst + 0, &rate, 4);
    memcpy(dst + 4, &ch, 2);
    memcpy(dst + 6, &bits, 2);
    memcpy(dst + 8, &bytes, 4);
}

#endif /* UNAPK_HOST_COMMON_H */
