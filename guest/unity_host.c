#include <stdarg.h>
#include <stddef.h>

typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef short int16_t;
typedef unsigned short uint16_t;
typedef int int32_t;
typedef unsigned int uint32_t;
typedef long int64_t;
typedef unsigned long uint64_t;
typedef unsigned long size_t;
typedef unsigned long uintptr_t;
typedef long ssize_t;
typedef long pthread_t;

struct structors_t {
    void (**preinit_array)(void);
    void (**init_array)(void);
    void (**fini_array)(void);
};

struct timespec { long tv_sec; long tv_nsec; };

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
extern char *strstr(const char *h, const char *n);
extern char *getenv(const char *name);
extern long strtol(const char *nptr, char **endptr, int base);
extern int clock_gettime(int clk_id, struct timespec *tp);
extern int clock_nanosleep(int clk_id, int flags, const struct timespec *req, struct timespec *rem);
extern int usleep(unsigned int usec);
extern long sysconf(int name);
extern int sched_setaffinity(int pid, size_t cpusetsize, const void *mask);
extern int sched_getaffinity(int pid, size_t cpusetsize, void *mask);
extern int getpid(void);
extern int mkdir(const char *path, unsigned int mode);
extern int access(const char *path, int mode);
extern int open(const char *path, int flags, ...);
extern ssize_t read(int fd, void *buf, size_t count);
extern ssize_t write(int fd, const void *buf, size_t count);
extern int close(int fd);
extern int rename(const char *oldpath, const char *newpath);
extern void _exit(int status) __attribute__((noreturn));
extern long lseek(int fd, long offset, int whence);
extern int socket(int domain, int type, int protocol);
extern int connect(int fd, const void *addr, uint32_t addrlen);
extern ssize_t send(int fd, const void *buf, size_t len, int flags);
extern ssize_t recv(int fd, void *buf, size_t len, int flags);
extern int strncasecmp(const char *a, const char *b, size_t n);

extern int pthread_mutex_init(void *m, const void *attr);
extern int pthread_mutex_lock(void *m);
extern int pthread_mutex_unlock(void *m);
extern int pthread_cond_init(void *c, const void *attr);
extern int pthread_cond_wait(void *c, void *m);
extern int pthread_cond_signal(void *c);
extern int pthread_create(pthread_t *thr, const void *attr, void *(*fn)(void *), void *arg);
extern pthread_t pthread_self(void);

struct bionic_dirent {
    uint64_t d_ino;
    int64_t d_off;
    uint16_t d_reclen;
    uint8_t d_type;
    char d_name[256];
};
extern void *opendir(const char *name);
extern struct bionic_dirent *readdir(void *dirp);
extern int closedir(void *dirp);

extern void *dlopen(const char *filename, int flag);
extern void *dlsym(void *handle, const char *symbol);
extern char *dlerror(void);

struct dl_phdr_info {
    uint64_t dlpi_addr;
    const char *dlpi_name;
    const void *dlpi_phdr;
    uint16_t dlpi_phnum;
};
extern int dl_iterate_phdr(int (*cb)(struct dl_phdr_info *, size_t, void *), void *data);

extern void unapk_gles_stats(uint64_t *draws, uint64_t *tex, uint64_t *progs);
extern void unapk_gles_flush(void);
extern void unapk_egl_stats(uint64_t *swaps);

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

#define CLOCK_MONOTONIC 1
#define TIMER_ABSTIME 1
#define RTLD_NOW 2

int main(int argc, char **argv, char **envp);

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

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

/* unkernel: a relative nanosleep/usleep costs ~800us/call while
   clock_nanosleep(TIMER_ABSTIME) costs ~1us — use it for all paced waits. */
static void sleep_abs_ms(double deadline_ms) {
    if (deadline_ms <= 0.0) return;
    uint64_t ns = (uint64_t)(deadline_ms * 1000000.0);
    struct timespec ts = { (long)(ns / 1000000000ULL), (long)(ns % 1000000000ULL) };
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && now_ms() < deadline_ms) {}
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

static void mkdirs_p(const char *path) {
    char tmp[512];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return;
    memcpy(tmp, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

/* ==================== Thread-Safe JNI Runtime ==================== */

static uint64_t jni_mtx[8]; /* sizeof(pthread_mutex_t) on aarch64 bionic is 40 */
static void lock(void) { pthread_mutex_lock(jni_mtx); }
static void unlock(void) { pthread_mutex_unlock(jni_mtx); }

enum {
    OBJ_STUB = 1,
    OBJ_STR = 2,
    OBJ_CLS = 3,
    OBJ_ARRAY = 4,
};

typedef struct {
    char *name;
    uint64_t val;
    float fval;
    uint8_t is_float;
    uint8_t is_ref;
} KVPair;

typedef struct {
    int kind;
    int refcnt;
    int pinned;
    char *cls;
    char *tag;
    /* OBJ_STR */
    char *utf8;
    uint16_t *utf16;
    size_t u16_len;
    /* OBJ_ARRAY */
    int elem_sz; /* 1,2,4,8 */
    size_t arr_len;
    uint8_t *arr_data;
    /* OBJ_STUB fields (lazy allocated) */
    KVPair *kv;
    int nkv;
    int kv_cap;
} JObj;

#define MAX_OBJS 524288
#define OBJS_INIT_CAP 8192
static JObj **objs = NULL;
static int objs_cap = 0;
static int *free_objs = NULL;
static int nfree_objs = 0;
static int nobjs = 1; /* 0 = NULL */
static int live_objs = 0;

/* Caller holds lock. Grows objs + free_objs in lockstep (free-slot count can
 * never exceed the object-table high water, so one capacity covers both).
 * Returns 0 at MAX_OBJS or OOM. Safe to retry after a partial failure. */
static int objs_grow_locked(void) {
    if (objs_cap >= MAX_OBJS) return 0;
    int ncap = objs_cap ? objs_cap * 2 : OBJS_INIT_CAP;
    if (ncap > MAX_OBJS) ncap = MAX_OBJS;
    JObj **no = (JObj **)realloc(objs, (size_t)ncap * sizeof(JObj *));
    if (!no) return 0;
    objs = no;
    int *nf = (int *)realloc(free_objs, (size_t)ncap * sizeof(int));
    if (!nf) return 0;
    free_objs = nf;
    objs_cap = ncap;
    return 1;
}

typedef struct {
    char *cls;
    char *name;
    char *sig;
    int is_static;
} JMemberID;

#define MAX_IDS 8192
static JMemberID ids[MAX_IDS];
static int nids = 1;
static void *method_objs[MAX_IDS];

typedef union {
    uint8_t z;
    int8_t b;
    uint16_t c;
    int16_t s;
    int32_t i;
    int64_t j;
    float f;
    double d;
    void *l;
    uint64_t u;
} jvalue;

static JObj *get_obj(void *ref) {
    uintptr_t idx = (uintptr_t)ref;
    if (idx == 0 || idx >= (uintptr_t)nobjs) return NULL;
    return objs[idx];
}

static void pin_obj_locked(void *ref) {
    JObj *o = get_obj(ref);
    if (o) o->pinned = 1;
}

static void ref_inc_locked(void *ref) {
    JObj *o = get_obj(ref);
    if (o && !o->pinned) o->refcnt++;
}

static void ref_dec_locked(void *ref) {
    uintptr_t idx = (uintptr_t)ref;
    if (idx == 0 || idx >= (uintptr_t)nobjs) return;
    JObj *o = objs[idx];
    if (!o || o->pinned) return;
    if (o->refcnt > 1) { o->refcnt--; return; }
    objs[idx] = NULL;
    if (nfree_objs < objs_cap) free_objs[nfree_objs++] = (int)idx;
    if (live_objs > 0) live_objs--;
    if (o->kind == OBJ_ARRAY && o->elem_sz == 8 && o->cls && o->cls[0] == '[' &&
        (o->cls[1] == 'L' || o->cls[1] == '[') && o->arr_data) {
        void **elems = (void **)o->arr_data;
        for (size_t i = 0; i < o->arr_len; i++) {
            if (elems[i]) ref_dec_locked(elems[i]);
        }
    }
    if (o->kv) {
        for (int i = 0; i < o->nkv; i++) {
            if (o->kv[i].is_ref && o->kv[i].val) ref_dec_locked((void *)(uintptr_t)o->kv[i].val);
            if (o->kv[i].name) free(o->kv[i].name);
        }
        free(o->kv);
    }
    if (o->cls) free(o->cls);
    if (o->tag) free(o->tag);
    if (o->utf8) free(o->utf8);
    if (o->utf16) free(o->utf16);
    if (o->arr_data) free(o->arr_data);
    free(o);
}

/* Per-thread JNI local frame stack (guarded by jni_mtx) */
#define MAX_LF_THREADS 64
#define MAX_LF_REFS    2048
#define MAX_LF_DEPTH   64
typedef struct {
    pthread_t tid;
    int used;
    void *refs[MAX_LF_REFS];
    int top;
    int marks[MAX_LF_DEPTH];
    int depth;
} LocalFrameState;
static LocalFrameState lf_states[MAX_LF_THREADS];

static LocalFrameState *lf_get_locked(int create) {
    pthread_t me = pthread_self();
    int free_i = -1;
    for (int i = 0; i < MAX_LF_THREADS; i++) {
        if (lf_states[i].used && lf_states[i].tid == me) return &lf_states[i];
        if (!lf_states[i].used && free_i < 0) free_i = i;
    }
    if (create && free_i >= 0) {
        lf_states[free_i].used = 1;
        lf_states[free_i].tid = me;
        lf_states[free_i].top = 0;
        lf_states[free_i].depth = 0;
        return &lf_states[free_i];
    }
    return NULL;
}

static void lf_track_locked(void *ref) {
    JObj *o = get_obj(ref);
    if (!o || o->pinned) return;
    LocalFrameState *st = lf_get_locked(0);
    if (!st || st->depth <= 0) return;
    if (st->top < MAX_LF_REFS) st->refs[st->top++] = ref;
}

static void lf_untrack_locked(void *ref) {
    if (!ref) return;
    LocalFrameState *st = lf_get_locked(0);
    if (!st || st->depth <= 0) return;
    int mark = st->marks[st->depth - 1];
    for (int i = st->top - 1; i >= mark; i--) {
        if (st->refs[i] == ref) { st->refs[i] = NULL; return; }
    }
}

static void *alloc_obj_locked(int kind, const char *cls, const char *tag) {
    int idx = 0;
    if (nfree_objs > 0) idx = free_objs[--nfree_objs];
    else {
        if (nobjs >= objs_cap && !objs_grow_locked()) return NULL;
        idx = nobjs++;
    }
    JObj *o = (JObj *)calloc(1, sizeof(JObj));
    if (!o) {
        if (nfree_objs < objs_cap) free_objs[nfree_objs++] = idx;
        return NULL;
    }
    o->kind = kind;
    o->refcnt = 1;
    o->pinned = (kind == OBJ_CLS) ? 1 : 0;
    o->cls = strdup(cls ? cls : "java/lang/Object");
    o->tag = tag ? strdup(tag) : NULL;
    objs[idx] = o;
    live_objs++;
    return (void *)(uintptr_t)idx;
}

static KVPair *obj_alloc_kv_locked(JObj *o, const char *k) {
    if (!o) return NULL;
    for (int i = 0; i < o->nkv; i++) {
        if (strcmp(o->kv[i].name, k) == 0) return &o->kv[i];
    }
    if (o->nkv >= 64) return NULL;
    if (o->nkv >= o->kv_cap) {
        int ncap = o->kv_cap ? o->kv_cap * 2 : 4;
        if (ncap > 64) ncap = 64;
        KVPair *nkv = (KVPair *)realloc(o->kv, (size_t)ncap * sizeof(KVPair));
        if (!nkv) return NULL;
        o->kv = nkv;
        o->kv_cap = ncap;
    }
    KVPair *p = &o->kv[o->nkv++];
    p->name = strdup(k);
    p->val = 0;
    p->fval = 0.0f;
    p->is_float = 0;
    p->is_ref = 0;
    return p;
}

static void obj_set_u64_locked(JObj *o, const char *k, uint64_t v) {
    KVPair *p = obj_alloc_kv_locked(o, k);
    if (!p) return;
    if (p->is_ref && p->val) ref_dec_locked((void *)(uintptr_t)p->val);
    p->val = v;
    p->is_float = 0;
    p->is_ref = 0;
}

static void obj_set_ref_locked(JObj *o, const char *k, void *ref) {
    KVPair *p = obj_alloc_kv_locked(o, k);
    if (!p) return;
    ref_inc_locked(ref);
    if (p->is_ref && p->val) ref_dec_locked((void *)(uintptr_t)p->val);
    p->val = (uint64_t)(uintptr_t)ref;
    p->is_float = 0;
    p->is_ref = 1;
}

static void obj_take_ref_locked(JObj *o, const char *k, void *ref) {
    KVPair *p = obj_alloc_kv_locked(o, k);
    if (!p) { ref_dec_locked(ref); return; }
    if (p->is_ref && p->val) ref_dec_locked((void *)(uintptr_t)p->val);
    p->val = (uint64_t)(uintptr_t)ref;
    p->is_float = 0;
    p->is_ref = 1;
}

static void obj_set_f32_locked(JObj *o, const char *k, float f) {
    KVPair *p = obj_alloc_kv_locked(o, k);
    if (!p) return;
    if (p->is_ref && p->val) ref_dec_locked((void *)(uintptr_t)p->val);
    p->fval = f;
    p->is_float = 1;
    p->is_ref = 0;
}

static KVPair *obj_find_kv_locked(JObj *o, const char *k) {
    if (!o || !o->kv) return NULL;
    for (int i = 0; i < o->nkv; i++) {
        if (strcmp(o->kv[i].name, k) == 0) return &o->kv[i];
    }
    return NULL;
}

static void *mk_str_utf8_locked(const char *s) {
    if (!s) s = "";
    void *ref = alloc_obj_locked(OBJ_STR, "java/lang/String", NULL);
    JObj *o = get_obj(ref);
    if (!o) return NULL;
    o->utf8 = strdup(s);
    return ref;
}

static void *mk_str_utf16_locked(const uint16_t *u, size_t len) {
    void *ref = alloc_obj_locked(OBJ_STR, "java/lang/String", NULL);
    JObj *o = get_obj(ref);
    if (!o) return NULL;
    o->u16_len = len;
    o->utf16 = (uint16_t *)calloc(len + 1, sizeof(uint16_t));
    o->utf8 = (char *)calloc(len + 1, 1);
    for (size_t i = 0; i < len; i++) {
        o->utf16[i] = u ? u[i] : 0;
        o->utf8[i] = (char)(o->utf16[i] < 128 ? o->utf16[i] : '?');
    }
    return ref;
}

/* Materialize the UTF-16 view of a utf8-created string on first use.
 * u16_len is only valid once utf16 exists (both stay 0/NULL before). */
static void ensure_utf16_locked(JObj *o) {
    if (!o || o->kind != OBJ_STR || o->utf16) return;
    size_t len = o->utf8 ? strlen(o->utf8) : 0;
    o->utf16 = (uint16_t *)calloc(len + 1, sizeof(uint16_t));
    if (!o->utf16) return;
    for (size_t i = 0; i < len; i++) o->utf16[i] = (uint8_t)o->utf8[i];
    o->u16_len = len;
}

static void *mk_array_locked(const char *cls, int elem_sz, size_t len) {
    void *ref = alloc_obj_locked(OBJ_ARRAY, cls, NULL);
    JObj *o = get_obj(ref);
    if (!o) return NULL;
    o->elem_sz = elem_sz;
    o->arr_len = len;
    o->arr_data = (uint8_t *)calloc(len ? len : 1, (size_t)elem_sz);
    return ref;
}

static void *intern_cls_locked(const char *name) {
    const char *n = name ? name : "java/lang/Object";
    for (int i = 1; i < nobjs; i++) {
        if (objs[i] && objs[i]->kind == OBJ_CLS && strcmp(objs[i]->cls, n) == 0)
            return (void *)(uintptr_t)i;
    }
    return alloc_obj_locked(OBJ_CLS, n, n);
}

static void *intern_id_locked(const char *cls, const char *name, const char *sig, int is_static) {
    for (int i = 1; i < nids; i++) {
        if (ids[i].is_static == is_static &&
            strcmp(ids[i].cls, cls) == 0 &&
            strcmp(ids[i].name, name) == 0 &&
            strcmp(ids[i].sig, sig) == 0)
            return (void *)(uintptr_t)i;
    }
    if (nids >= MAX_IDS) return (void *)1;
    int idx = nids++;
    ids[idx].cls = strdup(cls);
    ids[idx].name = strdup(name);
    ids[idx].sig = strdup(sig);
    ids[idx].is_static = is_static;
    return (void *)(uintptr_t)idx;
}

static char *miss_seen[256];
static int nmiss = 0;
static void log_miss_locked(const char *tag, const char *cls, const char *name, const char *sig) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s:%s.%s%s", tag, cls ? cls : "?", name ? name : "?", sig ? sig : "");
    for (int i = 0; i < nmiss; i++) {
        if (strcmp(miss_seen[i], buf) == 0) return;
    }
    if (nmiss < 256) miss_seen[nmiss++] = strdup(buf);
    dprintf(2, "[jni-miss] %s\n", buf);
}

/* SharedPreferences KV store (dynamically grown; type: 0=string/S, 1=int/I, 2=bool/B) */
typedef struct { char *k; char *v; int iv; int type; } Pref;
static Pref *prefs = NULL;
static int nprefs = 0, prefs_cap = 0;

/* Track UnityPlayer registered natives */
typedef struct { const char *name; const char *sig; void *fnPtr; } JNINativeMethod;
static void (*fn_initJni)(void *, void *, void *) = NULL;
static void (*fn_nativeRecreateGfxState)(void *, void *, int, void *) = NULL;
static int (*fn_nativeRender)(void *, void *) = NULL;
static void (*fn_nativeResume)(void *, void *) = NULL;
static void (*fn_nativeFocusChanged)(void *, void *, int) = NULL;
static int (*fn_nativeInjectEvent)(void *, void *, void *) = NULL;
static void (*fn_nativeDone)(void *, void *) = NULL;
static void (*fn_nativePause)(void *, void *) = NULL;
static void (*fn_nativeInitWebRequest)(void *, void *, void *) = NULL;
static void (*fn_nativeSetInputString)(void *, void *, void *) = NULL;
static void (*fn_nativeSoftInputClosed)(void *, void *) = NULL;
static void (*fn_nativeSoftInputCanceled)(void *, void *) = NULL;
static void (*fn_nativeSoftInputLostFocus)(void *, void *) = NULL;
static void (*fn_nativeUnitySendMessage)(void *, void *, void *, void *, void *) = NULL;
static void *g_jni_env; /* full definition below (jni_slots) */

static void json_escape_str(const char *src, char *dst, size_t cap) {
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

/* Live browser input/control channel over AF_VSOCK (CID=2, port=5002) */
#define AF_VSOCK 40
#define SOCK_STREAM 1
#define VMADDR_CID_HOST 2
#define INPUT_VSOCK_PORT 5002

struct sockaddr_vm_tb {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

typedef struct {
    uint8_t kind; /* 0=DOWN, 1=UP, 2=MOVE, 3=TEXT_COMMIT, 4=TEXT_CANCEL, 5=KEY_BACK, 6=DUMP, 10=WV_EVENT */
    float x;
    float y;
    char text[1024];
} LiveInputEvt;

#define LIVE_IN_CAP 256
static LiveInputEvt g_in_q[LIVE_IN_CAP];
static int g_in_head = 0, g_in_tail = 0;
static uint64_t g_in_mtx[8];
static volatile int g_in_fd = -1;
static uint64_t g_in_tx_mtx[8];

static void input_send_json(const char *fmt, ...) {
    int fd = g_in_fd;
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
    buf[n++] = '\n';
    pthread_mutex_lock(g_in_tx_mtx);
    size_t off = 0;
    while (off < (size_t)n) {
        ssize_t w = write(fd, buf + off, (size_t)n - off);
        if (w <= 0) break;
        off += (size_t)w;
    }
    pthread_mutex_unlock(g_in_tx_mtx);
    free(buf);
}

/* ---- UniWebView (com.onevcat.uniwebview) backed by a DOM iframe ---- */
#define WV_MAX 8
typedef struct {
    int used;
    char name[128];
    char url[1024];
    char ua[256];
    int x, y, w, h;
    float alpha;
    int shown;
} WvState;
static WvState g_wv[WV_MAX];
static char g_wv_cookie[1024];

static const char *wv_str_arg(void *ref) {
    JObj *o = get_obj(ref);
    return (o && o->kind == OBJ_STR && o->utf8) ? o->utf8 : "";
}

static WvState *wv_find(const char *name) {
    for (int i = 0; i < WV_MAX; i++)
        if (g_wv[i].used && strcmp(g_wv[i].name, name) == 0) return &g_wv[i];
    return NULL;
}
static WvState *wv_new(const char *name) {
    WvState *w = wv_find(name);
    if (w) return w;
    for (int i = 0; i < WV_MAX; i++) {
        if (!g_wv[i].used) {
            memset(&g_wv[i], 0, sizeof(g_wv[i]));
            g_wv[i].used = 1;
            g_wv[i].alpha = 1.0f;
            snprintf(g_wv[i].name, sizeof(g_wv[i].name), "%s", name);
            return &g_wv[i];
        }
    }
    return NULL;
}

/* Queued guest-side events (fired from inside dispatch_method_locked, which
 * already holds jni_mtx — UnitySendMessage must run outside it). The queue
 * holds ready-made OnJavaMessage args: "<name>@<method>@<param>". */
#define WV_EV_CAP 32
static char wv_ev_q[WV_EV_CAP][1024];
static int wv_ev_head = 0, wv_ev_tail = 0;
static void wv_event_locked(const char *name, const char *method, const char *param) {
    int next = (wv_ev_tail + 1) % WV_EV_CAP;
    if (next == wv_ev_head) return;
    snprintf(wv_ev_q[wv_ev_tail], sizeof(wv_ev_q[0]), "%s@%s@%s",
             name ? name : "", method ? method : "", param ? param : "");
    wv_ev_q[wv_ev_tail][sizeof(wv_ev_q[0]) - 1] = 0;
    wv_ev_tail = next;
}

/* Deliver one "<name>@<method>@<param>" message to
 * UniWebViewAndroidStaticListener.OnJavaMessage. Call WITHOUT holding jni_mtx. */
static void wv_deliver(const char *msg) {
    if (!fn_nativeUnitySendMessage || !msg || !msg[0]) return;
    size_t blen = strlen(msg);
    lock();
    void *up_cls = intern_cls_locked("com/unity3d/player/UnityPlayer");
    void *js_obj = mk_str_utf8_locked("UniWebViewAndroidStaticListener");
    void *js_mth = mk_str_utf8_locked("OnJavaMessage");
    void *jb_msg = mk_array_locked("[B", 1, blen);
    if (jb_msg && blen > 0) memcpy(get_obj(jb_msg)->arr_data, msg, blen);
    unlock();
    fn_nativeUnitySendMessage(&g_jni_env, up_cls, js_obj, js_mth, jb_msg);
    lock();
    ref_dec_locked(js_obj);
    ref_dec_locked(js_mth);
    ref_dec_locked(jb_msg);
    unlock();
}

static void wv_op_frame(WvState *w, const char *op) {
    char en[160];
    json_escape_str(w->name, en, sizeof(en));
    input_send_json("{\"t\":\"wv\",\"op\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}",
                    op, en, w->x, w->y, w->w, w->h);
}
static void wv_op_name(WvState *w, const char *op) {
    char en[160];
    json_escape_str(w->name, en, sizeof(en));
    input_send_json("{\"t\":\"wv\",\"op\":\"%s\",\"name\":\"%s\"}", op, en);
}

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

static void *input_thread_fn(void *arg) {
    (void)arg;
    int fd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) {
        dprintf(2, "[input-vsock] socket failed\n");
        return NULL;
    }
    struct sockaddr_vm_tb svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK;
    svm.svm_cid = VMADDR_CID_HOST;
    svm.svm_port = INPUT_VSOCK_PORT;
    if (connect(fd, &svm, (uint32_t)sizeof(svm)) != 0) {
        dprintf(2, "[input-vsock] connect(cid=2,port=%u) failed\n", INPUT_VSOCK_PORT);
        close(fd);
        return NULL;
    }
    g_in_fd = fd;
    dprintf(2, "[input-vsock] connected fd=%d -> cid=2 port=%u\n", fd, INPUT_VSOCK_PORT);
    for (;;) {
        uint8_t hdr[11];
        if (read_exact(fd, hdr, sizeof(hdr)) != 0) break;
        LiveInputEvt ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = hdr[0];
        memcpy(&ev.x, hdr + 1, 4);
        memcpy(&ev.y, hdr + 5, 4);
        uint16_t slen = (uint16_t)(hdr[9] | (hdr[10] << 8));
        if (slen > 0) {
            uint16_t keep = (slen < sizeof(ev.text) - 1) ? slen : (uint16_t)(sizeof(ev.text) - 1);
            if (read_exact(fd, ev.text, keep) != 0) break;
            ev.text[keep] = 0;
            uint16_t rem = slen - keep;
            while (rem > 0) {
                uint8_t sink[64];
                uint16_t take = rem > sizeof(sink) ? (uint16_t)sizeof(sink) : rem;
                if (read_exact(fd, sink, take) != 0) { rem = 0; break; }
                rem -= take;
            }
        }
        pthread_mutex_lock(g_in_mtx);
        int next = (g_in_tail + 1) % LIVE_IN_CAP;
        if (next != g_in_head) {
            g_in_q[g_in_tail] = ev;
            g_in_tail = next;
        }
        pthread_mutex_unlock(g_in_mtx);
    }
    g_in_fd = -1;
    close(fd);
    dprintf(2, "[input-vsock] disconnected\n");
    return NULL;
}

static int prefs_find_locked(const char *k) {
    for (int i = 0; i < nprefs; i++) {
        if (prefs[i].k && strcmp(prefs[i].k, k) == 0) return i;
    }
    return -1;
}

static Pref *prefs_slot_locked(const char *k) {
    int idx = prefs_find_locked(k);
    if (idx >= 0) return &prefs[idx];
    if (nprefs >= prefs_cap) {
        int ncap = prefs_cap ? prefs_cap * 2 : 64;
        Pref *np = realloc(prefs, (size_t)ncap * sizeof(Pref));
        if (!np) return NULL;
        prefs = np;
        prefs_cap = ncap;
    }
    Pref *p = &prefs[nprefs++];
    p->k = strdup(k);
    p->v = NULL;
    p->iv = 0;
    p->type = 0;
    return p;
}

static void prefs_set_str_locked(const char *k, const char *v) {
    if (!k) return;
    Pref *p = prefs_slot_locked(k);
    if (!p || !p->k) return;
    free(p->v);
    p->v = strdup(v ? v : "");
    p->iv = 0;
    p->type = 0;
}

static void prefs_set_int_locked(const char *k, int iv) {
    if (!k) return;
    Pref *p = prefs_slot_locked(k);
    if (!p || !p->k) return;
    free(p->v);
    p->v = NULL;
    p->iv = iv;
    p->type = 1;
}

static void prefs_set_bool_locked(const char *k, int bv) {
    if (!k) return;
    Pref *p = prefs_slot_locked(k);
    if (!p || !p->k) return;
    free(p->v);
    p->v = NULL;
    p->iv = !!bv;
    p->type = 2;
}

static void prefs_remove_locked(const char *k) {
    if (!k) return;
    int idx = prefs_find_locked(k);
    if (idx < 0) return;
    free(prefs[idx].k);
    free(prefs[idx].v);
    prefs[idx] = prefs[--nprefs];
    prefs[nprefs].k = NULL;
    prefs[nprefs].v = NULL;
}

static void prefs_clear_locked(void) {
    for (int i = 0; i < nprefs; i++) {
        free(prefs[i].k);
        free(prefs[i].v);
        prefs[i].k = NULL;
        prefs[i].v = NULL;
    }
    nprefs = 0;
}

static void write_all_fd(int fd, const char *buf, size_t n) {
    while (n > 0) {
        ssize_t w = write(fd, buf, n);
        if (w <= 0) break;
        buf += w;
        n -= (size_t)w;
    }
}

static void save_prefs_locked(void) {
    char tmp[264];
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_prefs_path);
    int fd = open(tmp, 0x241 /* O_WRONLY|O_CREAT|O_TRUNC */, 0644);
    if (fd < 0) return;
    for (int i = 0; i < nprefs; i++) {
        if (!prefs[i].k) continue;
        char numbuf[24];
        const char *val;
        char type;
        if (prefs[i].type == 1) {
            type = 'I';
            snprintf(numbuf, sizeof(numbuf), "%d", prefs[i].iv);
            val = numbuf;
        } else if (prefs[i].type == 2) {
            type = 'B';
            numbuf[0] = prefs[i].iv ? '1' : '0';
            numbuf[1] = 0;
            val = numbuf;
        } else {
            type = 'S';
            val = prefs[i].v ? prefs[i].v : "";
        }
        write_all_fd(fd, &type, 1);
        write_all_fd(fd, "\t", 1);
        write_all_fd(fd, prefs[i].k, strlen(prefs[i].k));
        write_all_fd(fd, "\t", 1);
        write_all_fd(fd, val, strlen(val));
        write_all_fd(fd, "\n", 1);
    }
    close(fd);
    rename(tmp, g_prefs_path);
}
static void load_prefs_locked(void) {
    const char *used = g_prefs_path;
    int fd = open(g_prefs_path, 0 /* O_RDONLY */);
    if (fd < 0) {
        used = g_prefs_legacy_path;
        fd = open(g_prefs_legacy_path, 0 /* O_RDONLY */);
    }
    if (fd < 0) return;
    long sz = lseek(fd, 0, 2 /* SEEK_END */);
    lseek(fd, 0, 0 /* SEEK_SET */);
    if (sz <= 0) { close(fd); return; }
    if (sz > 16 * 1024 * 1024) sz = 16 * 1024 * 1024;
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { close(fd); return; }
    size_t got = 0;
    while (got < (size_t)sz) {
        ssize_t r = read(fd, buf + got, (size_t)sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got == 0) { free(buf); return; }
    buf[got] = 0;
    char *p = buf;
    while (*p) {
        char *nl = p;
        while (*nl && *nl != '\n') nl++;
        if (*nl) *nl++ = 0;
        if ((p[0] == 'I' || p[0] == 'S' || p[0] == 'B') && p[1] == '\t') {
            char *k = p + 2;
            char *v = k;
            while (*v && *v != '\t') v++;
            if (*v == '\t') {
                *v++ = 0;
                if (p[0] == 'I') prefs_set_int_locked(k, (int)strtol(v, NULL, 10));
                else if (p[0] == 'B') prefs_set_bool_locked(k, (int)strtol(v, NULL, 10));
                else prefs_set_str_locked(k, v);
            }
        }
        p = nl;
    }
    free(buf);
    dprintf(2, "[prefs] loaded %d entries from %s\n", nprefs, used);
}
static void *(*fn_jniBridgeInvoke)(void *, void *, int64_t, void *, void *, void *) = NULL;
static void (*fn_jniBridgeDelete)(void *, void *, int64_t) = NULL;
static void *g_jnibridge_cls = NULL;
static void *g_uwr_cls = NULL;
static void (*fn_uwrHeaderCb)(void *, void *, int64_t, void *, void *) = NULL;
static int32_t (*fn_uwrUploadCb)(void *, void *, int64_t, void *) = NULL;
static void (*fn_uwrContentLenCb)(void *, void *, int64_t, int32_t) = NULL;
static uint8_t (*fn_uwrDownloadCb)(void *, void *, int64_t, void *, int32_t) = NULL;
static void (*fn_uwrRespCodeCb)(void *, void *, int64_t, int32_t) = NULL;
static void (*fn_uwrErrorCb)(void *, void *, int64_t, int32_t, void *) = NULL;

static void *jni_slots[300];
static void *vm_slots[16];
static void *g_jni_env = jni_slots;
static void *g_java_vm = vm_slots;

static void *g_unity_player = NULL;
static void *g_activity = NULL;
static void *g_surface = NULL;

/* Async HandlerThread / Looper / Choreographer delivery queue */
enum {
    LOOP_MSG = 1,
    LOOP_RUN = 2,
    LOOP_VSYNC = 3,
};
typedef struct {
    int kind;
    void *obj;
} LoopItem;
#define LOOP_CAP 256
static LoopItem loop_q[LOOP_CAP];
static int loop_head = 0, loop_tail = 0;
static uint64_t loop_mtx[8];
static uint64_t loop_cond[8];
static void *g_looper_obj = NULL;
static void *g_looper_thread = NULL;
static void *g_choreo_obj = NULL;

static void looper_enqueue(int kind, void *obj) {
    if (!obj) return;
    ref_inc_locked(obj);
    pthread_mutex_lock(loop_mtx);
    int next = (loop_tail + 1) % LOOP_CAP;
    if (next != loop_head) {
        loop_q[loop_tail].kind = kind;
        loop_q[loop_tail].obj = obj;
        loop_tail = next;
        pthread_cond_signal(loop_cond);
        pthread_mutex_unlock(loop_mtx);
    } else {
        pthread_mutex_unlock(loop_mtx);
        ref_dec_locked(obj);
    }
}

static int jni_zero(void) { return 0; }
static int vm_DestroyJavaVM(void *vm) { (void)vm; return 0; }
static int vm_AttachCurrentThread(void *vm, void **penv, void *args) {
    (void)vm; (void)args;
    if (penv) *penv = &g_jni_env;
    return 0;
}
static int vm_DetachCurrentThread(void *vm) { (void)vm; return 0; }
static int vm_GetEnv(void *vm, void **penv, int ver) {
    (void)vm; (void)ver;
    if (penv) *penv = &g_jni_env;
    return 0;
}

static int jni_GetVersion(void *env) { (void)env; return 0x10006; }

static void *jni_FindClass(void *env, const char *name) {
    (void)env;
    if (name && (strstr(name, "WebRequest") || strstr(name, "WWW") || strstr(name, "Http") || strstr(name, "URL"))) {
        dprintf(2, "[FindClass] %s\n", name);
    }
    lock();
    void *r = intern_cls_locked(name);
    unlock();
    return r;
}

static void *jni_NewGlobalRef(void *env, void *obj) {
    (void)env; lock(); ref_inc_locked(obj); unlock(); return obj;
}
static void jni_DeleteGlobalRef(void *env, void *obj) {
    (void)env; lock(); ref_dec_locked(obj); unlock();
}
static void jni_DeleteLocalRef(void *env, void *obj) {
    (void)env; lock(); lf_untrack_locked(obj); ref_dec_locked(obj); unlock();
}
static void *jni_NewLocalRef(void *env, void *obj) {
    (void)env; lock(); ref_inc_locked(obj); lf_track_locked(obj); unlock(); return obj;
}
static void *jni_NewWeakGlobalRef(void *env, void *obj) {
    (void)env; lock(); ref_inc_locked(obj); unlock(); return obj;
}
static void jni_DeleteWeakGlobalRef(void *env, void *obj) {
    (void)env; lock(); ref_dec_locked(obj); unlock();
}
static int jni_EnsureLocalCapacity(void *env, int cap) { (void)env; (void)cap; return 0; }
static int jni_PushLocalFrame(void *env, int cap) {
    (void)env; (void)cap;
    lock();
    LocalFrameState *st = lf_get_locked(1);
    if (st && st->depth < MAX_LF_DEPTH) st->marks[st->depth++] = st->top;
    unlock();
    return 0;
}
static void *jni_PopLocalFrame(void *env, void *res) {
    (void)env;
    lock();
    LocalFrameState *st = lf_get_locked(0);
    if (st && st->depth > 0) {
        if (res) ref_inc_locked(res);
        int mark = st->marks[--st->depth];
        while (st->top > mark) {
            void *r = st->refs[--st->top];
            if (r) ref_dec_locked(r);
        }
        if (res && st->depth > 0) lf_track_locked(res);
    }
    unlock();
    return res;
}
static unsigned char jni_IsSameObject(void *env, void *a, void *b) {
    (void)env;
    if (a == b) return 1;
    if (!a || !b) return 0;
    lock();
    JObj *oa = get_obj(a), *ob = get_obj(b);
    unsigned char eq = (oa && ob && oa->kind == OBJ_CLS && ob->kind == OBJ_CLS &&
                        oa->cls && ob->cls && strcmp(oa->cls, ob->cls) == 0) ? 1 : 0;
    unlock();
    return eq;
}

static JMemberID *get_id(void *mid);
static void *mk_method_obj_locked(const char *decl, const char *mname, const char *sig) {
    void *mid = intern_id_locked(decl ? decl : "java/lang/Object", mname ? mname : "", sig ? sig : "()V", 0);
    uintptr_t idx = (uintptr_t)mid;
    if (idx < MAX_IDS && method_objs[idx]) return method_objs[idx];
    void *mo = alloc_obj_locked(OBJ_STUB, "java/lang/reflect/Method", mname);
    pin_obj_locked(mo);
    JObj *o = get_obj(mo);
    obj_set_u64_locked(o, "mid", (uint64_t)idx);
    obj_set_ref_locked(o, "decl", intern_cls_locked(decl));
    obj_take_ref_locked(o, "name", mk_str_utf8_locked(mname));
    void *pt[16];
    int np = 0;
    if (sig && sig[0] == '(') {
        const char *p = sig + 1;
        while (*p && *p != ')' && np < 16) {
            if (*p == 'L') {
                p++;
                const char *semi = strstr(p, ";");
                size_t len = semi ? (size_t)(semi - p) : strlen(p);
                char tmp[256];
                if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
                memcpy(tmp, p, len); tmp[len] = 0;
                pt[np++] = intern_cls_locked(tmp);
                p = semi ? semi + 1 : p + len;
            } else if (*p == '[') {
                const char *s0 = p;
                while (*p == '[') p++;
                if (*p == 'L') { const char *semi = strstr(p, ";"); p = semi ? semi + 1 : p + strlen(p); }
                else if (*p) p++;
                size_t len = (size_t)(p - s0);
                char tmp[256];
                if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
                memcpy(tmp, s0, len); tmp[len] = 0;
                pt[np++] = intern_cls_locked(tmp);
            } else {
                const char *prim = "java/lang/Object";
                if (*p == 'I') prim = "int";
                else if (*p == 'J') prim = "long";
                else if (*p == 'Z') prim = "boolean";
                else if (*p == 'F') prim = "float";
                else if (*p == 'D') prim = "double";
                else if (*p == 'B') prim = "byte";
                else if (*p == 'S') prim = "short";
                else if (*p == 'C') prim = "char";
                pt[np++] = intern_cls_locked(prim);
                p++;
            }
        }
    }
    void *pta = mk_array_locked("[Ljava/lang/Class;", 8, (size_t)np);
    pin_obj_locked(pta);
    JObj *ao = get_obj(pta);
    for (int i = 0; i < np; i++) ((void **)ao->arr_data)[i] = pt[i];
    obj_take_ref_locked(o, "paramTypes", pta);
    const char *rp = sig ? strstr(sig, ")") : NULL;
    const char *rcls = "void";
    if (rp && rp[1]) {
        if (rp[1] == 'Z') rcls = "boolean";
        else if (rp[1] == 'I') rcls = "int";
        else if (rp[1] == 'J') rcls = "long";
        else if (rp[1] == 'L') {
            static char rbuf[256];
            const char *semi = strstr(rp + 2, ";");
            size_t len = semi ? (size_t)(semi - (rp + 2)) : strlen(rp + 2);
            if (len >= sizeof(rbuf)) len = sizeof(rbuf) - 1;
            memcpy(rbuf, rp + 2, len); rbuf[len] = 0;
            rcls = rbuf;
        }
    }
    obj_set_u64_locked(o, "ret", (uint64_t)(uintptr_t)intern_cls_locked(rcls));
    if (idx < MAX_IDS) method_objs[idx] = mo;
    return mo;
}

static void *jni_FromReflectedMethod(void *env, void *method) {
    (void)env;
    lock();
    JObj *o = get_obj(method);
    KVPair *k = obj_find_kv_locked(o, "mid");
    void *r = k ? (void *)(uintptr_t)k->val : NULL;
    unlock();
    return r;
}

static void *jni_FromReflectedField(void *env, void *field) {
    (void)env;
    lock();
    JObj *o = get_obj(field);
    KVPair *k = obj_find_kv_locked(o, "fid");
    void *r = k ? (void *)(uintptr_t)k->val : NULL;
    unlock();
    return r;
}

static void *mk_field_obj_locked(const char *decl, const char *fname, const char *sig, int is_static) {
    void *fid = intern_id_locked(decl ? decl : "java/lang/Object", fname ? fname : "", sig ? sig : "Ljava/lang/Object;", is_static);
    void *fo = alloc_obj_locked(OBJ_STUB, "java/lang/reflect/Field", fname);
    pin_obj_locked(fo);
    JObj *o = get_obj(fo);
    obj_set_u64_locked(o, "fid", (uint64_t)(uintptr_t)fid);
    obj_set_u64_locked(o, "decl", (uint64_t)(uintptr_t)intern_cls_locked(decl));
    obj_set_u64_locked(o, "name", (uint64_t)(uintptr_t)mk_str_utf8_locked(fname));
    return fo;
}

static void *jni_ToReflectedMethod(void *env, void *cls, void *mid, unsigned char isStatic) {
    (void)env; (void)cls; (void)isStatic;
    lock();
    JMemberID *m = get_id(mid);
    void *r = m ? mk_method_obj_locked(m->cls, m->name, m->sig) : NULL;
    unlock();
    return r;
}

static void *jni_ToReflectedField(void *env, void *cls, void *fid, unsigned char isStatic) {
    (void)env; (void)cls;
    lock();
    JMemberID *f = get_id(fid);
    void *r = f ? mk_field_obj_locked(f->cls, f->name, f->sig, isStatic) : NULL;
    unlock();
    return r;
}

static void *jni_GetObjectClass(void *env, void *obj) {
    (void)env;
    lock();
    JObj *o = get_obj(obj);
    void *r = intern_cls_locked(o ? o->cls : "java/lang/Object");
    unlock();
    return r;
}

static unsigned char jni_IsInstanceOf(void *env, void *obj, void *cls) {
    (void)env;
    if (!obj) return 1;
    lock();
    JObj *o = get_obj(obj);
    JObj *c = get_obj(cls);
    unsigned char ok = 0;
    if (o && c) {
        if (strcmp(o->cls, c->cls) == 0 || strcmp(c->cls, "java/lang/Object") == 0) ok = 1;
        else if (strstr(o->cls, "Activity") && (strstr(c->cls, "Context") || strstr(c->cls, "Activity"))) ok = 1;
        else if ((strcmp(o->cls, "android/view/MotionEvent") == 0 || strcmp(o->cls, "android/view/KeyEvent") == 0) &&
                 strcmp(c->cls, "android/view/InputEvent") == 0) ok = 1;
        else if (strcmp(o->cls, "android/os/HandlerThread") == 0 && strcmp(c->cls, "java/lang/Thread") == 0) ok = 1;
        else if ((strcmp(o->cls, "java/lang/Long") == 0 || strcmp(o->cls, "java/lang/Integer") == 0 ||
                  strcmp(o->cls, "java/lang/Float") == 0 || strcmp(o->cls, "java/lang/Double") == 0) &&
                 strcmp(c->cls, "java/lang/Number") == 0) ok = 1;
    }
    unlock();
    return ok;
}

static void *jni_GetSuperclass(void *env, void *cls) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    const char *sup = "java/lang/Object";
    if (c && c->cls) {
        if (strcmp(c->cls, "android/view/MotionEvent") == 0 || strcmp(c->cls, "android/view/KeyEvent") == 0)
            sup = "android/view/InputEvent";
        else if (strcmp(c->cls, "com/unity3d/player/UnityPlayerActivity") == 0)
            sup = "android/app/Activity";
        else if (strcmp(c->cls, "android/os/HandlerThread") == 0)
            sup = "java/lang/Thread";
    }
    void *r = intern_cls_locked(sup);
    unlock();
    return r;
}

static unsigned char jni_IsAssignableFrom(void *env, void *c1, void *c2) {
    (void)env; (void)c1; (void)c2;
    return 1;
}

static void *jni_AllocObject(void *env, void *cls) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    const char *cn = c ? c->cls : "java/lang/Object";
    void *r = alloc_obj_locked(OBJ_STUB, cn, NULL);
    if (strcmp(cn, "android/util/DisplayMetrics") == 0) {
        JObj *o = get_obj(r);
        obj_set_u64_locked(o, "widthPixels", (uint64_t)g_disp_w);
        obj_set_u64_locked(o, "heightPixels", (uint64_t)g_disp_h);
        obj_set_u64_locked(o, "densityDpi", 480);
        obj_set_f32_locked(o, "density", 3.0f);
        obj_set_f32_locked(o, "scaledDensity", 3.0f);
        obj_set_f32_locked(o, "xdpi", 480.0f);
        obj_set_f32_locked(o, "ydpi", 480.0f);
    }
    lf_track_locked(r);
    unlock();
    return r;
}

static void *jni_GetMethodID(void *env, void *cls, const char *name, const char *sig) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    void *r = intern_id_locked(c ? c->cls : "?", name ? name : "?", sig ? sig : "()V", 0);
    unlock();
    return r;
}

static void *jni_GetStaticMethodID(void *env, void *cls, const char *name, const char *sig) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    void *r = intern_id_locked(c ? c->cls : "?", name ? name : "?", sig ? sig : "()V", 1);
    unlock();
    return r;
}

static void *jni_GetFieldID(void *env, void *cls, const char *name, const char *sig) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    void *r = intern_id_locked(c ? c->cls : "?", name ? name : "?", sig ? sig : "I", 0);
    unlock();
    return r;
}

static void *jni_GetStaticFieldID(void *env, void *cls, const char *name, const char *sig) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    void *r = intern_id_locked(c ? c->cls : "?", name ? name : "?", sig ? sig : "I", 1);
    unlock();
    return r;
}

static JMemberID *get_id(void *mid) {
    uintptr_t idx = (uintptr_t)mid;
    if (idx == 0 || idx >= (uintptr_t)nids) return NULL;
    return &ids[idx];
}

static int unpack_va(const char *sig, va_list ap, jvalue *out, int max) {
    int n = 0;
    if (!sig || sig[0] != '(') return 0;
    const char *p = sig + 1;
    while (*p && *p != ')' && n < max) {
        switch (*p) {
            case 'Z': case 'B': case 'C': case 'S': case 'I':
                out[n++].i = va_arg(ap, int); p++; break;
            case 'J':
                out[n++].j = va_arg(ap, int64_t); p++; break;
            case 'F':
                out[n++].f = (float)va_arg(ap, double); p++; break;
            case 'D':
                out[n++].d = va_arg(ap, double); p++; break;
            case 'L':
                out[n++].l = va_arg(ap, void *);
                while (*p && *p != ';') p++;
                if (*p == ';') p++;
                break;
            case '[':
                out[n++].l = va_arg(ap, void *);
                while (*p == '[') p++;
                if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; }
                else if (*p) p++;
                break;
            default: p++; break;
        }
    }
    return n;
}

static jvalue dispatch_method_locked(void *target, void *mid, const jvalue *args, int nargs) {
    jvalue res;
    res.u = 0;
    JMemberID *m = get_id(mid);
    if (!m) return res;
    JObj *obj = get_obj(target);
    const char *cls = (obj && obj->kind == OBJ_STUB) ? obj->cls : m->cls;
    const char *name = m->name;

    if (strcmp(name, "<init>") == 0) {
        static int uwr_init_logs = 0;
        if (strstr(cls, "WebRequest") || strstr(cls, "WWW") || strstr(cls, "Http") || strstr(cls, "Thread")) {
            if (++uwr_init_logs <= 20) dprintf(2, "[init] %s%s\n", cls, m->sig);
        }
        if (strcmp(cls, "java/io/File") == 0 && nargs >= 1) {
            JObj *a0 = get_obj(args[0].l);
            if (a0 && a0->utf8) { if (obj->tag) free(obj->tag); obj->tag = strdup(a0->utf8); }
        } else if (strcmp(cls, "java/util/Scanner") == 0 && nargs >= 1) {
            obj_set_ref_locked(obj, "stream", args[0].l);
        } else if (strcmp(cls, "android/os/Handler") == 0) {
            for (int i = 0; i < nargs; i++) {
                JObj *ao = get_obj(args[i].l);
                if (!ao) continue;
                if (strcmp(ao->cls, "android/os/Looper") == 0) {
                    obj_set_ref_locked(obj, "looper", args[i].l);
                } else if (strcmp(ao->cls, "java/lang/Boolean") != 0 && strcmp(ao->cls, "java/lang/Integer") != 0) {
                    obj_set_ref_locked(obj, "callback", args[i].l);
                }
            }
        } else if (strcmp(cls, "android/os/HandlerThread") == 0) {
            void *l = alloc_obj_locked(OBJ_STUB, "android/os/Looper", "ht_looper");
            obj_take_ref_locked(obj, "looper", l);
        } else if (strcmp(cls, "com/unity3d/player/UnityWebRequest") == 0 && nargs >= 1) {
            obj_set_u64_locked(obj, "ctx", (uint64_t)args[0].j);
            for (int i = 1; i < nargs; i++) {
                JObj *ao = get_obj(args[i].l);
                if (!ao) continue;
                if (ao->kind == OBJ_STR && ao->utf8) {
                    if (strncmp(ao->utf8, "http", 4) == 0 || strncmp(ao->utf8, "file", 4) == 0)
                        obj_set_ref_locked(obj, "url", args[i].l);
                    else
                        obj_set_ref_locked(obj, "method", args[i].l);
                } else if (ao->kind == OBJ_STUB && strstr(ao->cls, "Map")) {
                    obj_set_ref_locked(obj, "headers", args[i].l);
                }
            }
        }
        res.l = target;
        return res;
    }

    if ((strstr(cls, "Map") != NULL) && strcmp(name, "put") == 0 && nargs >= 2) {
        JObj *ko = get_obj(args[0].l);
        if (ko && ko->utf8 && obj) obj_set_ref_locked(obj, ko->utf8, args[1].l);
        res.l = NULL; return res;
    }

    /* com/unity3d/player/UnityWebRequest.run() via ws2tcp 10.0.2.2:9500/raw/<port> */
    if (strcmp(cls, "com/unity3d/player/UnityWebRequest") == 0 && strcmp(name, "run") == 0) {
        KVPair *ck = obj_find_kv_locked(obj, "ctx");
        KVPair *uk = obj_find_kv_locked(obj, "url");
        KVPair *mk = obj_find_kv_locked(obj, "method");
        KVPair *hk = obj_find_kv_locked(obj, "headers");
        int64_t ctx = ck ? (int64_t)ck->val : 0;
        JObj *uo = uk ? get_obj((void *)(uintptr_t)uk->val) : NULL;
        JObj *mo = mk ? get_obj((void *)(uintptr_t)mk->val) : NULL;
        JObj *ho = hk ? get_obj((void *)(uintptr_t)hk->val) : NULL;
        char url[1024], method[32];
        snprintf(url, sizeof(url), "%s", (uo && uo->utf8) ? uo->utf8 : "");
        snprintf(method, sizeof(method), "%s", (mo && mo->utf8 && mo->utf8[0]) ? mo->utf8 : "GET");
        char hlines[2048]; hlines[0] = 0;
        if (ho) {
            for (int hi = 0; hi < ho->nkv; hi++) {
                JObj *vo = get_obj((void *)(uintptr_t)ho->kv[hi].val);
                if (ho->kv[hi].name && vo && vo->utf8) {
                    size_t hl = strlen(hlines);
                    snprintf(hlines + hl, sizeof(hlines) - hl, "%s: %s\r\n", ho->kv[hi].name, vo->utf8);
                }
            }
        }
        void *ucls = g_uwr_cls ? g_uwr_cls : intern_cls_locked("com/unity3d/player/UnityWebRequest");
        g_uwr_cls = ucls;
        unlock();

        /* Parse URL: scheme://host[:port]/path */
        int port = 80;
        const char *p = url;
        if (strncmp(p, "https://", 8) == 0) { port = 443; p += 8; }
        else if (strncmp(p, "http://", 7) == 0) { port = 80; p += 7; }
        else {
            lock(); void *ms = mk_str_utf8_locked("Malformed URL"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 5, ms);
            lock(); ref_dec_locked(ms); return res;
        }
        const char *slash = strstr(p, "/");
        char hostport[256], host[256];
        size_t hplen = slash ? (size_t)(slash - p) : strlen(p);
        if (hplen >= sizeof(hostport)) hplen = sizeof(hostport) - 1;
        memcpy(hostport, p, hplen); hostport[hplen] = 0;
        const char *colon = strstr(hostport, ":");
        if (colon) {
            size_t hl = (size_t)(colon - hostport);
            memcpy(host, hostport, hl); host[hl] = 0;
            port = (int)strtol(colon + 1, NULL, 10);
        } else {
            snprintf(host, sizeof(host), "%s", hostport);
        }
        const char *path = slash ? slash : "/";

        /* Optional upload body */
        uint8_t *upbuf = NULL;
        size_t uplen = 0;
        if (fn_uwrUploadCb && (strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0)) {
            uint8_t *tmp = (uint8_t *)malloc(65536);
            lock();
            void *bb = alloc_obj_locked(OBJ_STUB, "java/nio/ByteBuffer", "upbuf");
            JObj *bbo = get_obj(bb);
            bbo->arr_data = tmp; bbo->arr_len = 65536;
            unlock();
            for (;;) {
                int32_t got = fn_uwrUploadCb(&g_jni_env, ucls, ctx, bb);
                if (got <= 0) break;
                upbuf = (uint8_t *)realloc(upbuf, uplen + (size_t)got);
                memcpy(upbuf + uplen, tmp, (size_t)got);
                uplen += (size_t)got;
            }
            lock(); ref_dec_locked(bb); unlock();
        }

        /* Build inner raw HTTP/1.1 request */
        size_t raw_cap = 4096 + uplen;
        char *raw_req = (char *)malloc(raw_cap);
        int hsz = snprintf(raw_req, raw_cap, "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n%s",
                           method, path, host, hlines);
        if (uplen > 0 && !strstr(hlines, "Content-Length") && !strstr(hlines, "content-length")) {
            hsz += snprintf(raw_req + hsz, raw_cap - (size_t)hsz, "Content-Length: %zu\r\n", uplen);
        }
        hsz += snprintf(raw_req + hsz, raw_cap - (size_t)hsz, "\r\n");
        if (uplen > 0) memcpy(raw_req + hsz, upbuf, uplen);
        size_t raw_len = (size_t)hsz + uplen;
        if (upbuf) free(upbuf);

        /* Wrap in POST /raw/<port> to ws2tcp on 10.0.2.2:9500 */
        int fd = socket(2 /* AF_INET */, 1 /* SOCK_STREAM */, 0);
        uint8_t sa[16]; memset(sa, 0, sizeof(sa));
        sa[0] = 2; sa[1] = 0; sa[2] = (uint8_t)(9500 >> 8); sa[3] = (uint8_t)(9500 & 0xff);
        sa[4] = 10; sa[5] = 0; sa[6] = 2; sa[7] = 2;
        if (fd < 0 || connect(fd, sa, 16) != 0) {
            if (fd >= 0) close(fd);
            free(raw_req);
            dprintf(2, "[uwr] FAIL connect ws2tcp %s\n", url);
            lock(); void *ms = mk_str_utf8_locked("connect failed"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); return res;
        }
        char outer_hdr[512];
        int ohlen = snprintf(outer_hdr, sizeof(outer_hdr),
            "POST /raw/%d HTTP/1.1\r\nHost: 10.0.2.2:9500\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
            port, raw_len);
        size_t sent = 0;
        while (sent < (size_t)ohlen) { ssize_t w = send(fd, outer_hdr + sent, (size_t)ohlen - sent, 0); if (w <= 0) break; sent += (size_t)w; }
        sent = 0;
        while (sent < raw_len) { ssize_t w = send(fd, raw_req + sent, raw_len - sent, 0); if (w <= 0) break; sent += (size_t)w; }
        free(raw_req);

        /* Read entire response from ws2tcp */
        size_t rcap = 65536, rlen = 0;
        uint8_t *rbuf = (uint8_t *)malloc(rcap);
        for (;;) {
            if (rlen + 16384 > rcap) { rcap *= 2; rbuf = (uint8_t *)realloc(rbuf, rcap); }
            ssize_t n = recv(fd, rbuf + rlen, rcap - rlen - 1, 0);
            if (n <= 0) break;
            rlen += (size_t)n;
        }
        close(fd);
        rbuf[rlen] = 0;

        /* Strip outer ws2tcp HTTP response headers (and dechunk outer if Transfer-Encoding: chunked) */
        uint8_t *inner = NULL;
        size_t inner_len = 0;
        size_t oh_end = 0;
        for (size_t k = 0; k + 3 < rlen; k++) {
            if (rbuf[k] == '\r' && rbuf[k+1] == '\n' && rbuf[k+2] == '\r' && rbuf[k+3] == '\n') {
                oh_end = k;
                inner = rbuf + k + 4;
                inner_len = rlen - (k + 4);
                break;
            }
        }
        int outer_ok = (rlen > 12 && strncmp((char *)rbuf, "HTTP/1.1 200", 12) == 0);
        if (!outer_ok || !inner || inner_len < 12) {
            dprintf(2, "[uwr] FAIL ws2tcp outer_ok=%d rlen=%zu %s\n", outer_ok, rlen, url);
            free(rbuf);
            lock(); void *ms = mk_str_utf8_locked("IOException"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); return res;
        }
        rbuf[oh_end] = 0;
        int outer_chunked = (strstr((char *)rbuf, "chunked") != NULL || strstr((char *)rbuf, "Chunked") != NULL);
        uint8_t *dechunk_outer = NULL;
        if (outer_chunked) {
            dechunk_outer = (uint8_t *)malloc(inner_len + 1);
            size_t cp = 0, outp = 0;
            while (cp < inner_len) {
                char *ep = NULL;
                long csz = strtol((char *)(inner + cp), &ep, 16);
                if (!ep || csz <= 0) break;
                while (cp < inner_len && inner[cp] != '\n') cp++;
                if (cp < inner_len) cp++;
                if (cp + (size_t)csz > inner_len) csz = (long)(inner_len - cp);
                memcpy(dechunk_outer + outp, inner + cp, (size_t)csz);
                outp += (size_t)csz;
                cp += (size_t)csz;
                if (cp < inner_len && inner[cp] == '\r') cp++;
                if (cp < inner_len && inner[cp] == '\n') cp++;
            }
            dechunk_outer[outp] = 0;
            inner = dechunk_outer;
            inner_len = outp;
        }

        /* Find inner header end */
        size_t ih_end = 0;
        for (size_t k = 0; k + 3 < inner_len; k++) {
            if (inner[k] == '\r' && inner[k+1] == '\n' && inner[k+2] == '\r' && inner[k+3] == '\n') {
                ih_end = k; break;
            }
        }
        if (ih_end == 0) {
            if (dechunk_outer) free(dechunk_outer);
            free(rbuf);
            lock(); void *ms = mk_str_utf8_locked("bad response"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); return res;
        }
        /* Parse inner status code */
        int status_code = 200;
        const char *sp1 = strstr((char *)inner, " ");
        if (sp1 && (size_t)(sp1 - (char *)inner) < ih_end) status_code = (int)strtol(sp1 + 1, NULL, 10);
        if (fn_uwrRespCodeCb) fn_uwrRespCodeCb(&g_jni_env, ucls, ctx, status_code);

        /* Parse inner headers */
        int is_chunked = 0;
        size_t pos = 0;
        while (pos < ih_end && inner[pos] != '\n') pos++;
        if (pos < ih_end) pos++;
        while (pos < ih_end) {
            size_t le = pos;
            while (le < ih_end && inner[le] != '\r' && inner[le] != '\n') le++;
            size_t col = pos;
            while (col < le && inner[col] != ':') col++;
            if (col < le) {
                char hkbuf[128], hvbuf[512];
                size_t kl = col - pos; if (kl >= sizeof(hkbuf)) kl = sizeof(hkbuf) - 1;
                memcpy(hkbuf, inner + pos, kl); hkbuf[kl] = 0;
                size_t vp = col + 1; while (vp < le && inner[vp] == ' ') vp++;
                size_t vl = le - vp; if (vl >= sizeof(hvbuf)) vl = sizeof(hvbuf) - 1;
                memcpy(hvbuf, inner + vp, vl); hvbuf[vl] = 0;
                if (strncasecmp(hkbuf, "Transfer-Encoding", 17) == 0 && strstr(hvbuf, "chunked")) is_chunked = 1;
                lock(); void *kj = mk_str_utf8_locked(hkbuf), *vj = mk_str_utf8_locked(hvbuf); unlock();
                if (fn_uwrHeaderCb) fn_uwrHeaderCb(&g_jni_env, ucls, ctx, kj, vj);
                lock(); ref_dec_locked(kj); ref_dec_locked(vj); unlock();
            }
            pos = le;
            while (pos < ih_end && (inner[pos] == '\r' || inner[pos] == '\n')) pos++;
        }

        uint8_t *raw_body = inner + ih_end + 4;
        size_t raw_blen = inner_len - (ih_end + 4);
        uint8_t *body = NULL;
        size_t blen = 0;
        if (is_chunked) {
            body = (uint8_t *)malloc(raw_blen + 1);
            size_t cp = 0;
            while (cp < raw_blen) {
                char *ep = NULL;
                long csz = strtol((char *)(raw_body + cp), &ep, 16);
                if (!ep || csz <= 0) break;
                while (cp < raw_blen && raw_body[cp] != '\n') cp++;
                if (cp < raw_blen) cp++;
                if (cp + (size_t)csz > raw_blen) csz = (long)(raw_blen - cp);
                memcpy(body + blen, raw_body + cp, (size_t)csz);
                blen += (size_t)csz;
                cp += (size_t)csz;
                if (cp < raw_blen && raw_body[cp] == '\r') cp++;
                if (cp < raw_blen && raw_body[cp] == '\n') cp++;
            }
        } else {
            body = (uint8_t *)malloc(raw_blen ? raw_blen : 1);
            if (raw_blen) memcpy(body, raw_body, raw_blen);
            blen = raw_blen;
        }
        if (dechunk_outer) free(dechunk_outer);
        free(rbuf);

        if (fn_uwrContentLenCb) fn_uwrContentLenCb(&g_jni_env, ucls, ctx, (int32_t)blen);
        if (blen > 0 && fn_uwrDownloadCb) {
            lock();
            void *bb = alloc_obj_locked(OBJ_STUB, "java/nio/ByteBuffer", "dnbuf");
            JObj *bbo = get_obj(bb);
            bbo->arr_data = body; bbo->arr_len = blen;
            unlock();
            fn_uwrDownloadCb(&g_jni_env, ucls, ctx, bb, (int32_t)blen);
            lock(); ref_dec_locked(bb); unlock();
        } else {
            free(body);
        }
        dprintf(2, "[uwr] done %s status=%d body=%zuB\n", url, status_code, blen);
        lock();
        return res;
    }

    /* com/onevcat/uniwebview/UniWebViewInterface — DOM iframe webview.
     * Events back to managed code go through
     * UniWebViewAndroidStaticListener.OnJavaMessage("<name>@<method>@<param>"). */
    if (strcmp(cls, "com/onevcat/uniwebview/UniWebViewInterface") == 0) {
        /* global (nameless) methods — accept, no-op */
        if (strcmp(name, "prepare") == 0 || strcmp(name, "setLogLevel") == 0 ||
            strcmp(name, "clearCookies") == 0 || strcmp(name, "setJavaScriptEnabled") == 0 ||
            strcmp(name, "setAllowAutoPlay") == 0 || strcmp(name, "setAllowJavaScriptOpenWindow") == 0 ||
            strcmp(name, "setWebContentsDebuggingEnabled") == 0 ||
            strcmp(name, "clearHttpAuthUsernamePassword") == 0 || strcmp(name, "print") == 0) {
            return res;
        }
        if (strcmp(name, "setCookie") == 0 && nargs >= 2) {
            snprintf(g_wv_cookie, sizeof(g_wv_cookie), "%s", wv_str_arg(args[1].l));
            return res;
        }
        if (strcmp(name, "getCookie") == 0) {
            res.l = mk_str_utf8_locked(g_wv_cookie); return res;
        }
        const char *wvn = (nargs >= 1) ? wv_str_arg(args[0].l) : "";
        if (strcmp(name, "init") == 0 && nargs >= 5 && wvn[0]) {
            WvState *w = wv_new(wvn);
            if (!w) return res;
            w->x = args[1].i; w->y = args[2].i; w->w = args[3].i; w->h = args[4].i;
            char en[160]; json_escape_str(w->name, en, sizeof(en));
            input_send_json("{\"t\":\"wv\",\"op\":\"init\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}",
                            en, w->x, w->y, w->w, w->h);
            dprintf(2, "[wv] init %s %d,%d %dx%d\n", w->name, w->x, w->y, w->w, w->h);
            return res;
        }
        WvState *w = wvn[0] ? wv_find(wvn) : NULL;
        if (!w) return res;
        if (strcmp(name, "destroy") == 0) {
            wv_op_name(w, "destroy");
            dprintf(2, "[wv] destroy %s\n", w->name);
            w->used = 0;
            return res;
        }
        if (strcmp(name, "load") == 0 && nargs >= 2) {
            snprintf(w->url, sizeof(w->url), "%s", wv_str_arg(args[1].l));
            /* file:// loads outside apk_assets live on the guest fs — the
               server can't see them, so ship the bytes as an html op. */
            if (strncmp(w->url, "file:///", 8) == 0 &&
                strncmp(w->url, "file:///android_asset/", 22) != 0) {
                int fd = open(w->url + 7, 0 /* O_RDONLY */);
                if (fd >= 0) {
                    size_t cap = 1u << 20;
                    char *html = malloc(cap);
                    size_t nr = 0;
                    while (html && nr < cap - 1) {
                        ssize_t rd = read(fd, html + nr, cap - 1 - nr);
                        if (rd <= 0) break;
                        nr += (size_t)rd;
                    }
                    close(fd);
                    if (html && nr) {
                        html[nr] = 0;
                        char *eh = malloc(nr * 2 + 1);
                        if (eh) {
                            json_escape_str(html, eh, nr * 2 + 1);
                            char en[260], eb[2048];
                            json_escape_str(w->name, en, sizeof(en));
                            json_escape_str(w->url, eb, sizeof(eb));
                            input_send_json("{\"t\":\"wv\",\"op\":\"html\",\"name\":\"%s\",\"html\":\"%s\",\"base\":\"%s\"}",
                                            en, eh, eb);
                            free(eh);
                        }
                        free(html);
                        dprintf(2, "[wv] load %s -> %s (file %zuB)\n", w->name, w->url, nr);
                        return res;
                    }
                    free(html);
                }
            }
            char en[260], eu[2048];
            json_escape_str(w->name, en, sizeof(en));
            json_escape_str(w->url, eu, sizeof(eu));
            input_send_json("{\"t\":\"wv\",\"op\":\"load\",\"name\":\"%s\",\"url\":\"%s\"}", en, eu);
            dprintf(2, "[wv] load %s -> %s\n", w->name, w->url);
            return res;
        }
        if (strcmp(name, "loadHTMLString") == 0 && nargs >= 2) {
            const char *html = wv_str_arg(args[1].l);
            snprintf(w->url, sizeof(w->url), "%s", (nargs >= 3) ? wv_str_arg(args[2].l) : "");
            size_t hl = strlen(html);
            char *eh = malloc(hl * 2 + 1);
            if (eh) {
                json_escape_str(html, eh, hl * 2 + 1);
                char en[260], eb[2048];
                json_escape_str(w->name, en, sizeof(en));
                json_escape_str(w->url, eb, sizeof(eb));
                input_send_json("{\"t\":\"wv\",\"op\":\"html\",\"name\":\"%s\",\"html\":\"%s\",\"base\":\"%s\"}", en, eh, eb);
                free(eh);
            }
            return res;
        }
        if (strcmp(name, "getUrl") == 0) { res.l = mk_str_utf8_locked(w->url); return res; }
        if (strcmp(name, "getHTMLContent") == 0) { res.l = mk_str_utf8_locked(""); return res; }
        if (strcmp(name, "reload") == 0) { wv_op_name(w, "reload"); return res; }
        if (strcmp(name, "stop") == 0) { wv_op_name(w, "stop"); return res; }
        if (strcmp(name, "goBack") == 0) { wv_op_name(w, "goback"); return res; }
        if (strcmp(name, "goForward") == 0) { wv_op_name(w, "gofwd"); return res; }
        if (strcmp(name, "canGoBack") == 0 || strcmp(name, "canGoForward") == 0) {
            res.z = 0; return res;
        }
        if (strcmp(name, "setFrame") == 0 && nargs >= 5) {
            w->x = args[1].i; w->y = args[2].i; w->w = args[3].i; w->h = args[4].i;
            wv_op_frame(w, "frame"); return res;
        }
        if (strcmp(name, "setPosition") == 0 && nargs >= 3) {
            w->x = args[1].i; w->y = args[2].i;
            wv_op_frame(w, "frame"); return res;
        }
        if (strcmp(name, "setSize") == 0 && nargs >= 3) {
            w->w = args[1].i; w->h = args[2].i;
            wv_op_frame(w, "frame"); return res;
        }
        if (strcmp(name, "show") == 0) {
            w->shown = 1;
            wv_op_name(w, "show");
            wv_event_locked(w->name, "ShowTransitionFinished", (nargs >= 5) ? wv_str_arg(args[4].l) : "");
            res.z = 1; return res;
        }
        if (strcmp(name, "hide") == 0) {
            w->shown = 0;
            wv_op_name(w, "hide");
            wv_event_locked(w->name, "HideTransitionFinished", (nargs >= 5) ? wv_str_arg(args[4].l) : "");
            res.z = 1; return res;
        }
        if (strcmp(name, "showWebViewDialog") == 0 && nargs >= 2) {
            w->shown = args[1].z ? 1 : 0;
            wv_op_name(w, w->shown ? "show" : "hide");
            return res;
        }
        if (strcmp(name, "animateTo") == 0 && nargs >= 5) {
            w->x = args[1].i; w->y = args[2].i; w->w = args[3].i; w->h = args[4].i;
            wv_op_frame(w, "frame");
            const char *ident = "";
            for (int i = 5; i < nargs; i++) ident = wv_str_arg(args[i].l);
            wv_event_locked(w->name, "AnimateToFinished", ident);
            res.z = 1; return res;
        }
        if ((strcmp(name, "evaluateJavaScript") == 0 || strcmp(name, "addJavaScript") == 0) && nargs >= 2) {
            const char *js = wv_str_arg(args[1].l);
            const char *ident = (nargs >= 3) ? wv_str_arg(args[2].l) : "";
            size_t jl = strlen(js);
            char *ej = malloc(jl * 2 + 1);
            if (ej) {
                char en[260], ei[256];
                json_escape_str(w->name, en, sizeof(en));
                json_escape_str(js, ej, jl * 2 + 1);
                json_escape_str(ident, ei, sizeof(ei));
                input_send_json("{\"t\":\"wv\",\"op\":\"%s\",\"name\":\"%s\",\"id\":\"%s\",\"js\":\"%s\"}",
                                name[0] == 'e' ? "eval" : "addjs", en, ei, ej);
                free(ej);
            }
            return res;
        }
        if (strcmp(name, "setWebViewAlpha") == 0 && nargs >= 2) {
            w->alpha = args[1].f;
            char en[160]; json_escape_str(w->name, en, sizeof(en));
            input_send_json("{\"t\":\"wv\",\"op\":\"alpha\",\"name\":\"%s\",\"a\":%.3f}", en, w->alpha);
            return res;
        }
        if (strcmp(name, "getWebViewAlpha") == 0) { res.f = w->alpha; return res; }
        if (strcmp(name, "getUserAgent") == 0) {
            res.l = mk_str_utf8_locked(w->ua[0] ? w->ua :
                "Mozilla/5.0 (Linux; Android 10) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36");
            return res;
        }
        if (strcmp(name, "setUserAgent") == 0 && nargs >= 2) {
            snprintf(w->ua, sizeof(w->ua), "%s", wv_str_arg(args[1].l));
            return res;
        }
        if (strcmp(name, "scrollTo") == 0 && nargs >= 3) {
            char en[160]; json_escape_str(w->name, en, sizeof(en));
            input_send_json("{\"t\":\"wv\",\"op\":\"scroll\",\"name\":\"%s\",\"x\":%d,\"y\":%d}", en, args[1].i, args[2].i);
            return res;
        }
        /* remaining setters / scheme & trust-list mutations — accept silently */
        if (strncmp(name, "set", 3) == 0 || strncmp(name, "add", 3) == 0 ||
            strncmp(name, "remove", 6) == 0 || strcmp(name, "cleanCache") == 0) {
            return res;
        }
        log_miss_locked("M", cls, name, m->sig);
        return res;
    }

    /* java/lang/String */
    if (strcmp(cls, "java/lang/String") == 0 && obj && obj->kind == OBJ_STR) {
        if (strcmp(name, "length") == 0) { ensure_utf16_locked(obj); res.i = (int32_t)obj->u16_len; return res; }
        if (strcmp(name, "isEmpty") == 0) { ensure_utf16_locked(obj); res.z = (obj->u16_len == 0) ? 1 : 0; return res; }
        if (strcmp(name, "equals") == 0 && nargs >= 1) {
            JObj *o2 = get_obj(args[0].l);
            res.z = (o2 && o2->kind == OBJ_STR && obj->utf8 && o2->utf8 && strcmp(obj->utf8, o2->utf8) == 0) ? 1 : 0;
            return res;
        }
        if (strcmp(name, "getBytes") == 0) {
            size_t sl = obj->utf8 ? strlen(obj->utf8) : 0;
            void *arr = mk_array_locked("[B", 1, sl);
            JObj *ao = get_obj(arr);
            if (ao && ao->arr_data && sl > 0) memcpy(ao->arr_data, obj->utf8, sl);
            res.l = arr;
            return res;
        }
        if (strcmp(name, "toString") == 0) { ref_inc_locked(target); res.l = target; return res; }
    }

    /* AssetManager + InputStream + Scanner */
    if (strcmp(cls, "android/content/res/AssetManager") == 0) {
        if (strcmp(name, "open") == 0 && nargs >= 1) {
            JObj *ap = get_obj(args[0].l);
            if (ap && ap->utf8) {
                char path[512];
                snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", ap->utf8);
                int fd = open(path, 0 /* O_RDONLY */);
                if (fd >= 0) {
                    long sz = lseek(fd, 0, 2 /* SEEK_END */);
                    lseek(fd, 0, 0 /* SEEK_SET */);
                    uint8_t *buf = (uint8_t *)malloc(sz > 0 ? (size_t)sz : 1);
                    size_t got = 0;
                    while (sz > 0 && got < (size_t)sz) {
                        ssize_t n = read(fd, buf + got, (size_t)sz - got);
                        if (n <= 0) break;
                        got += (size_t)n;
                    }
                    close(fd);
                    void *st = alloc_obj_locked(OBJ_STUB, "java/io/InputStream", path);
                    JObj *so = get_obj(st);
                    so->arr_data = buf;
                    so->arr_len = got;
                    obj_set_u64_locked(so, "pos", 0);
                    dprintf(2, "[asset] open %s -> %zu bytes\n", ap->utf8, got);
                    res.l = st;
                    return res;
                }
                dprintf(2, "[asset] open %s -> NOT FOUND\n", ap->utf8);
            }
            res.l = NULL;
            return res;
        }
        if (strcmp(name, "getLocales") == 0) {
            res.l = mk_array_locked("[Ljava/lang/String;", 8, 0); return res;
        }
        if (strcmp(name, "list") == 0 && nargs >= 1) {
            JObj *ap = get_obj(args[0].l);
            const char *sub = (ap && ap->utf8) ? ap->utf8 : "";
            char dpath[512];
            snprintf(dpath, sizeof(dpath), "/mnt/work/app/apk_assets/assets/%s", sub);
            void *dp = opendir(dpath);
            char *names[256];
            int nc = 0;
            if (dp) {
                struct bionic_dirent *de;
                while ((de = readdir(dp)) != NULL && nc < 256) {
                    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
                    names[nc++] = strdup(de->d_name);
                }
                closedir(dp);
            }
            void *arr = mk_array_locked("[Ljava/lang/String;", 8, (size_t)nc);
            JObj *ao = get_obj(arr);
            for (int i = 0; i < nc; i++) {
                ((void **)ao->arr_data)[i] = mk_str_utf8_locked(names[i]);
                free(names[i]);
            }
            res.l = arr; return res;
        }
    }
    if (strstr(cls, "InputStream") != NULL) {
        if (strcmp(name, "available") == 0) {
            KVPair *pk = obj_find_kv_locked(obj, "pos");
            size_t pos = pk ? (size_t)pk->val : 0;
            res.i = (obj && pos < obj->arr_len) ? (int32_t)(obj->arr_len - pos) : 0;
            return res;
        }
        if (strcmp(name, "read") == 0) {
            KVPair *pk = obj_find_kv_locked(obj, "pos");
            size_t pos = pk ? (size_t)pk->val : 0;
            if (!obj || !obj->arr_data || pos >= obj->arr_len) { res.i = -1; return res; }
            if (nargs == 0) {
                res.i = obj->arr_data[pos++];
                obj_set_u64_locked(obj, "pos", pos);
                return res;
            }
            JObj *arr = get_obj(args[0].l);
            int32_t off = (nargs >= 3) ? args[1].i : 0;
            int32_t want = (nargs >= 3) ? args[2].i : (arr ? (int32_t)arr->arr_len : 0);
            if (!arr || !arr->arr_data || off < 0 || (size_t)off >= arr->arr_len) { res.i = -1; return res; }
            size_t cap = arr->arr_len - (size_t)off;
            size_t avail = obj->arr_len - pos;
            size_t n = (size_t)want < cap ? (size_t)want : cap;
            if (n > avail) n = avail;
            if (n == 0) { res.i = -1; return res; }
            memcpy(arr->arr_data + off, obj->arr_data + pos, n);
            obj_set_u64_locked(obj, "pos", pos + n);
            res.i = (int32_t)n;
            return res;
        }
        if (strcmp(name, "close") == 0) {
            if (obj && obj->arr_data) { free(obj->arr_data); obj->arr_data = NULL; obj->arr_len = 0; }
            return res;
        }
    }
    if (strcmp(cls, "java/util/Scanner") == 0) {
        if (strcmp(name, "useDelimiter") == 0) { ref_inc_locked(target); res.l = target; return res; }
        if (strcmp(name, "hasNext") == 0) {
            KVPair *sk = obj_find_kv_locked(obj, "stream");
            JObj *st = sk ? get_obj((void *)(uintptr_t)sk->val) : NULL;
            KVPair *dn = obj_find_kv_locked(obj, "done");
            res.z = (st && st->arr_data && st->arr_len > 0 && (!dn || dn->val == 0)) ? 1 : 0;
            return res;
        }
        if (strcmp(name, "next") == 0) {
            KVPair *sk = obj_find_kv_locked(obj, "stream");
            JObj *st = sk ? get_obj((void *)(uintptr_t)sk->val) : NULL;
            obj_set_u64_locked(obj, "done", 1);
            if (st && st->arr_data && st->arr_len > 0) {
                char *tmp = (char *)malloc(st->arr_len + 1);
                memcpy(tmp, st->arr_data, st->arr_len);
                tmp[st->arr_len] = 0;
                res.l = mk_str_utf8_locked(tmp);
                free(tmp);
                return res;
            }
            res.l = mk_str_utf8_locked(""); return res;
        }
    }

    /* MotionEvent / InputEvent */
    if (strcmp(cls, "android/view/MotionEvent") == 0 || strcmp(cls, "android/view/InputEvent") == 0) {
        static int mev_logs = 0;
        KVPair *kv = NULL;
        if (strcmp(name, "obtain") == 0 && nargs >= 1) { ref_inc_locked(args[0].l); res.l = args[0].l; return res; }
        if (strcmp(name, "recycle") == 0) { return res; }
        if (mev_logs < 24) { mev_logs++; dprintf(2, "[mev] %s%s\n", name, m->sig); }
        if (strcmp(name, "getAction") == 0 || strcmp(name, "getActionMasked") == 0) {
            kv = obj_find_kv_locked(obj, "action"); res.i = kv ? (int32_t)kv->val : 0; return res;
        }
        if (strcmp(name, "getActionIndex") == 0) { res.i = 0; return res; }
        if (strcmp(name, "getPointerCount") == 0) { res.i = 1; return res; }
        if (strcmp(name, "getPointerId") == 0) { res.i = 0; return res; }
        if (strcmp(name, "getX") == 0 || strcmp(name, "getRawX") == 0 || strcmp(name, "getHistoricalX") == 0) {
            kv = obj_find_kv_locked(obj, "x"); res.f = kv ? kv->fval : 0.0f; return res;
        }
        if (strcmp(name, "getY") == 0 || strcmp(name, "getRawY") == 0 || strcmp(name, "getHistoricalY") == 0) {
            kv = obj_find_kv_locked(obj, "y"); res.f = kv ? kv->fval : 0.0f; return res;
        }
        if (strcmp(name, "getAxisValue") == 0) { res.f = 0.0f; return res; }
        if (strcmp(name, "getEventTime") == 0 || strcmp(name, "getHistoricalEventTime") == 0) {
            kv = obj_find_kv_locked(obj, "eventTime"); res.j = kv ? (int64_t)kv->val : 1; return res;
        }
        if (strcmp(name, "getDownTime") == 0) {
            kv = obj_find_kv_locked(obj, "downTime"); res.j = kv ? (int64_t)kv->val : 1; return res;
        }
        if (strcmp(name, "getSource") == 0) { res.i = 0x1002; return res; }
        if (strcmp(name, "getToolType") == 0) { res.i = 1; return res; }
        if (strcmp(name, "getPressure") == 0 || strcmp(name, "getHistoricalPressure") == 0) { res.f = 1.0f; return res; }
        if (strcmp(name, "getSize") == 0 || strcmp(name, "getHistoricalSize") == 0) { res.f = 0.1f; return res; }
        if (strcmp(name, "getTouchMajor") == 0 || strcmp(name, "getTouchMinor") == 0) { res.f = 4.0f; return res; }
        if (strcmp(name, "getHistorySize") == 0 || strcmp(name, "getMetaState") == 0 ||
            strcmp(name, "getButtonState") == 0 || strcmp(name, "getDeviceId") == 0) { res.i = 0; return res; }
    }

    /* KeyEvent */
    if (strcmp(cls, "android/view/KeyEvent") == 0) {
        KVPair *kv = NULL;
        if (strcmp(name, "getAction") == 0) { kv = obj_find_kv_locked(obj, "action"); res.i = kv ? (int32_t)kv->val : 0; return res; }
        if (strcmp(name, "getKeyCode") == 0) { kv = obj_find_kv_locked(obj, "keyCode"); res.i = kv ? (int32_t)kv->val : 0; return res; }
        if (strcmp(name, "getUnicodeChar") == 0) { kv = obj_find_kv_locked(obj, "unicode"); res.i = kv ? (int32_t)kv->val : 0; return res; }
        if (strcmp(name, "getSource") == 0) { res.i = 0x101; return res; }
        if (strcmp(name, "getEventTime") == 0 || strcmp(name, "getDownTime") == 0) {
            kv = obj_find_kv_locked(obj, "eventTime"); res.j = kv ? (int64_t)kv->val : 1; return res;
        }
        if (strcmp(name, "getRepeatCount") == 0 || strcmp(name, "getMetaState") == 0 ||
            strcmp(name, "getScanCode") == 0 || strcmp(name, "getDeviceId") == 0 ||
            strcmp(name, "getFlags") == 0) { res.i = 0; return res; }
        if (strcmp(name, "isCanceled") == 0) { res.z = 0; return res; }
        if (strcmp(name, "getCharacters") == 0) { res.l = NULL; return res; }
    }

    /* java/io/File */
    if (strcmp(cls, "java/io/File") == 0) {
        const char *p = (obj && obj->tag) ? obj->tag : g_files_dir;
        if (strcmp(name, "getPath") == 0 || strcmp(name, "getAbsolutePath") == 0 ||
            strcmp(name, "getCanonicalPath") == 0 || strcmp(name, "toString") == 0) {
            res.l = mk_str_utf8_locked(p); return res;
        }
        if (strcmp(name, "getParent") == 0) {
            res.l = mk_str_utf8_locked(g_data_dir); return res;
        }
        if (strcmp(name, "exists") == 0 || strcmp(name, "isDirectory") == 0) {
            res.z = (access(p, 0) == 0) ? 1 : 0; return res;
        }
        if (strcmp(name, "mkdirs") == 0 || strcmp(name, "mkdir") == 0) {
            mkdirs_p(p); res.z = 1; return res;
        }
    }

    /* java/util/Locale & TimeZone */
    if (strcmp(cls, "java/util/Locale") == 0) {
        if (strcmp(name, "getDefault") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/util/Locale", "en_US"); return res; }
        if (strcmp(name, "toString") == 0) { res.l = mk_str_utf8_locked("en_US"); return res; }
        if (strcmp(name, "getLanguage") == 0) { res.l = mk_str_utf8_locked("en"); return res; }
        if (strcmp(name, "getCountry") == 0) { res.l = mk_str_utf8_locked("US"); return res; }
    }
    if (strcmp(cls, "java/util/TimeZone") == 0) {
        if (strcmp(name, "getDefault") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/util/TimeZone", "UTC"); return res; }
        if (strcmp(name, "getID") == 0) { res.l = mk_str_utf8_locked("UTC"); return res; }
        if (strcmp(name, "getRawOffset") == 0 || strcmp(name, "getOffset") == 0) { res.i = 0; return res; }
        if (strcmp(name, "useDaylightTime") == 0 || strcmp(name, "inDaylightTime") == 0) { res.z = 0; return res; }
    }

    /* Settings$Secure */
    if (strstr(cls, "Settings$Secure") != NULL && strcmp(name, "getString") == 0) {
        JObj *a1 = (nargs >= 2) ? get_obj(args[1].l) : NULL;
        if (a1 && a1->utf8 && strcmp(a1->utf8, "android_id") == 0) {
            res.l = mk_str_utf8_locked("0a1b2c3d4e5f6789"); return res;
        }
        res.l = mk_str_utf8_locked(""); return res;
    }

    /* SharedPreferences & Editor */
    if (strstr(cls, "SharedPreferences$Editor") != NULL) {
        if (strcmp(name, "putString") == 0 && nargs >= 2) {
            JObj *k = get_obj(args[0].l), *v = get_obj(args[1].l);
            if (k && k->utf8) prefs_set_str_locked(k->utf8, v && v->utf8 ? v->utf8 : "");
            ref_inc_locked(target); res.l = target; return res;
        }
        if (strcmp(name, "putInt") == 0 && nargs >= 2) {
            JObj *k = get_obj(args[0].l);
            if (k && k->utf8) prefs_set_int_locked(k->utf8, args[1].i);
            ref_inc_locked(target); res.l = target; return res;
        }
        if (strcmp(name, "putBoolean") == 0 && nargs >= 2) {
            JObj *k = get_obj(args[0].l);
            if (k && k->utf8) prefs_set_bool_locked(k->utf8, args[1].z);
            ref_inc_locked(target); res.l = target; return res;
        }
        if (strcmp(name, "remove") == 0 && nargs >= 1) {
            JObj *k = get_obj(args[0].l);
            if (k && k->utf8) prefs_remove_locked(k->utf8);
            ref_inc_locked(target); res.l = target; return res;
        }
        if (strcmp(name, "clear") == 0) {
            prefs_clear_locked();
            ref_inc_locked(target); res.l = target; return res;
        }
        if (strcmp(name, "commit") == 0) { save_prefs_locked(); res.z = 1; return res; }
        if (strcmp(name, "apply") == 0) { save_prefs_locked(); return res; }
        if (strncmp(name, "put", 3) == 0) {
            ref_inc_locked(target); res.l = target; return res;
        }
    }
    if (strcmp(cls, "android/content/SharedPreferences") == 0) {
        if (strcmp(name, "edit") == 0) {
            res.l = alloc_obj_locked(OBJ_STUB, "android/content/SharedPreferences$Editor", "ed");
            return res;
        }
        if (strcmp(name, "getString") == 0 && nargs >= 2) {
            JObj *k = get_obj(args[0].l);
            int idx = (k && k->utf8) ? prefs_find_locked(k->utf8) : -1;
            if (idx >= 0 && prefs[idx].type == 0) {
                res.l = mk_str_utf8_locked(prefs[idx].v); return res;
            }
            ref_inc_locked(args[1].l); res.l = args[1].l; return res;
        }
        if (strcmp(name, "getInt") == 0 && nargs >= 2) {
            JObj *k = get_obj(args[0].l);
            int idx = (k && k->utf8) ? prefs_find_locked(k->utf8) : -1;
            if (idx >= 0 && prefs[idx].type != 0) {
                res.i = prefs[idx].iv; return res;
            }
            res.i = args[1].i; return res;
        }
        if (strcmp(name, "getBoolean") == 0 && nargs >= 2) {
            JObj *k = get_obj(args[0].l);
            int idx = (k && k->utf8) ? prefs_find_locked(k->utf8) : -1;
            if (idx >= 0 && prefs[idx].type != 0) {
                res.z = !!prefs[idx].iv; return res;
            }
            res.z = args[1].z; return res;
        }
        if (strcmp(name, "contains") == 0 && nargs >= 1) {
            JObj *k = get_obj(args[0].l);
            res.z = (k && k->utf8 && prefs_find_locked(k->utf8) >= 0) ? 1 : 0;
            return res;
        }
    }

    /* UnityPlayer methods */
    if (strcmp(cls, "com/unity3d/player/UnityPlayer") == 0) {
        if (strcmp(name, "getNetworkConnectivity") == 0) { res.i = 1; return res; }
        if (strcmp(name, "getSplashMode") == 0) { res.i = 0; return res; }
        if (strcmp(name, "getSettings") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/os/Bundle", "settings"); return res; }
        if (strcmp(name, "reportError") == 0 && nargs >= 2) {
            JObj *t = get_obj(args[0].l), *d = get_obj(args[1].l);
            dprintf(2, "[UnityPlayer.reportError] %s: %s\n", t && t->utf8 ? t->utf8 : "?", d && d->utf8 ? d->utf8 : "?");
            return res;
        }
        if (strcmp(name, "displayChanged") == 0 || strcmp(name, "kill") == 0 ||
            strcmp(name, "pauseJavaAndCallUnloadCallback") == 0 || strcmp(name, "addPhoneCallListener") == 0) {
            return res;
        }
        if (strcmp(name, "isFinishing") == 0 || strcmp(name, "initializeGoogleAr") == 0) { res.z = 0; return res; }
        if (strcmp(name, "getNumFolds") == 0) { res.i = 0; return res; }
        if (strcmp(name, "executeGLThreadJobs") == 0 || strcmp(name, "triggerGcs") == 0) { return res; }
        if (strcmp(name, "loadLibrary") == 0 && nargs >= 1) {
            JObj *lib = get_obj(args[0].l);
            const char *lname = (lib && lib->utf8) ? lib->utf8 : "?";
            char path[256];
            snprintf(path, sizeof(path), "/mnt/work/app/lib/lib%s.so", lname);
            unlock();
            void *lh = dlopen(path, RTLD_NOW | 0x100);
            if (lh && strstr(path, "libil2cpp.so")) g_il2cpp_handle = lh;
            lock();
            dprintf(2, "[UnityPlayer.loadLibrary] %s (%s) -> %p\n", lname, path, lh);
            res.z = lh ? 1 : 0;
            return res;
        }
        if (strcmp(name, "showSoftInput") == 0) {
            JObj *t = (nargs >= 1) ? get_obj(args[0].l) : NULL;
            const char *txt = (t && t->utf8) ? t->utf8 : "";
            dprintf(2, "[UnityPlayer.showSoftInput] init='%s'\n", txt);
            input_send_json("{\"t\":\"softinput\",\"open\":true,\"text\":\"%s\"}", txt);
            return res;
        }
        if (strcmp(name, "hideSoftInput") == 0) {
            dprintf(2, "[UnityPlayer.hideSoftInput]\n");
            input_send_json("{\"t\":\"softinput\",\"open\":false}");
            return res;
        }
    }
    if (strcmp(cls, "java/lang/ClassLoader") == 0 && strcmp(name, "findLibrary") == 0 && nargs >= 1) {
        JObj *lib = get_obj(args[0].l);
        const char *lname = (lib && lib->utf8) ? lib->utf8 : "il2cpp";
        char path[256];
        snprintf(path, sizeof(path), "/mnt/work/app/lib/lib%s.so", lname);
        dprintf(2, "[ClassLoader.findLibrary] %s -> %s\n", lname, path);
        res.l = mk_str_utf8_locked(path);
        return res;
    }
    if (strcmp(cls, "java/lang/System") == 0) {
        if (strcmp(name, "load") == 0 && nargs >= 1) {
            JObj *p = get_obj(args[0].l);
            char path[512];
            snprintf(path, sizeof(path), "%s", (p && p->utf8) ? p->utf8 : "");
            unlock();
            void *lh = dlopen(path, RTLD_NOW | 0x100);
            if (lh && strstr(path, "libil2cpp.so")) g_il2cpp_handle = lh;
            lock();
            dprintf(2, "[System.load] %s -> %p\n", path, lh);
            return res;
        }
        if (strcmp(name, "loadLibrary") == 0 && nargs >= 1) {
            JObj *lib = get_obj(args[0].l);
            const char *lname = (lib && lib->utf8) ? lib->utf8 : "";
            char path[256];
            snprintf(path, sizeof(path), "/mnt/work/app/lib/lib%s.so", lname);
            unlock();
            void *lh = dlopen(path, RTLD_NOW | 0x100);
            if (lh && strstr(path, "libil2cpp.so")) g_il2cpp_handle = lh;
            lock();
            dprintf(2, "[System.loadLibrary] %s -> %p\n", lname, path);
            return res;
        }
    }
    /* bitter/jnibridge/JNIBridge + java/lang/reflect/Method + Boxed Numbers */
    if (strcmp(cls, "bitter/jnibridge/JNIBridge") == 0 && strcmp(name, "newInterfaceProxy") == 0 && nargs >= 2) {
        JObj *carr = get_obj(args[1].l);
        const char *iface = "java/lang/Object";
        if (carr && carr->kind == OBJ_ARRAY && carr->arr_len > 0 && carr->arr_data) {
            JObj *c0 = get_obj(((void **)carr->arr_data)[0]);
            if (c0 && c0->cls) iface = c0->cls;
        }
        void *px = alloc_obj_locked(OBJ_STUB, "bitter/jnibridge/JNIBridge$a", iface);
        pin_obj_locked(px);
        JObj *po = get_obj(px);
        obj_set_u64_locked(po, "jb_ptr", (uint64_t)args[0].j);
        obj_set_ref_locked(po, "jb_cls", intern_cls_locked(iface));
        dprintf(2, "[JNIBridge] newInterfaceProxy ptr=0x%lx iface=%s -> %p\n", (unsigned long)args[0].j, iface, px);
        res.l = px; return res;
    }
    if (strcmp(cls, "bitter/jnibridge/JNIBridge") == 0 && strcmp(name, "disableInterfaceProxy") == 0) {
        return res;
    }
    if (strcmp(cls, "java/lang/reflect/Method") == 0) {
        if (strcmp(name, "getDeclaringClass") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "decl");
            res.l = k ? (void *)(uintptr_t)k->val : intern_cls_locked("java/lang/Object");
            if (k) ref_inc_locked(res.l);
            return res;
        }
        if (strcmp(name, "getName") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "name");
            res.l = k ? (void *)(uintptr_t)k->val : mk_str_utf8_locked("");
            if (k) ref_inc_locked(res.l);
            return res;
        }
        if (strcmp(name, "getParameterTypes") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "paramTypes");
            res.l = k ? (void *)(uintptr_t)k->val : mk_array_locked("[Ljava/lang/Class;", 8, 0);
            if (k) ref_inc_locked(res.l);
            return res;
        }
        if (strcmp(name, "getReturnType") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "ret");
            res.l = k ? (void *)(uintptr_t)k->val : intern_cls_locked("void");
            if (k) ref_inc_locked(res.l);
            return res;
        }
        if (strcmp(name, "getModifiers") == 0) { res.i = 1; return res; }
    }
    if (strcmp(cls, "java/lang/Long") == 0 && strcmp(name, "longValue") == 0) {
        KVPair *k = obj_find_kv_locked(obj, "longVal"); res.j = k ? (int64_t)k->val : 0; return res;
    }
    if (strcmp(cls, "java/lang/Integer") == 0) {
        if (strcmp(name, "parseInt") == 0 && nargs >= 1) {
            JObj *s = get_obj(args[0].l);
            res.i = (s && s->utf8) ? (int32_t)strtol(s->utf8, NULL, 10) : 0;
            return res;
        }
        if (strcmp(name, "intValue") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "intVal"); res.i = k ? (int32_t)k->val : 0; return res;
        }
    }
    if (strcmp(cls, "java/lang/Boolean") == 0 && strcmp(name, "booleanValue") == 0) {
        KVPair *k = obj_find_kv_locked(obj, "boolVal"); res.z = k ? (uint8_t)k->val : 0; return res;
    }

    /* HandlerThread / Looper / Handler / Message / Choreographer */
    if (strcmp(cls, "android/os/HandlerThread") == 0) {
        if (strcmp(name, "start") == 0) { return res; }
        if (strcmp(name, "getLooper") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "looper");
            void *l = k ? (void *)(uintptr_t)k->val : NULL;
            if (!l) {
                l = alloc_obj_locked(OBJ_STUB, "android/os/Looper", "ht_looper");
                obj_take_ref_locked(obj, "looper", l);
            }
            ref_inc_locked(l);
            res.l = l; return res;
        }
        if (strcmp(name, "isAlive") == 0 || strcmp(name, "quit") == 0 || strcmp(name, "quitSafely") == 0) {
            res.z = 1; return res;
        }
        if (strcmp(name, "getThreadId") == 0 || strcmp(name, "getId") == 0) { res.j = 2; return res; }
    }
    if (strcmp(cls, "android/os/Looper") == 0) {
        if (strcmp(name, "getMainLooper") == 0 || strcmp(name, "myLooper") == 0) {
            if (!g_looper_obj) { g_looper_obj = alloc_obj_locked(OBJ_STUB, "android/os/Looper", "main_looper"); pin_obj_locked(g_looper_obj); }
            res.l = g_looper_obj; return res;
        }
        if (strcmp(name, "getThread") == 0) {
            if (!g_looper_thread) { g_looper_thread = alloc_obj_locked(OBJ_STUB, "java/lang/Thread", "main_thr"); pin_obj_locked(g_looper_thread); }
            res.l = g_looper_thread; return res;
        }
        if (strcmp(name, "isCurrentThread") == 0) { res.z = 1; return res; }
        if (strcmp(name, "quit") == 0 || strcmp(name, "quitSafely") == 0 ||
            strcmp(name, "prepare") == 0 || strcmp(name, "loop") == 0) { return res; }
    }
    if (strcmp(cls, "android/os/Handler") == 0) {
        if (strcmp(name, "obtainMessage") == 0 || strcmp(name, "obtain") == 0) {
            void *mo = alloc_obj_locked(OBJ_STUB, "android/os/Message", "msg");
            JObj *mobj = get_obj(mo);
            obj_set_ref_locked(mobj, "target", target);
            if (nargs >= 1) obj_set_u64_locked(mobj, "what", (uint64_t)args[0].i);
            if (nargs >= 2) obj_set_ref_locked(mobj, "obj", args[nargs - 1].l);
            if (nargs >= 3) {
                obj_set_u64_locked(mobj, "arg1", (uint64_t)args[1].i);
                obj_set_u64_locked(mobj, "arg2", (uint64_t)args[2].i);
            }
            res.l = mo; return res;
        }
        if (strcmp(name, "getLooper") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "looper");
            if (k) { res.l = (void *)(uintptr_t)k->val; ref_inc_locked(res.l); }
            else res.l = alloc_obj_locked(OBJ_STUB, "android/os/Looper", "looper");
            return res;
        }
        if (strcmp(name, "sendMessage") == 0 || strcmp(name, "sendMessageDelayed") == 0 ||
            strcmp(name, "sendMessageAtTime") == 0 || strcmp(name, "sendMessageAtFrontOfQueue") == 0) {
            if (nargs >= 1) looper_enqueue(LOOP_MSG, args[0].l);
            res.z = 1; return res;
        }
        if (strcmp(name, "post") == 0 || strcmp(name, "postDelayed") == 0 ||
            strcmp(name, "postAtTime") == 0 || strcmp(name, "postAtFrontOfQueue") == 0) {
            if (nargs >= 1) looper_enqueue(LOOP_RUN, args[0].l);
            res.z = 1; return res;
        }
        if (strcmp(name, "sendEmptyMessage") == 0 || strcmp(name, "sendEmptyMessageDelayed") == 0 ||
            strcmp(name, "sendEmptyMessageAtTime") == 0 || strcmp(name, "hasMessages") == 0) {
            res.z = (strcmp(name, "hasMessages") == 0) ? 0 : 1; return res;
        }
        if (strcmp(name, "removeMessages") == 0 || strcmp(name, "removeCallbacks") == 0 ||
            strcmp(name, "removeCallbacksAndMessages") == 0 || strcmp(name, "handleMessage") == 0) {
            return res;
        }
    }
    if (strcmp(cls, "android/os/Message") == 0) {
        if (strcmp(name, "sendToTarget") == 0) {
            looper_enqueue(LOOP_MSG, target); return res;
        }
        if (strcmp(name, "obtain") == 0) {
            res.l = alloc_obj_locked(OBJ_STUB, "android/os/Message", "msg"); return res;
        }
        if (strcmp(name, "getTarget") == 0) { KVPair *k = obj_find_kv_locked(obj, "target"); res.l = k ? (void *)(uintptr_t)k->val : NULL; ref_inc_locked(res.l); return res; }
        if (strcmp(name, "getCallback") == 0) { KVPair *k = obj_find_kv_locked(obj, "callback"); res.l = k ? (void *)(uintptr_t)k->val : NULL; ref_inc_locked(res.l); return res; }
        if (strcmp(name, "getWhat") == 0) { KVPair *k = obj_find_kv_locked(obj, "what"); res.i = k ? (int32_t)k->val : 0; return res; }
        if (strcmp(name, "getObj") == 0) { KVPair *k = obj_find_kv_locked(obj, "obj"); res.l = k ? (void *)(uintptr_t)k->val : NULL; ref_inc_locked(res.l); return res; }
        if (strcmp(name, "getArg1") == 0) { KVPair *k = obj_find_kv_locked(obj, "arg1"); res.i = k ? (int32_t)k->val : 0; return res; }
        if (strcmp(name, "getArg2") == 0) { KVPair *k = obj_find_kv_locked(obj, "arg2"); res.i = k ? (int32_t)k->val : 0; return res; }
    }
    if (strcmp(cls, "android/view/Choreographer") == 0) {
        if (strcmp(name, "getInstance") == 0) {
            if (!g_choreo_obj) { g_choreo_obj = alloc_obj_locked(OBJ_STUB, "android/view/Choreographer", "choreo"); pin_obj_locked(g_choreo_obj); }
            res.l = g_choreo_obj; return res;
        }
        if (strcmp(name, "postFrameCallback") == 0 || strcmp(name, "postFrameCallbackDelayed") == 0) {
            if (nargs >= 1) {
                if (!args[0].l) dprintf(2, "[choreo] postFrameCallback(NULL)!\n");
                else looper_enqueue(LOOP_VSYNC, args[0].l);
            }
            return res;
        }
        if (strcmp(name, "removeFrameCallback") == 0) { return res; }
    }

    /* Display / AudioManager / MediaRouter / InputDevice / FMOD */
    if (strcmp(cls, "android/view/Display") == 0) {
        if (strcmp(name, "getDisplayId") == 0) { res.i = 0; return res; }
        if (strcmp(name, "getWidth") == 0) { res.i = g_disp_w; return res; }
        if (strcmp(name, "getHeight") == 0) { res.i = g_disp_h; return res; }
        if (strcmp(name, "getRefreshRate") == 0) { res.f = (g_target_fps > 0) ? (float)g_target_fps : 60.0f; return res; }
    }
    if (strcmp(cls, "android/media/AudioManager") == 0) {
        if (strcmp(name, "getProperty") == 0 && nargs >= 1) {
            JObj *k = get_obj(args[0].l);
            const char *ks = (k && k->utf8) ? k->utf8 : "";
            if (strstr(ks, "FRAMES_PER_BUFFER")) { res.l = mk_str_utf8_locked("512"); return res; }
            if (strstr(ks, "SAMPLE_RATE")) {
                const char *ar = getenv("UNAPK_ARATE");
                res.l = mk_str_utf8_locked((ar && *ar) ? ar : "48000");
                return res;
            }
            res.l = mk_str_utf8_locked(""); return res;
        }
    }
    if (strcmp(cls, "android/media/MediaRouter") == 0) {
        if (strcmp(name, "getSelectedRoute") == 0) { res.l = NULL; return res; }
    }
    if (strcmp(cls, "android/view/InputDevice") == 0) {
        if (strcmp(name, "getDeviceIds") == 0) { res.l = mk_array_locked("[I", 4, 0); return res; }
    }
    if (strcmp(name, "registerInputDeviceListener") == 0 || strcmp(name, "unregisterInputDeviceListener") == 0) {
        return res;
    }
    if (strcmp(cls, "org/fmod/FMODAudioDevice") == 0) {
        if (strcmp(name, "start") == 0 || strcmp(name, "stop") == 0 || strcmp(name, "close") == 0) { return res; }
        if (strcmp(name, "isInitialized") == 0) { res.z = 1; return res; }
    }
    if (strcmp(cls, "android/app/AlertDialog$Builder") == 0) {
        if ((strcmp(name, "setTitle") == 0 || strcmp(name, "setMessage") == 0) && nargs >= 1) {
            JObj *s = get_obj(args[0].l);
            dprintf(2, "[AlertDialog.%s] %s\n", name, (s && s->utf8) ? s->utf8 : "?");
        }
        if (strcmp(name, "create") == 0 || strcmp(name, "show") == 0) {
            res.l = alloc_obj_locked(OBJ_STUB, "android/app/AlertDialog", "dlg");
            return res;
        }
        ref_inc_locked(target);
        res.l = target;
        return res;
    }
    if (strcmp(name, "getClass") == 0) {
        res.l = intern_cls_locked(cls); return res;
    }
    if (strcmp(cls, "android/content/SharedPreferences") == 0 || strcmp(name, "getAll") == 0) {
        if (strcmp(name, "getAll") == 0) {
            res.l = alloc_obj_locked(OBJ_STUB, "java/util/HashMap", "prefsmap");
            return res;
        }
    }
    if (strcmp(name, "entrySet") == 0 || strcmp(name, "keySet") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "java/util/Set", "set"); return res;
    }
    if (strcmp(name, "iterator") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "java/util/Iterator", "it"); return res;
    }
    if (strcmp(name, "hasNext") == 0) { res.z = 0; return res; }
    if (strcmp(name, "getObbDirs") == 0) {
        void *arr = mk_array_locked("[Ljava/io/File;", 8, 1);
        JObj *ao = get_obj(arr);
        ((void **)ao->arr_data)[0] = alloc_obj_locked(OBJ_STUB, "java/io/File", g_obb_dir);
        res.l = arr; return res;
    }

    /* Context / Activity */
    if (strcmp(name, "getPackageName") == 0) { res.l = mk_str_utf8_locked(g_pkg); return res; }
    if (strcmp(name, "getPackageCodePath") == 0 || strcmp(name, "getPackageResourcePath") == 0) {
        res.l = mk_str_utf8_locked("/mnt/work/app/app.apk"); return res;
    }
    if (strcmp(name, "getApplicationContext") == 0 || strcmp(name, "getBaseContext") == 0) {
        res.l = target ? target : g_activity; return res;
    }
    if (strcmp(name, "getLocalClassName") == 0) { res.l = mk_str_utf8_locked("UnityPlayerActivity"); return res; }
    if (strcmp(name, "getPackageManager") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "android/content/pm/PackageManager", "pm"); return res;
    }
    if (strcmp(name, "getApplicationInfo") == 0) {
        void *r = alloc_obj_locked(OBJ_STUB, "android/content/pm/ApplicationInfo", "appinfo");
        JObj *o = get_obj(r);
        obj_take_ref_locked(o, "sourceDir", mk_str_utf8_locked("/mnt/work/app/app.apk"));
        obj_take_ref_locked(o, "publicSourceDir", mk_str_utf8_locked("/mnt/work/app/app.apk"));
        obj_take_ref_locked(o, "dataDir", mk_str_utf8_locked(g_data_dir));
        obj_take_ref_locked(o, "nativeLibraryDir", mk_str_utf8_locked("/mnt/work/app/lib"));
        obj_take_ref_locked(o, "packageName", mk_str_utf8_locked(g_pkg));
        void *sparr = mk_array_locked("[Ljava/lang/String;", 8, 0);
        obj_take_ref_locked(o, "splitPublicSourceDirs", sparr);
        obj_set_ref_locked(o, "splitSourceDirs", sparr);
        obj_take_ref_locked(o, "metaData", alloc_obj_locked(OBJ_STUB, "android/os/Bundle", "metaData"));
        res.l = r; return res;
    }
    if (strcmp(name, "getPackageInfo") == 0) {
        void *r = alloc_obj_locked(OBJ_STUB, "android/content/pm/PackageInfo", "pkginfo");
        JObj *o = get_obj(r);
        obj_take_ref_locked(o, "versionName", mk_str_utf8_locked(g_ver));
        obj_set_u64_locked(o, "versionCode", (uint64_t)g_ver_code);
        res.l = r; return res;
    }
    if (strcmp(name, "getActivityInfo") == 0) {
        void *r = alloc_obj_locked(OBJ_STUB, "android/content/pm/ActivityInfo", "actinfo");
        JObj *o = get_obj(r);
        obj_take_ref_locked(o, "name", mk_str_utf8_locked("com.unity3d.player.UnityPlayerActivity"));
        obj_take_ref_locked(o, "packageName", mk_str_utf8_locked(g_pkg));
        obj_take_ref_locked(o, "metaData", alloc_obj_locked(OBJ_STUB, "android/os/Bundle", "metaData"));
        obj_set_u64_locked(o, "launchMode", 2);
        obj_set_u64_locked(o, "screenOrientation", 1);
        obj_set_u64_locked(o, "configChanges", 0x3fb0);
        res.l = r; return res;
    }
    if (strcmp(name, "hasSystemFeature") == 0) { res.z = 1; return res; }
    if (strcmp(name, "getFilesDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_files_dir); return res; }
    if (strcmp(name, "getCacheDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_cache_dir); return res; }
    if (strcmp(name, "getCodeCacheDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_code_cache_dir); return res; }
    if (strcmp(name, "getDataDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_data_dir); return res; }
    if (strcmp(name, "getExternalFilesDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_files_dir); return res; }
    if (strcmp(name, "getExternalCacheDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_cache_dir); return res; }
    if (strcmp(name, "getObbDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_obb_dir); return res; }
    if (strcmp(name, "getDir") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/io/File", g_files_dir); return res; }
    if (strcmp(name, "getExternalStorageState") == 0) { res.l = mk_str_utf8_locked("mounted"); return res; }
    if (strcmp(name, "getAssets") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/content/res/AssetManager", "am"); return res; }
    if (strcmp(name, "getResources") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/content/res/Resources", "res"); return res; }
    if (strcmp(name, "getMainLooper") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/os/Looper", "looper"); return res; }
    if (strcmp(name, "getClassLoader") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "java/lang/ClassLoader", "cl"); return res; }
    if (strcmp(name, "getContentResolver") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/content/ContentResolver", "cr"); return res; }
    if (strcmp(name, "getIntent") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/content/Intent", "intent"); return res; }
    if (strcmp(name, "getWindow") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/view/Window", "win"); return res; }
    if (strcmp(name, "getWindowManager") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/view/WindowManager", "wm"); return res; }
    if (strcmp(name, "getDefaultDisplay") == 0 || strcmp(name, "getDisplay") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "android/view/Display", "disp"); return res;
    }
    if (strcmp(cls, "android/net/Uri") == 0 && strcmp(name, "encode") == 0 && nargs >= 1) {
        res.l = args[0].l; return res;
    }
    if (strcmp(name, "getSystemService") == 0) {
        JObj *sn = (nargs >= 1) ? get_obj(args[0].l) : NULL;
        const char *k = (sn && sn->utf8) ? sn->utf8 : "";
        const char *rcls = "java/lang/Object";
        if (strcmp(k, "audio") == 0) rcls = "android/media/AudioManager";
        else if (strcmp(k, "display") == 0) rcls = "android/hardware/display/DisplayManager";
        else if (strcmp(k, "media_router") == 0) rcls = "android/media/MediaRouter";
        else if (strcmp(k, "input") == 0) rcls = "android/hardware/input/InputManager";
        else if (strcmp(k, "window") == 0) rcls = "android/view/WindowManager";
        else if (strcmp(k, "connectivity") == 0) rcls = "android/net/ConnectivityManager";
        else if (strcmp(k, "location") == 0) rcls = "android/location/LocationManager";
        else if (strcmp(k, "power") == 0) rcls = "android/os/PowerManager";
        else if (strcmp(k, "vibrator") == 0) rcls = "android/os/Vibrator";
        res.l = alloc_obj_locked(OBJ_STUB, rcls, k); return res;
    }
    if (strcmp(name, "getSharedPreferences") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "android/content/SharedPreferences", "sp"); return res;
    }
    if (strcmp(name, "getDisplayMetrics") == 0) {
        void *r = alloc_obj_locked(OBJ_STUB, "android/util/DisplayMetrics", "dm");
        JObj *o = get_obj(r);
        obj_set_u64_locked(o, "widthPixels", (uint64_t)g_disp_w);
        obj_set_u64_locked(o, "heightPixels", (uint64_t)g_disp_h);
        obj_set_u64_locked(o, "densityDpi", 480);
        obj_set_f32_locked(o, "density", 3.0f);
        obj_set_f32_locked(o, "scaledDensity", 3.0f);
        obj_set_f32_locked(o, "xdpi", 480.0f);
        obj_set_f32_locked(o, "ydpi", 480.0f);
        res.l = r; return res;
    }
    if (strcmp(name, "getConfiguration") == 0) {
        void *r = alloc_obj_locked(OBJ_STUB, "android/content/res/Configuration", "cfg");
        JObj *o = get_obj(r);
        obj_set_u64_locked(o, "orientation", (uint64_t)((g_disp_w > g_disp_h) ? 2 : 1));
        obj_set_u64_locked(o, "densityDpi", 480);
        res.l = r; return res;
    }
    if (strcmp(name, "getMetrics") == 0 || strcmp(name, "getRealMetrics") == 0) {
        if (nargs >= 1) {
            JObj *dm = get_obj(args[0].l);
            obj_set_u64_locked(dm, "widthPixels", (uint64_t)g_disp_w);
            obj_set_u64_locked(dm, "heightPixels", (uint64_t)g_disp_h);
            obj_set_u64_locked(dm, "densityDpi", 480);
            obj_set_f32_locked(dm, "density", 3.0f);
            obj_set_f32_locked(dm, "scaledDensity", 3.0f);
            obj_set_f32_locked(dm, "xdpi", 480.0f);
            obj_set_f32_locked(dm, "ydpi", 480.0f);
        }
        return res;
    }
    if (strcmp(name, "getRefreshRate") == 0) { res.f = (g_target_fps > 0) ? (float)g_target_fps : 60.0f; return res; }
    if (strcmp(name, "getRotation") == 0) { res.i = 0; return res; }
    if (strcmp(name, "checkCallingOrSelfPermission") == 0 || strcmp(name, "checkSelfPermission") == 0) {
        res.i = 0; return res;
    }
    if (strcmp(name, "getExtras") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/os/Bundle", "extras"); return res; }
    if (strcmp(name, "getString") == 0) { res.l = mk_str_utf8_locked(""); return res; }
    if (strcmp(name, "getIntExtra") == 0 && nargs >= 2) { res.i = args[1].i; return res; }
    if (strcmp(name, "getBooleanExtra") == 0 && nargs >= 2) { res.z = args[1].z; return res; }
    if (strcmp(name, "getStringExtra") == 0) { res.l = NULL; return res; }
    if (strcmp(name, "getBoolean") == 0 && nargs >= 2) { res.z = args[1].z; return res; }
    if (strcmp(name, "getInt") == 0 && nargs >= 2) { res.i = args[1].i; return res; }
    if (strcmp(name, "getName") == 0) { res.l = mk_str_utf8_locked(cls); return res; }
    if (strcmp(name, "toString") == 0) {
        if (obj && obj->kind == OBJ_STR) { ref_inc_locked(target); res.l = target; return res; }
        res.l = mk_str_utf8_locked(cls); return res;
    }

    /* Reflection / Class / Thread / ReflectionHelper */
    if (strcmp(cls, "com/unity3d/player/ReflectionHelper") == 0) {
        if ((strcmp(name, "getMethodID") == 0 || strcmp(name, "getFieldID") == 0) && nargs >= 3) {
            JObj *cobj = get_obj(args[0].l);
            JObj *nobj = get_obj(args[1].l);
            JObj *sobj = get_obj(args[2].l);
            const char *dcls = (cobj && cobj->cls) ? cobj->cls : "java/lang/Object";
            const char *mn = (nobj && nobj->utf8) ? nobj->utf8 : "";
            const char *sg = (sobj && sobj->utf8) ? sobj->utf8 : "()V";
            int is_st = (nargs >= 4 && args[3].z) ? 1 : 0;
            if (strcmp(name, "getMethodID") == 0) {
                void *mo = mk_method_obj_locked(dcls, mn, sg);
                /* Ensure mid carries is_static if requested */
                void *mid = intern_id_locked(dcls, mn, sg, is_st);
                obj_set_u64_locked(get_obj(mo), "mid", (uint64_t)(uintptr_t)mid);
                res.l = mo;
            } else {
                res.l = mk_field_obj_locked(dcls, mn, sg, is_st);
            }
            return res;
        }
        if (strcmp(name, "getConstructorID") == 0 && nargs >= 2) {
            JObj *cobj = get_obj(args[0].l);
            JObj *sobj = get_obj(args[1].l);
            const char *dcls = (cobj && cobj->cls) ? cobj->cls : "java/lang/Object";
            const char *sg = (sobj && sobj->utf8) ? sobj->utf8 : "()V";
            void *co = mk_method_obj_locked(dcls, "<init>", sg);
            JObj *o = get_obj(co);
            free(o->cls);
            o->cls = strdup("java/lang/reflect/Constructor");
            res.l = co; return res;
        }
        if (strcmp(name, "newProxyInstance") == 0) {
            void *px = alloc_obj_locked(OBJ_STUB, "com/unity3d/player/ReflectionHelper$1", "rhproxy");
            if (nargs >= 1) obj_set_u64_locked(get_obj(px), "rh_ptr", (uint64_t)(uint32_t)args[0].i);
            res.l = px; return res;
        }
    }
    if (strcmp(cls, "com/prime31/EtceteraPlugin") == 0) {
        if (strcmp(name, "instance") == 0) {
            res.l = alloc_obj_locked(OBJ_STUB, "com/prime31/EtceteraPlugin", "etc"); return res;
        }
        if (strstr(name, "Alert") != NULL || strstr(name, "Dialog") != NULL || strstr(name, "alert") != NULL) {
            JObj *s0 = (nargs >= 1) ? get_obj(args[0].l) : NULL;
            JObj *s1 = (nargs >= 2) ? get_obj(args[1].l) : NULL;
            JObj *s2 = (nargs >= 3) ? get_obj(args[2].l) : NULL;
            JObj *s3 = (nargs >= 4) ? get_obj(args[3].l) : NULL;
            const char *t = (s0 && s0->utf8) ? s0->utf8 : "Alert";
            const char *m = (s1 && s1->utf8) ? s1->utf8 : "";
            const char *p = (s2 && s2->utf8 && s2->utf8[0]) ? s2->utf8 : "OK";
            const char *n = (s3 && s3->utf8) ? s3->utf8 : "";
            dprintf(2, "[Etcetera.%s] title=%s msg=%s pos=%s neg=%s\n", name, t, m, p, n);
            char jt[192], jm[512], jp[64], jn[64];
            json_escape_str(t, jt, sizeof(jt));
            json_escape_str(m, jm, sizeof(jm));
            json_escape_str(p, jp, sizeof(jp));
            json_escape_str(n, jn, sizeof(jn));
            input_send_json("{\"t\":\"alert\",\"title\":\"%s\",\"msg\":\"%s\",\"pos\":\"%s\",\"neg\":\"%s\"}", jt, jm, jp, jn);
            return res;
        }
        return res;
    }
    if (strstr(cls, "MobileAds") != NULL || strcmp(name, "setSystemUiVisibility") == 0 ||
        strcmp(name, "setOnSystemUiVisibilityChangeListener") == 0 || strcmp(name, "setRequestedOrientation") == 0) {
        return res;
    }
    if (strcmp(name, "getSystemUiVisibility") == 0 || strcmp(name, "containsKey") == 0 ||
        strcmp(name, "isLoaded") == 0) { res.i = 0; return res; }
    if (strcmp(name, "putString") == 0) { return res; }
    if (strcmp(name, "runOnUiThread") == 0 && nargs >= 1) {
        looper_enqueue(LOOP_RUN, args[0].l); return res;
    }
    if (strstr(cls, "AdRequest$Builder") != NULL) {
        if (strcmp(name, "build") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "com/google/android/gms/ads/AdRequest", "adreq"); return res; }
        ref_inc_locked(target); res.l = target; return res;
    }
    if (strstr(cls, "RewardBasedVideo") != NULL) { return res; }
    if (strcmp(cls, "java/lang/Class") == 0) {
        if (strcmp(name, "forName") == 0 && nargs >= 1) {
            JObj *s = get_obj(args[0].l);
            char buf[256];
            const char *src = (s && s->utf8) ? s->utf8 : "java/lang/Object";
            if (strstr(src, "WebRequest") || strstr(src, "WWW") || strstr(src, "Http")) {
                dprintf(2, "[forName] %s\n", src);
            }
            size_t len = strlen(src);
            if (len >= sizeof(buf)) len = sizeof(buf) - 1;
            for (size_t i = 0; i < len; i++) buf[i] = (src[i] == '.') ? '/' : src[i];
            buf[len] = 0;
            res.l = intern_cls_locked(buf); return res;
        }
        if (strcmp(name, "getName") == 0) {
            res.l = mk_str_utf8_locked(obj ? obj->cls : "java/lang/Object"); return res;
        }
    }
    if (strcmp(cls, "java/lang/reflect/Field") == 0) {
        if (strcmp(name, "getDeclaringClass") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "decl");
            res.l = k ? (void *)(uintptr_t)k->val : intern_cls_locked("java/lang/Object"); return res;
        }
        if (strcmp(name, "getName") == 0) {
            KVPair *k = obj_find_kv_locked(obj, "name");
            res.l = k ? (void *)(uintptr_t)k->val : mk_str_utf8_locked(""); return res;
        }
    }
    if (strcmp(cls, "android/hardware/display/DisplayManager") == 0 &&
        (strcmp(name, "registerDisplayListener") == 0 || strcmp(name, "unregisterDisplayListener") == 0)) {
        return res;
    }
    if (strcmp(cls, "android/media/AudioManager") == 0 && strcmp(name, "isBluetoothA2dpOn") == 0) {
        res.z = 0; return res;
    }
    if (strcmp(cls, "android/content/Intent") == 0 && strcmp(name, "setPackage") == 0) {
        ref_inc_locked(target); res.l = target; return res;
    }
    if (strcmp(name, "bindService") == 0) { res.z = 0; return res; }
    if (strcmp(name, "unbindService") == 0 || strcmp(name, "setFlags") == 0 || strcmp(name, "clearFlags") == 0 ||
        strcmp(name, "setBackgroundDrawable") == 0 || strcmp(name, "setIndeterminate") == 0 ||
        strcmp(name, "setVisibility") == 0 || strcmp(name, "setContentView") == 0 ||
        strcmp(name, "setCancelable") == 0 || strcmp(name, "setCanceledOnTouchOutside") == 0 ||
        strcmp(name, "show") == 0 || strcmp(name, "dismiss") == 0) {
        return res;
    }
    if (strcmp(name, "requestFeature") == 0) { res.z = 1; return res; }
    if (strcmp(name, "getAttributes") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/view/WindowManager$LayoutParams", "lp"); return res; }
    if (strcmp(name, "getDecorView") == 0) { res.l = alloc_obj_locked(OBJ_STUB, "android/view/View", "decor"); return res; }
    if (strcmp(name, "hasVibrator") == 0) { res.z = 0; return res; }
    if (strcmp(name, "getInstallerPackageName") == 0) { res.l = mk_str_utf8_locked(""); return res; }
    if (strcmp(cls, "java/lang/Thread") == 0 && strcmp(name, "currentThread") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "java/lang/Thread", "thr"); return res;
    }
    if (strcmp(name, "getContextClassLoader") == 0) {
        res.l = alloc_obj_locked(OBJ_STUB, "java/lang/ClassLoader", "cl"); return res;
    }

    /* Fallback logging */
    log_miss_locked("M", cls, name, m->sig);
    /* Return an empty stub for Object-returning methods so Java callers don't get unexpected NULL unless nullable */
    const char *rp = strstr(m->sig, ")");
    if (rp && (rp[1] == 'L' || rp[1] == '[')) {
        if (rp[1] == 'L' && strncmp(rp + 2, "java/lang/String;", 17) == 0)
            res.l = mk_str_utf8_locked("");
    }
    return res;
}

static jvalue dispatch_field_get_locked(void *target, void *fid) {
    jvalue res;
    res.u = 0;
    JMemberID *f = get_id(fid);
    if (!f) return res;
    JObj *obj = get_obj(target);
    const char *cls = (obj && obj->kind == OBJ_STUB) ? obj->cls : f->cls;
    const char *name = f->name;

    KVPair *kv = obj_find_kv_locked(obj, name);
    if (kv) {
        if (kv->is_float) res.f = kv->fval;
        else {
            res.u = kv->val;
            if (kv->is_ref) ref_inc_locked(res.l);
        }
        return res;
    }
    if (strcmp(cls, "com/unity3d/player/UnityPlayer") == 0 && strcmp(name, "currentActivity") == 0) {
        res.l = g_activity; return res;
    }
    if (strcmp(cls, "android/os/Build") == 0) {
        if (strcmp(name, "CPU_ABI") == 0) { res.l = mk_str_utf8_locked("arm64-v8a"); return res; }
        if (strcmp(name, "CPU_ABI2") == 0) { res.l = mk_str_utf8_locked("armeabi-v7a"); return res; }
        if (strcmp(name, "SUPPORTED_ABIS") == 0) {
            void *arr = mk_array_locked("[Ljava/lang/String;", 8, 1);
            JObj *ao = get_obj(arr);
            ((void **)ao->arr_data)[0] = mk_str_utf8_locked("arm64-v8a");
            res.l = arr; return res;
        }
        if (strcmp(name, "MODEL") == 0) { res.l = mk_str_utf8_locked("Pixel"); return res; }
        if (strcmp(name, "MANUFACTURER") == 0) { res.l = mk_str_utf8_locked("Google"); return res; }
        if (strcmp(name, "DEVICE") == 0 || strcmp(name, "PRODUCT") == 0 || strcmp(name, "HARDWARE") == 0) {
            res.l = mk_str_utf8_locked("unkernel"); return res;
        }
        if (strcmp(name, "FINGERPRINT") == 0) { res.l = mk_str_utf8_locked("google/unkernel/unkernel:9/PQ3A/1:user/release-keys"); return res; }
        if (strcmp(name, "ID") == 0) { res.l = mk_str_utf8_locked("PQ3A"); return res; }
        if (strcmp(name, "TAGS") == 0) { res.l = mk_str_utf8_locked("release-keys"); return res; }
    }
    if (strstr(cls, "Build$VERSION") != NULL) {
        if (strcmp(name, "SDK_INT") == 0) { res.i = 28; return res; }
        if (strcmp(name, "RELEASE") == 0) { res.l = mk_str_utf8_locked("9"); return res; }
        if (strcmp(name, "INCREMENTAL") == 0) { res.l = mk_str_utf8_locked("1"); return res; }
    }
    if (strcmp(cls, "android/content/pm/PackageManager") == 0) {
        if (strcmp(name, "GET_META_DATA") == 0) { res.i = 128; return res; }
        if (strcmp(name, "GET_ACTIVITIES") == 0) { res.i = 1; return res; }
        if (strcmp(name, "PERMISSION_GRANTED") == 0) { res.i = 0; return res; }
        if (strcmp(name, "FEATURE_AUDIO_LOW_LATENCY") == 0) { res.l = mk_str_utf8_locked("android.hardware.audio.low_latency"); return res; }
    }
    if (strcmp(cls, "android/media/AudioManager") == 0) {
        if (strcmp(name, "PROPERTY_OUTPUT_FRAMES_PER_BUFFER") == 0) { res.l = mk_str_utf8_locked("android.media.property.OUTPUT_FRAMES_PER_BUFFER"); return res; }
        if (strcmp(name, "PROPERTY_OUTPUT_SAMPLE_RATE") == 0) { res.l = mk_str_utf8_locked("android.media.property.OUTPUT_SAMPLE_RATE"); return res; }
    }
    if (strcmp(cls, "android/media/MediaRouter") == 0) {
        if (strcmp(name, "ROUTE_TYPE_LIVE_VIDEO") == 0) { res.i = 2; return res; }
    }
    if (strstr(cls, "Settings$Secure") != NULL) {
        if (strcmp(name, "ANDROID_ID") == 0) { res.l = mk_str_utf8_locked("android_id"); return res; }
    }
    if (strstr(cls, "Context") != NULL) {
        if (strcmp(name, "MODE_PRIVATE") == 0) { res.i = 0; return res; }
        if (strcmp(name, "LOCATION_SERVICE") == 0) { res.l = mk_str_utf8_locked("location"); return res; }
        if (strcmp(name, "DISPLAY_SERVICE") == 0) { res.l = mk_str_utf8_locked("display"); return res; }
        if (strcmp(name, "CONNECTIVITY_SERVICE") == 0) { res.l = mk_str_utf8_locked("connectivity"); return res; }
        if (strcmp(name, "AUDIO_SERVICE") == 0) { res.l = mk_str_utf8_locked("audio"); return res; }
        if (strcmp(name, "MEDIA_ROUTER_SERVICE") == 0) { res.l = mk_str_utf8_locked("media_router"); return res; }
        if (strcmp(name, "INPUT_SERVICE") == 0) { res.l = mk_str_utf8_locked("input"); return res; }
        if (strcmp(name, "VIBRATOR_SERVICE") == 0) { res.l = mk_str_utf8_locked("vibrator"); return res; }
        if (strcmp(name, "BIND_AUTO_CREATE") == 0) { res.i = 1; return res; }
    }
    if (strcmp(cls, "android/content/DialogInterface") == 0) {
        if (strcmp(name, "BUTTON_POSITIVE") == 0) { res.i = -1; return res; }
        if (strcmp(name, "BUTTON_NEGATIVE") == 0) { res.i = -2; return res; }
        if (strcmp(name, "BUTTON_NEUTRAL") == 0) { res.i = -3; return res; }
    }
    if (strcmp(cls, "android/os/Environment") == 0) {
        if (strcmp(name, "MEDIA_MOUNTED") == 0) { res.l = mk_str_utf8_locked("mounted"); return res; }
    }
    if (strcmp(cls, "android/view/Gravity") == 0) {
        if (strcmp(name, "TOP") == 0) { res.i = 48; return res; }
        if (strcmp(name, "LEFT") == 0) { res.i = 3; return res; }
    }
    if (strcmp(cls, "android/graphics/Color") == 0 && strcmp(name, "TRANSPARENT") == 0) {
        res.i = 0; return res;
    }
    if (strcmp(cls, "android/view/WindowManager$LayoutParams") == 0) {
        if (strcmp(name, "FLAG_DIM_BEHIND") == 0) { res.i = 2; return res; }
        if (strcmp(name, "FLAG_NOT_FOCUSABLE") == 0) { res.i = 8; return res; }
    }
    if (strcmp(cls, "android/view/Window") == 0 && strcmp(name, "FEATURE_NO_TITLE") == 0) {
        res.i = 1; return res;
    }
    if (strcmp(cls, "android/view/View") == 0 && strcmp(name, "VISIBLE") == 0) {
        res.i = 0; return res;
    }
    if (strcmp(cls, "android/R$attr") == 0) {
        res.i = 0; return res;
    }
    log_miss_locked("F", cls, name, f->sig);
    return res;
}

/* Dispatch helpers cleanly typed by return register */
#define DEF_CALL_OBJ_FNS(kind, rty, rfield, cast) \
static rty jni_Call##kind##MethodV(void *env, void *obj, void *mid, va_list ap) { \
    (void)env; jvalue args[16]; lock(); JMemberID *m = get_id(mid); \
    int n = unpack_va(m ? m->sig : "()", ap, args, 16); \
    jvalue r = dispatch_method_locked(obj, mid, args, n); unlock(); return cast(r.rfield); \
} \
static rty jni_Call##kind##Method(void *env, void *obj, void *mid, ...) { \
    va_list ap; va_start(ap, mid); rty r = jni_Call##kind##MethodV(env, obj, mid, ap); va_end(ap); return r; \
} \
static rty jni_Call##kind##MethodA(void *env, void *obj, void *mid, const jvalue *args) { \
    (void)env; lock(); jvalue r = dispatch_method_locked(obj, mid, args, 16); unlock(); return cast(r.rfield); \
} \
static rty jni_CallStatic##kind##MethodV(void *env, void *cls, void *mid, va_list ap) { \
    (void)env; jvalue args[16]; lock(); JMemberID *m = get_id(mid); \
    int n = unpack_va(m ? m->sig : "()", ap, args, 16); \
    jvalue r = dispatch_method_locked(cls, mid, args, n); unlock(); return cast(r.rfield); \
} \
static rty jni_CallStatic##kind##Method(void *env, void *cls, void *mid, ...) { \
    va_list ap; va_start(ap, mid); rty r = jni_CallStatic##kind##MethodV(env, cls, mid, ap); va_end(ap); return r; \
} \
static rty jni_CallStatic##kind##MethodA(void *env, void *cls, void *mid, const jvalue *args) { \
    (void)env; lock(); jvalue r = dispatch_method_locked(cls, mid, args, 16); unlock(); return cast(r.rfield); \
}

static void *jni_CallObjectMethodV(void *env, void *obj, void *mid, va_list ap) {
    (void)env; jvalue args[16]; lock(); JMemberID *m = get_id(mid);
    int n = unpack_va(m ? m->sig : "()", ap, args, 16);
    jvalue r = dispatch_method_locked(obj, mid, args, n); lf_track_locked(r.l); unlock(); return r.l;
}
static void *jni_CallObjectMethod(void *env, void *obj, void *mid, ...) {
    va_list ap; va_start(ap, mid); void *r = jni_CallObjectMethodV(env, obj, mid, ap); va_end(ap); return r;
}
static void *jni_CallObjectMethodA(void *env, void *obj, void *mid, const jvalue *args) {
    (void)env; lock(); jvalue r = dispatch_method_locked(obj, mid, args, 16); lf_track_locked(r.l); unlock(); return r.l;
}
static void *jni_CallStaticObjectMethodV(void *env, void *cls, void *mid, va_list ap) {
    (void)env; jvalue args[16]; lock(); JMemberID *m = get_id(mid);
    int n = unpack_va(m ? m->sig : "()", ap, args, 16);
    jvalue r = dispatch_method_locked(cls, mid, args, n); lf_track_locked(r.l); unlock(); return r.l;
}
static void *jni_CallStaticObjectMethod(void *env, void *cls, void *mid, ...) {
    va_list ap; va_start(ap, mid); void *r = jni_CallStaticObjectMethodV(env, cls, mid, ap); va_end(ap); return r;
}
static void *jni_CallStaticObjectMethodA(void *env, void *cls, void *mid, const jvalue *args) {
    (void)env; lock(); jvalue r = dispatch_method_locked(cls, mid, args, 16); lf_track_locked(r.l); unlock(); return r.l;
}
DEF_CALL_OBJ_FNS(Boolean, uint8_t, z, (uint8_t))
DEF_CALL_OBJ_FNS(Byte, int8_t, b, (int8_t))
DEF_CALL_OBJ_FNS(Char, uint16_t, c, (uint16_t))
DEF_CALL_OBJ_FNS(Short, int16_t, s, (int16_t))
DEF_CALL_OBJ_FNS(Int, int32_t, i, (int32_t))
DEF_CALL_OBJ_FNS(Long, int64_t, j, (int64_t))
DEF_CALL_OBJ_FNS(Float, float, f, (float))
DEF_CALL_OBJ_FNS(Double, double, d, (double))

static void jni_CallVoidMethodV(void *env, void *obj, void *mid, va_list ap) {
    (void)env; jvalue args[16]; lock(); JMemberID *m = get_id(mid);
    int n = unpack_va(m ? m->sig : "()", ap, args, 16);
    dispatch_method_locked(obj, mid, args, n); unlock();
}
static void jni_CallVoidMethod(void *env, void *obj, void *mid, ...) {
    va_list ap; va_start(ap, mid); jni_CallVoidMethodV(env, obj, mid, ap); va_end(ap);
}
static void jni_CallVoidMethodA(void *env, void *obj, void *mid, const jvalue *args) {
    (void)env; lock(); dispatch_method_locked(obj, mid, args, 16); unlock();
}
static void jni_CallStaticVoidMethodV(void *env, void *cls, void *mid, va_list ap) {
    (void)env; jvalue args[16]; lock(); JMemberID *m = get_id(mid);
    int n = unpack_va(m ? m->sig : "()", ap, args, 16);
    dispatch_method_locked(cls, mid, args, n); unlock();
}
static void jni_CallStaticVoidMethod(void *env, void *cls, void *mid, ...) {
    va_list ap; va_start(ap, mid); jni_CallStaticVoidMethodV(env, cls, mid, ap); va_end(ap);
}
static void jni_CallStaticVoidMethodA(void *env, void *cls, void *mid, const jvalue *args) {
    (void)env; lock(); dispatch_method_locked(cls, mid, args, 16); unlock();
}

static void *jni_NewObjectV(void *env, void *cls, void *mid, va_list ap) {
    void *obj = jni_AllocObject(env, cls);
    jni_CallVoidMethodV(env, obj, mid, ap);
    return obj;
}
static void *jni_NewObject(void *env, void *cls, void *mid, ...) {
    va_list ap; va_start(ap, mid); void *o = jni_NewObjectV(env, cls, mid, ap); va_end(ap); return o;
}
static void *jni_NewObjectA(void *env, void *cls, void *mid, const jvalue *args) {
    void *obj = jni_AllocObject(env, cls);
    jni_CallVoidMethodA(env, obj, mid, args);
    return obj;
}

#define DEF_FIELD_FNS(kind, rty, rfield, cast) \
static rty jni_Get##kind##Field(void *env, void *obj, void *fid) { \
    (void)env; lock(); jvalue r = dispatch_field_get_locked(obj, fid); unlock(); return cast(r.rfield); \
} \
static rty jni_GetStatic##kind##Field(void *env, void *cls, void *fid) { \
    (void)env; lock(); jvalue r = dispatch_field_get_locked(cls, fid); unlock(); return cast(r.rfield); \
}

static void *jni_GetObjectField(void *env, void *obj, void *fid) {
    (void)env; lock(); jvalue r = dispatch_field_get_locked(obj, fid); lf_track_locked(r.l); unlock(); return r.l;
}
static void *jni_GetStaticObjectField(void *env, void *cls, void *fid) {
    (void)env; lock(); jvalue r = dispatch_field_get_locked(cls, fid); lf_track_locked(r.l); unlock(); return r.l;
}
DEF_FIELD_FNS(Boolean, uint8_t, z, (uint8_t))
DEF_FIELD_FNS(Byte, int8_t, b, (int8_t))
DEF_FIELD_FNS(Char, uint16_t, c, (uint16_t))
DEF_FIELD_FNS(Short, int16_t, s, (int16_t))
DEF_FIELD_FNS(Int, int32_t, i, (int32_t))
DEF_FIELD_FNS(Long, int64_t, j, (int64_t))
DEF_FIELD_FNS(Float, float, f, (float))
DEF_FIELD_FNS(Double, double, d, (double))

/* String functions */
static void *jni_NewString(void *env, const uint16_t *u, int32_t len) {
    (void)env; lock(); void *r = mk_str_utf16_locked(u, (size_t)len); lf_track_locked(r); unlock(); return r;
}
static int32_t jni_GetStringLength(void *env, void *s) {
    (void)env; lock(); JObj *o = get_obj(s); if (o && o->kind == OBJ_STR) ensure_utf16_locked(o); int32_t r = (o && o->kind == OBJ_STR) ? (int32_t)o->u16_len : 0; unlock(); return r;
}
static const uint16_t empty_u16[1] = {0};
static const uint16_t *jni_GetStringChars(void *env, void *s, uint8_t *isCopy) {
    (void)env; if (isCopy) *isCopy = 0; lock(); JObj *o = get_obj(s); ensure_utf16_locked(o); const uint16_t *r = (o && o->utf16) ? o->utf16 : empty_u16; unlock(); return r;
}
static void jni_ReleaseStringChars(void *env, void *s, const uint16_t *c) { (void)env; (void)s; (void)c; }
static void *jni_NewStringUTF(void *env, const char *s) {
    (void)env; lock(); void *r = mk_str_utf8_locked(s); lf_track_locked(r); unlock(); return r;
}
static int32_t jni_GetStringUTFLength(void *env, void *s) {
    (void)env; lock(); JObj *o = get_obj(s); int32_t r = (o && o->utf8) ? (int32_t)strlen(o->utf8) : 0; unlock(); return r;
}
static const char *jni_GetStringUTFChars(void *env, void *s, uint8_t *isCopy) {
    (void)env; if (isCopy) *isCopy = 0; lock(); JObj *o = get_obj(s); const char *r = (o && o->utf8) ? o->utf8 : ""; unlock(); return r;
}
static void jni_ReleaseStringUTFChars(void *env, void *s, const char *c) { (void)env; (void)s; (void)c; }
static void jni_GetStringRegion(void *env, void *s, int32_t start, int32_t len, uint16_t *buf) {
    (void)env; lock(); JObj *o = get_obj(s);
    ensure_utf16_locked(o);
    if (o && o->utf16 && buf && start >= 0 && len > 0 && (size_t)(start + len) <= o->u16_len)
        memcpy(buf, o->utf16 + start, (size_t)len * 2);
    unlock();
}
static void jni_GetStringUTFRegion(void *env, void *s, int32_t start, int32_t len, char *buf) {
    (void)env; lock(); JObj *o = get_obj(s);
    if (o && o->utf8 && buf && start >= 0 && len > 0) {
        size_t sl = strlen(o->utf8);
        if ((size_t)(start + len) <= sl) memcpy(buf, o->utf8 + start, (size_t)len);
    }
    unlock();
}

/* Arrays */
static int32_t jni_GetArrayLength(void *env, void *a) {
    (void)env; lock(); JObj *o = get_obj(a); int32_t r = (o && o->kind == OBJ_ARRAY) ? (int32_t)o->arr_len : 0; unlock(); return r;
}
static void *jni_NewObjectArray(void *env, int32_t len, void *cls, void *init) {
    (void)env; lock();
    JObj *c = get_obj(cls);
    char ac[256];
    const char *cn = c ? c->cls : "java/lang/Object";
    if (cn[0] == '[') snprintf(ac, sizeof(ac), "[%s", cn);
    else snprintf(ac, sizeof(ac), "[L%s;", cn);
    void *ref = mk_array_locked(ac, 8, (size_t)len);
    JObj *o = get_obj(ref);
    if (o && o->arr_data) {
        for (int32_t i = 0; i < len; i++) {
            ((void **)o->arr_data)[i] = init;
            if (init) ref_inc_locked(init);
        }
    }
    lf_track_locked(ref);
    unlock(); return ref;
}
static void *jni_GetObjectArrayElement(void *env, void *a, int32_t idx) {
    (void)env; lock(); JObj *o = get_obj(a);
    void *r = (o && o->kind == OBJ_ARRAY && idx >= 0 && (size_t)idx < o->arr_len) ? ((void **)o->arr_data)[idx] : NULL;
    if (r) { ref_inc_locked(r); lf_track_locked(r); }
    unlock(); return r;
}
static void jni_SetObjectArrayElement(void *env, void *a, int32_t idx, void *val) {
    (void)env; lock(); JObj *o = get_obj(a);
    if (o && o->kind == OBJ_ARRAY && idx >= 0 && (size_t)idx < o->arr_len) {
        void *old = ((void **)o->arr_data)[idx];
        if (val) ref_inc_locked(val);
        ((void **)o->arr_data)[idx] = val;
        if (old) ref_dec_locked(old);
    }
    unlock();
}

#define DEF_PRIM_ARRAY(name, esz, ctype) \
static void *jni_New##name##Array(void *env, int32_t len) { \
    (void)env; lock(); void *r = mk_array_locked("[" #name, esz, (size_t)len); lf_track_locked(r); unlock(); return r; \
} \
static ctype *jni_Get##name##ArrayElements(void *env, void *a, uint8_t *isCopy) { \
    (void)env; if (isCopy) *isCopy = 0; lock(); JObj *o = get_obj(a); ctype *r = o ? (ctype *)o->arr_data : NULL; unlock(); return r; \
} \
static void jni_Release##name##ArrayElements(void *env, void *a, ctype *elems, int32_t mode) { \
    (void)env; (void)a; (void)elems; (void)mode; \
} \
static void jni_Get##name##ArrayRegion(void *env, void *a, int32_t start, int32_t len, ctype *buf) { \
    (void)env; lock(); JObj *o = get_obj(a); \
    if (o && o->arr_data && buf && start >= 0 && len > 0 && (size_t)(start + len) <= o->arr_len) \
        memcpy(buf, o->arr_data + (size_t)start * esz, (size_t)len * esz); \
    unlock(); \
} \
static void jni_Set##name##ArrayRegion(void *env, void *a, int32_t start, int32_t len, const ctype *buf) { \
    (void)env; lock(); JObj *o = get_obj(a); \
    if (o && o->arr_data && buf && start >= 0 && len > 0 && (size_t)(start + len) <= o->arr_len) \
        memcpy(o->arr_data + (size_t)start * esz, buf, (size_t)len * esz); \
    unlock(); \
}

DEF_PRIM_ARRAY(Boolean, 1, uint8_t)
DEF_PRIM_ARRAY(Byte, 1, int8_t)
DEF_PRIM_ARRAY(Char, 2, uint16_t)
DEF_PRIM_ARRAY(Short, 2, int16_t)
DEF_PRIM_ARRAY(Int, 4, int32_t)
DEF_PRIM_ARRAY(Long, 8, int64_t)
DEF_PRIM_ARRAY(Float, 4, float)
DEF_PRIM_ARRAY(Double, 8, double)

static int jni_RegisterNatives(void *env, void *cls, const JNINativeMethod *methods, int n) {
    (void)env;
    lock();
    JObj *c = get_obj(cls);
    const char *cname = c ? c->cls : "?";
    int is_up = (strcmp(cname, "com/unity3d/player/UnityPlayer") == 0);
    int is_jb = (strcmp(cname, "bitter/jnibridge/JNIBridge") == 0);
    int is_uwr = (strcmp(cname, "com/unity3d/player/UnityWebRequest") == 0);
    dprintf(2, "[JNI] RegisterNatives %s (n=%d)\n", cname, n);
    for (int i = 0; i < n; i++) {
        if (is_up) {
            dprintf(2, "[JNI]   UnityPlayer.%s %s\n", methods[i].name, methods[i].sig ? methods[i].sig : "");
            if (strcmp(methods[i].name, "initJni") == 0) fn_initJni = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeRecreateGfxState") == 0) fn_nativeRecreateGfxState = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeRender") == 0) fn_nativeRender = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeResume") == 0) fn_nativeResume = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeFocusChanged") == 0) fn_nativeFocusChanged = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeInjectEvent") == 0) fn_nativeInjectEvent = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeDone") == 0) fn_nativeDone = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativePause") == 0) fn_nativePause = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeInitWebRequest") == 0) fn_nativeInitWebRequest = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeSetInputString") == 0) fn_nativeSetInputString = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeSoftInputClosed") == 0) fn_nativeSoftInputClosed = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeSoftInputCanceled") == 0 || strcmp(methods[i].name, "nativeSetInputCanceled") == 0) fn_nativeSoftInputCanceled = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeSoftInputLostFocus") == 0) fn_nativeSoftInputLostFocus = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "nativeUnitySendMessage") == 0) fn_nativeUnitySendMessage = methods[i].fnPtr;
        } else if (is_jb) {
            if (strcmp(methods[i].name, "invoke") == 0) fn_jniBridgeInvoke = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "delete") == 0) fn_jniBridgeDelete = methods[i].fnPtr;
        } else if (is_uwr) {
            if (strcmp(methods[i].name, "headerCallback") == 0) fn_uwrHeaderCb = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "uploadCallback") == 0) fn_uwrUploadCb = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "contentLengthCallback") == 0) fn_uwrContentLenCb = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "downloadCallback") == 0) fn_uwrDownloadCb = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "responseCodeCallback") == 0) fn_uwrRespCodeCb = methods[i].fnPtr;
            else if (strcmp(methods[i].name, "errorCallback") == 0) fn_uwrErrorCb = methods[i].fnPtr;
        }
    }
    unlock();
    return 0;
}

static int jni_GetJavaVM(void *env, void **pvm) { (void)env; if (pvm) *pvm = &g_java_vm; return 0; }
static void *jni_ExceptionOccurred(void *env) { (void)env; return NULL; }
static unsigned char jni_ExceptionCheck(void *env) { (void)env; return 0; }
static void *jni_GetDirectBufferAddress(void *env, void *buf) {
    (void)env; lock(); JObj *o = get_obj(buf); void *r = (o && o->arr_data) ? o->arr_data : NULL; unlock(); return r;
}
static int64_t jni_GetDirectBufferCapacity(void *env, void *buf) {
    (void)env; lock(); JObj *o = get_obj(buf); int64_t r = (o && o->arr_data) ? (int64_t)o->arr_len : -1; unlock(); return r;
}
static int jni_GetObjectRefType(void *env, void *obj) { (void)env; return obj ? 2 : 0; }

static void init_jni_tables(void) {
    pthread_mutex_init(jni_mtx, NULL);
    pthread_mutex_init(loop_mtx, NULL);
    pthread_cond_init(loop_cond, NULL);
    for (int i = 0; i < 300; i++) jni_slots[i] = (void *)jni_zero;
    for (int i = 0; i < 16; i++) vm_slots[i] = (void *)jni_zero;

    vm_slots[3] = (void *)vm_DestroyJavaVM;
    vm_slots[4] = (void *)vm_AttachCurrentThread;
    vm_slots[5] = (void *)vm_DetachCurrentThread;
    vm_slots[6] = (void *)vm_GetEnv;
    vm_slots[7] = (void *)vm_AttachCurrentThread;

    jni_slots[4] = (void *)jni_GetVersion;
    jni_slots[6] = (void *)jni_FindClass;
    jni_slots[7] = (void *)jni_FromReflectedMethod;
    jni_slots[8] = (void *)jni_FromReflectedField;
    jni_slots[9] = (void *)jni_ToReflectedMethod;
    jni_slots[10] = (void *)jni_GetSuperclass;
    jni_slots[11] = (void *)jni_IsAssignableFrom;
    jni_slots[12] = (void *)jni_ToReflectedField;
    jni_slots[15] = (void *)jni_ExceptionOccurred;
    jni_slots[19] = (void *)jni_PushLocalFrame;
    jni_slots[20] = (void *)jni_PopLocalFrame;
    jni_slots[21] = (void *)jni_NewGlobalRef;
    jni_slots[22] = (void *)jni_DeleteGlobalRef;
    jni_slots[23] = (void *)jni_DeleteLocalRef;
    jni_slots[24] = (void *)jni_IsSameObject;
    jni_slots[25] = (void *)jni_NewLocalRef;
    jni_slots[26] = (void *)jni_EnsureLocalCapacity;
    jni_slots[27] = (void *)jni_AllocObject;
    jni_slots[28] = (void *)jni_NewObject;
    jni_slots[29] = (void *)jni_NewObjectV;
    jni_slots[30] = (void *)jni_NewObjectA;
    jni_slots[31] = (void *)jni_GetObjectClass;
    jni_slots[32] = (void *)jni_IsInstanceOf;
    jni_slots[33] = (void *)jni_GetMethodID;

    jni_slots[34] = (void *)jni_CallObjectMethod;  jni_slots[35] = (void *)jni_CallObjectMethodV;  jni_slots[36] = (void *)jni_CallObjectMethodA;
    jni_slots[37] = (void *)jni_CallBooleanMethod; jni_slots[38] = (void *)jni_CallBooleanMethodV; jni_slots[39] = (void *)jni_CallBooleanMethodA;
    jni_slots[40] = (void *)jni_CallByteMethod;    jni_slots[41] = (void *)jni_CallByteMethodV;    jni_slots[42] = (void *)jni_CallByteMethodA;
    jni_slots[43] = (void *)jni_CallCharMethod;    jni_slots[44] = (void *)jni_CallCharMethodV;    jni_slots[45] = (void *)jni_CallCharMethodA;
    jni_slots[46] = (void *)jni_CallShortMethod;   jni_slots[47] = (void *)jni_CallShortMethodV;   jni_slots[48] = (void *)jni_CallShortMethodA;
    jni_slots[49] = (void *)jni_CallIntMethod;     jni_slots[50] = (void *)jni_CallIntMethodV;     jni_slots[51] = (void *)jni_CallIntMethodA;
    jni_slots[52] = (void *)jni_CallLongMethod;    jni_slots[53] = (void *)jni_CallLongMethodV;    jni_slots[54] = (void *)jni_CallLongMethodA;
    jni_slots[55] = (void *)jni_CallFloatMethod;   jni_slots[56] = (void *)jni_CallFloatMethodV;   jni_slots[57] = (void *)jni_CallFloatMethodA;
    jni_slots[58] = (void *)jni_CallDoubleMethod;  jni_slots[59] = (void *)jni_CallDoubleMethodV;  jni_slots[60] = (void *)jni_CallDoubleMethodA;
    jni_slots[61] = (void *)jni_CallVoidMethod;    jni_slots[62] = (void *)jni_CallVoidMethodV;    jni_slots[63] = (void *)jni_CallVoidMethodA;

    /* CallNonvirtual shares virtual dispatch */
    for (int i = 0; i < 30; i++) jni_slots[64 + i] = jni_slots[34 + i];

    jni_slots[94] = (void *)jni_GetFieldID;
    jni_slots[95] = (void *)jni_GetObjectField;  jni_slots[96] = (void *)jni_GetBooleanField;
    jni_slots[97] = (void *)jni_GetByteField;    jni_slots[98] = (void *)jni_GetCharField;
    jni_slots[99] = (void *)jni_GetShortField;   jni_slots[100] = (void *)jni_GetIntField;
    jni_slots[101] = (void *)jni_GetLongField;   jni_slots[102] = (void *)jni_GetFloatField;
    jni_slots[103] = (void *)jni_GetDoubleField;

    jni_slots[113] = (void *)jni_GetStaticMethodID;
    jni_slots[114] = (void *)jni_CallStaticObjectMethod;  jni_slots[115] = (void *)jni_CallStaticObjectMethodV;  jni_slots[116] = (void *)jni_CallStaticObjectMethodA;
    jni_slots[117] = (void *)jni_CallStaticBooleanMethod; jni_slots[118] = (void *)jni_CallStaticBooleanMethodV; jni_slots[119] = (void *)jni_CallStaticBooleanMethodA;
    jni_slots[120] = (void *)jni_CallStaticByteMethod;    jni_slots[121] = (void *)jni_CallStaticByteMethodV;    jni_slots[122] = (void *)jni_CallStaticByteMethodA;
    jni_slots[123] = (void *)jni_CallStaticCharMethod;    jni_slots[124] = (void *)jni_CallStaticCharMethodV;    jni_slots[125] = (void *)jni_CallStaticCharMethodA;
    jni_slots[126] = (void *)jni_CallStaticShortMethod;   jni_slots[127] = (void *)jni_CallStaticShortMethodV;   jni_slots[128] = (void *)jni_CallStaticShortMethodA;
    jni_slots[129] = (void *)jni_CallStaticIntMethod;     jni_slots[130] = (void *)jni_CallStaticIntMethodV;     jni_slots[131] = (void *)jni_CallStaticIntMethodA;
    jni_slots[132] = (void *)jni_CallStaticLongMethod;    jni_slots[133] = (void *)jni_CallStaticLongMethodV;    jni_slots[134] = (void *)jni_CallStaticLongMethodA;
    jni_slots[135] = (void *)jni_CallStaticFloatMethod;   jni_slots[136] = (void *)jni_CallStaticFloatMethodV;   jni_slots[137] = (void *)jni_CallStaticFloatMethodA;
    jni_slots[138] = (void *)jni_CallStaticDoubleMethod;  jni_slots[139] = (void *)jni_CallStaticDoubleMethodV;  jni_slots[140] = (void *)jni_CallStaticDoubleMethodA;
    jni_slots[141] = (void *)jni_CallStaticVoidMethod;    jni_slots[142] = (void *)jni_CallStaticVoidMethodV;    jni_slots[143] = (void *)jni_CallStaticVoidMethodA;

    jni_slots[144] = (void *)jni_GetStaticFieldID;
    jni_slots[145] = (void *)jni_GetStaticObjectField;  jni_slots[146] = (void *)jni_GetStaticBooleanField;
    jni_slots[147] = (void *)jni_GetStaticByteField;    jni_slots[148] = (void *)jni_GetStaticCharField;
    jni_slots[149] = (void *)jni_GetStaticShortField;   jni_slots[150] = (void *)jni_GetStaticIntField;
    jni_slots[151] = (void *)jni_GetStaticLongField;   jni_slots[152] = (void *)jni_GetStaticFloatField;
    jni_slots[153] = (void *)jni_GetStaticDoubleField;

    jni_slots[163] = (void *)jni_NewString;
    jni_slots[164] = (void *)jni_GetStringLength;
    jni_slots[165] = (void *)jni_GetStringChars;
    jni_slots[166] = (void *)jni_ReleaseStringChars;
    jni_slots[167] = (void *)jni_NewStringUTF;
    jni_slots[168] = (void *)jni_GetStringUTFLength;
    jni_slots[169] = (void *)jni_GetStringUTFChars;
    jni_slots[170] = (void *)jni_ReleaseStringUTFChars;

    jni_slots[171] = (void *)jni_GetArrayLength;
    jni_slots[172] = (void *)jni_NewObjectArray;
    jni_slots[173] = (void *)jni_GetObjectArrayElement;
    jni_slots[174] = (void *)jni_SetObjectArrayElement;

    jni_slots[175] = (void *)jni_NewBooleanArray; jni_slots[176] = (void *)jni_NewByteArray;
    jni_slots[177] = (void *)jni_NewCharArray;    jni_slots[178] = (void *)jni_NewShortArray;
    jni_slots[179] = (void *)jni_NewIntArray;     jni_slots[180] = (void *)jni_NewLongArray;
    jni_slots[181] = (void *)jni_NewFloatArray;   jni_slots[182] = (void *)jni_NewDoubleArray;

    jni_slots[183] = (void *)jni_GetBooleanArrayElements; jni_slots[184] = (void *)jni_GetByteArrayElements;
    jni_slots[185] = (void *)jni_GetCharArrayElements;    jni_slots[186] = (void *)jni_GetShortArrayElements;
    jni_slots[187] = (void *)jni_GetIntArrayElements;     jni_slots[188] = (void *)jni_GetLongArrayElements;
    jni_slots[189] = (void *)jni_GetFloatArrayElements;   jni_slots[190] = (void *)jni_GetDoubleArrayElements;

    jni_slots[191] = (void *)jni_ReleaseBooleanArrayElements; jni_slots[192] = (void *)jni_ReleaseByteArrayElements;
    jni_slots[193] = (void *)jni_ReleaseCharArrayElements;    jni_slots[194] = (void *)jni_ReleaseShortArrayElements;
    jni_slots[195] = (void *)jni_ReleaseIntArrayElements;     jni_slots[196] = (void *)jni_ReleaseLongArrayElements;
    jni_slots[197] = (void *)jni_ReleaseFloatArrayElements;   jni_slots[198] = (void *)jni_ReleaseDoubleArrayElements;

    jni_slots[199] = (void *)jni_GetBooleanArrayRegion; jni_slots[200] = (void *)jni_GetByteArrayRegion;
    jni_slots[201] = (void *)jni_GetCharArrayRegion;    jni_slots[202] = (void *)jni_GetShortArrayRegion;
    jni_slots[203] = (void *)jni_GetIntArrayRegion;     jni_slots[204] = (void *)jni_GetLongArrayRegion;
    jni_slots[205] = (void *)jni_GetFloatArrayRegion;   jni_slots[206] = (void *)jni_GetDoubleArrayRegion;

    jni_slots[207] = (void *)jni_SetBooleanArrayRegion; jni_slots[208] = (void *)jni_SetByteArrayRegion;
    jni_slots[209] = (void *)jni_SetCharArrayRegion;    jni_slots[210] = (void *)jni_SetShortArrayRegion;
    jni_slots[211] = (void *)jni_SetIntArrayRegion;     jni_slots[212] = (void *)jni_SetLongArrayRegion;
    jni_slots[213] = (void *)jni_SetFloatArrayRegion;   jni_slots[214] = (void *)jni_SetDoubleArrayRegion;

    jni_slots[215] = (void *)jni_RegisterNatives;
    jni_slots[219] = (void *)jni_GetJavaVM;
    jni_slots[220] = (void *)jni_GetStringRegion;
    jni_slots[221] = (void *)jni_GetStringUTFRegion;
    jni_slots[226] = (void *)jni_NewWeakGlobalRef;
    jni_slots[227] = (void *)jni_DeleteWeakGlobalRef;
    jni_slots[228] = (void *)jni_ExceptionCheck;
    jni_slots[230] = (void *)jni_GetDirectBufferAddress;
    jni_slots[231] = (void *)jni_GetDirectBufferCapacity;
    jni_slots[232] = (void *)jni_GetObjectRefType;

    g_unity_player = alloc_obj_locked(OBJ_STUB, "com/unity3d/player/UnityPlayer", "up");
    g_activity = alloc_obj_locked(OBJ_STUB, "com/unity3d/player/UnityPlayerActivity", "act");
    g_surface = alloc_obj_locked(OBJ_STUB, "android/view/Surface", "surf");
    pin_obj_locked(g_unity_player);
    pin_obj_locked(g_activity);
    pin_obj_locked(g_surface);
}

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
static unsigned long g_wide_mask = 0;
static int g_main_cpu = -1;
/* UNAPK_FRAMEDBG=1: per-frame timing aggregates (render call ms, frame
 * period, lag between the looper's vsync post and the next render entry). */
static volatile double g_vs_post_ms = 0.0;
static int g_framedbg = 0;
/* Tail spin window (ms) after clock_nanosleep to absorb unkernel timer
 * overshoot (~2-3ms). Set UNAPK_SPIN_MS=0 on mobile to save battery/CPU. */
static double g_pace_spin_ms = 2.5;
static int pin_to_allowed_nth(int n) {
    unsigned long m = 0;
    if (sched_getaffinity(0, sizeof(m), &m) != 0 || !m) return -1;
    int seen = -1;
    for (int i = 0; i < 64; i++) {
        if (!(m & (1UL << i))) continue;
        if (++seen == n) {
            unsigned long one = 1UL << i;
            sched_setaffinity(0, sizeof(one), &one);
            if (!g_wide_mask) g_wide_mask = m;
            return i;
        }
    }
    return -1;
}

/* UnityMain is pinned to one cpu for JIT-cache locality, but threads it
 * spawns afterwards inherit that mask and then contend with UnityMain on
 * the same vCPU. Sweep any task still masked to UnityMain's cpu back to the
 * process-wide mask. Threads that deliberately self-pin elsewhere (this
 * looper, the audio pump) don't match, so they're left alone. */
static void unpin_inherited_maincpu(void) {
    /* no-op when the wide mask is a single cpu (nothing to spread onto) */
    if (g_main_cpu < 0 || !(g_wide_mask & (g_wide_mask - 1))) return;
    void *d = opendir("/proc/self/task");
    if (!d) return;
    int main_tid = getpid();
    struct bionic_dirent *de;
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
        if (cpn != g_main_cpu) continue;
        sched_setaffinity((int)tid, sizeof(g_wide_mask), &g_wide_mask);
        dprintf(2, "[affinity] unpinned tid=%ld (was cpu%d-only)\n", tid, g_main_cpu);
    }
    closedir(d);
}

static void *looper_thread_fn(void *arg) {
    (void)arg;
    pin_to_allowed_nth(1);
    double last_sweep_ms = 0.0;
    for (;;) {
        double now0 = now_ms();
        if (now0 - last_sweep_ms > 2000.0) { last_sweep_ms = now0; unpin_inherited_maincpu(); }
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
            double now = now_ms();
            if (next_vsync_ms <= 0.0 || now - next_vsync_ms > 100.0) next_vsync_ms = now + period;
            else next_vsync_ms += period;
            if (next_vsync_ms > now) {
                /* same wake-overshoot fix as the frame pacer; skip spin when uncapped (fps=0) */
                double spin = (g_target_fps > 0) ? g_pace_spin_ms : 0.0;
                if (spin > 0.0) {
                    if (next_vsync_ms - now > spin) sleep_abs_ms(next_vsync_ms - spin);
                    while (now_ms() < next_vsync_ms) {}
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
            double vp = now_ms();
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

static uint32_t read_game_state(uint64_t ib) {
    if (!g_tb_probe || !ib) return 0xffffffffu;
    uint64_t gk = *(volatile uint64_t *)(uintptr_t)(ib + 0x2b94550);
    if (gk < 0x10000) return 0xffffffffu;
    uint64_t gsf = *(volatile uint64_t *)(uintptr_t)(gk + 0xa0);
    if (gsf < 0x10000) return 0xffffffffu;
    uint64_t ginst = *(volatile uint64_t *)(uintptr_t)gsf;
    if (ginst < 0x10000 || *(volatile uint64_t *)(uintptr_t)ginst != gk) return 0xffffffffu;
    uint64_t gcur = *(volatile uint64_t *)(uintptr_t)(ginst + 0x48);
    if (gcur < 0x10000) return 0xffffffffu;
    return *(volatile uint32_t *)(uintptr_t)(gcur + 0x10);
}

static void il2cpp_obj_name(uint64_t ib, uint64_t obj, char *out, size_t n) {
    out[0] = 0;
    if (!ib || obj < 0x10000) { snprintf(out, n, "null"); return; }
    typedef void *(*fn_get_name_t)(void *obj, void *mi);
    fn_get_name_t get_name = (fn_get_name_t)(uintptr_t)(ib + 0x1fa4f70);
    uint8_t *str = (uint8_t *)get_name((void *)(uintptr_t)obj, NULL);
    if (!str || (uintptr_t)str < 0x10000) { snprintf(out, n, "?"); return; }
    int32_t len = *(int32_t *)(str + 0x10);
    const uint16_t *chars = (const uint16_t *)(str + 0x14);
    if (len < 0) len = 0;
    if ((size_t)len >= n) len = (int32_t)n - 1;
    for (int i = 0; i < len; i++) out[i] = (char)(chars[i] & 0x7f);
    out[len] = 0;
}

typedef void *(*il_fn1_t)(void *self, void *mi);
typedef void *(*il_fn2p_t)(void *self, void *arg, void *mi);
typedef void *(*il_fn2i_t)(void *self, int32_t i, void *mi);
typedef int32_t (*il_fni_t)(void *self, void *mi);
typedef void *(*il_str_new_t)(const char *s);

static void fmt_il2cpp_str(void *s, char *out, size_t n) {
    out[0] = 0;
    if (!s || (uintptr_t)s < 0x10000) return;
    int32_t len = *(int32_t *)((uint8_t *)s + 0x10);
    const uint16_t *chars = (const uint16_t *)((uint8_t *)s + 0x14);
    if (len < 0) len = 0;
    if ((size_t)len >= n) len = (int32_t)n - 1;
    for (int i = 0; i < len; i++) {
        uint16_t c = chars[i];
        out[i] = (c == '\n' || c == '\r') ? ' ' : (c >= 32 && c < 127 ? (char)c : '?');
    }
    out[len] = 0;
}

static void dump_children(uint64_t ib, void *tr, int depth, int maxdepth) {
    il_fni_t child_count = (il_fni_t)(uintptr_t)(ib + 0x1fb3a9c);
    il_fn2i_t get_child = (il_fn2i_t)(uintptr_t)(ib + 0x1fb3eec);
    il_fn1_t comp_go = (il_fn1_t)(uintptr_t)(ib + 0x1d64a8c);
    il_fni_t active = (il_fni_t)(uintptr_t)(ib + 0x1d6abcc);
    il_fn2p_t get_comp = (il_fn2p_t)(uintptr_t)(ib + 0x1d6a798);
    il_fn1_t lbl_text = (il_fn1_t)(uintptr_t)(ib + 0xe8d228);
    static void *s_uilabel = NULL;
    if (!s_uilabel) {
        il_str_new_t sn = (il_str_new_t)dlsym((void *)-1L, "il2cpp_string_new");
        if (!sn) {
            void *h = dlopen("/mnt/work/app/lib/libil2cpp.so", RTLD_NOW);
            if (h) sn = (il_str_new_t)dlsym(h, "il2cpp_string_new");
        }
        if (sn) s_uilabel = sn("UILabel");
    }
    int32_t n = child_count(tr, NULL);
    for (int32_t c = 0; c < n && c < 24; c++) {
        void *ct = get_child(tr, c, NULL);
        if (!ct) continue;
        void *go = comp_go(ct, NULL);
        char nm[64], txt[128];
        txt[0] = 0;
        il2cpp_obj_name(ib, (uint64_t)(uintptr_t)go, nm, sizeof(nm));
        int act = go ? (active(go, NULL) & 1) : 0;
        if (act && go && s_uilabel) {
            void *lbl = get_comp(go, s_uilabel, NULL);
            if (lbl) fmt_il2cpp_str(lbl_text(lbl, NULL), txt, sizeof(txt));
        }
        if (txt[0]) dprintf(1, "[tree] %*s%s = \"%s\"\n", depth * 2, "", nm, txt);
        else dprintf(1, "[tree] %*s%s%s\n", depth * 2, "", nm, act ? "" : " (off)");
        if (act && depth < maxdepth) dump_children(ib, ct, depth + 1, maxdepth);
    }
}

static void dump_sel_tree(uint64_t ib, uint64_t sel) {
    if (!ib || sel < 0x10000) return;
    il_fn1_t go_tr = (il_fn1_t)(uintptr_t)(ib + 0x1d6a9a4);
    il_fn1_t tr_parent = (il_fn1_t)(uintptr_t)(ib + 0x1fab5a8);
    il_fn1_t comp_go = (il_fn1_t)(uintptr_t)(ib + 0x1d64a8c);
    void *t = go_tr((void *)(uintptr_t)sel, NULL);
    void *chain[8];
    int nc = 0;
    char path[512]; path[0] = 0;
    while (t && nc < 8) {
        chain[nc++] = t;
        char nm[64];
        il2cpp_obj_name(ib, (uint64_t)(uintptr_t)comp_go(t, NULL), nm, sizeof(nm));
        size_t pl = strlen(path);
        snprintf(path + pl, sizeof(path) - pl, "%s%s", pl ? " < " : "", nm);
        t = tr_parent(t, NULL);
    }
    dprintf(1, "[tree] path: %s\n", path);
    void *root = chain[nc >= 3 ? 2 : nc - 1];
    char rn[64];
    il2cpp_obj_name(ib, (uint64_t)(uintptr_t)comp_go(root, NULL), rn, sizeof(rn));
    dprintf(1, "[tree] root=%s\n", rn);
    dump_children(ib, root, 1, 3);
}

static uint64_t g_last_tree_sel = 0;

static void log_ui_diag(uint64_t ib, int frame) {
    if (!ib) return;
    uint64_t uk = *(volatile uint64_t *)(uintptr_t)(ib + 0x2b97338);
    uint64_t usf = (uk > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(uk + 0xa0) : 0;
    uint64_t sel = (usf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(usf + 0xa0) : 0;
    uint64_t hov = (usf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(usf + 0xf0) : 0;
    uint64_t bl = (usf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)usf : 0;
    uint32_t cn = (bl > 0x10000) ? *(volatile uint32_t *)(uintptr_t)(bl + 0x18) : 0;
    int32_t mw = (usf > 0x10000) ? *(volatile int32_t *)(uintptr_t)(usf + 0xe0) : 0;
    int32_t mh = (usf > 0x10000) ? *(volatile int32_t *)(uintptr_t)(usf + 0xe4) : 0;
    float ltx = (usf > 0x10000) ? *(volatile float *)(uintptr_t)(usf + 0x1c) : 0.0f;
    float lty = (usf > 0x10000) ? *(volatile float *)(uintptr_t)(usf + 0x20) : 0.0f;
    uint64_t umk = *(volatile uint64_t *)(uintptr_t)(ib + 0x2b949b0);
    uint64_t umsf = (umk > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(umk + 0xa0) : 0;
    uint64_t uinst = (umsf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)umsf : 0;
    uint32_t ucnt = (uinst > 0x10000) ? *(volatile uint32_t *)(uintptr_t)(uinst + 0xa0) : 0;
    uint32_t utr = (uinst > 0x10000) ? (*(volatile uint32_t *)(uintptr_t)(uinst + 0xa4) & 0xff) : 0;
    char sname[64], hname[64];
    il2cpp_obj_name(ib, sel, sname, sizeof(sname));
    il2cpp_obj_name(ib, hov, hname, sizeof(hname));
    dprintf(1, "[ui@%d] cams=%u wh=%dx%d ltp=(%.1f,%.1f) sel=0x%lx(%s) hov=0x%lx(%s) mask=%u tr=%u\n",
            frame, cn, mw, mh, ltx, lty, sel, sname, hov, hname, ucnt, utr);
    if (sel > 0x10000 && sel != g_last_tree_sel) {
        g_last_tree_sel = sel;
        dump_sel_tree(ib, sel);
    }
}

static void inject_motion(int action, float fx, float fy, uint64_t down_ms) {
    if (!fn_nativeInjectEvent) return;
    lock();
    void *ev = alloc_obj_locked(OBJ_STUB, "android/view/MotionEvent", "mev");
    JObj *o = get_obj(ev);
    obj_set_u64_locked(o, "action", (uint64_t)action);
    obj_set_f32_locked(o, "x", fx);
    obj_set_f32_locked(o, "y", fy);
    uint64_t t = (uint64_t)now_ms();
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
    obj_set_u64_locked(o, "eventTime", (uint64_t)now_ms());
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
    double t0 = now_ms();
    init_app_config();
    mkdirs_p(g_files_dir);
    mkdirs_p(g_cache_dir);
    mkdirs_p(g_code_cache_dir);
    mkdirs_p(g_obb_dir);
    mkdirs_p(g_prefs_dir);

    init_jni_tables();
    pthread_mutex_init(g_in_mtx, NULL);
    pthread_mutex_init(g_in_tx_mtx, NULL);
    lock(); load_prefs_locked(); unlock();
    pthread_t looper_tid = 0;
    pthread_create(&looper_tid, NULL, looper_thread_fn, NULL);
    const char *in_vsock = getenv("UNAPK_INPUT_VSOCK");
    if (in_vsock && in_vsock[0] == '1') {
        pthread_t in_tid = 0;
        pthread_create(&in_tid, NULL, input_thread_fn, NULL);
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
    dprintf(1, "[unity_host] JNI_OnLoad -> 0x%x in %.1f ms (render=%p)\n", ver, now_ms() - t0, fn_nativeRender);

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
        double ft0 = now_ms();
        int do_ui_log = (i == 84 || (nframes > 0 && i == nframes - 1) || (i >= 100 && i % 50 == 0));
        for (int t = 0; t < ntaps; t++) {
            if (taps[t].active && i == taps[t].frame) {
                tap_down_ms[t] = (uint64_t)now_ms();
                inject_tap(0, taps[t].x, taps[t].y, tap_down_ms[t]);
            }
            if (taps[t].active && i == taps[t].frame + hold_frames) {
                inject_tap(1, taps[t].x, taps[t].y, tap_down_ms[t]);
            }
            if (taps[t].active && (i == taps[t].frame + 5 || i == taps[t].frame + hold_frames + 10)) do_ui_log = 1;
        }
        /* Drain live browser input events from vsock:5002 */
        for (;;) {
            LiveInputEvt ev;
            int has = 0;
            pthread_mutex_lock(g_in_mtx);
            if (g_in_head != g_in_tail) {
                ev = g_in_q[g_in_head];
                g_in_head = (g_in_head + 1) % LIVE_IN_CAP;
                has = 1;
            }
            pthread_mutex_unlock(g_in_mtx);
            if (!has) break;
            if (ev.kind == 0) {
                live_down_ms = (uint64_t)now_ms();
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
                    input_send_json("{\"t\":\"paused\",\"paused\":true}");
                }
            } else if (ev.kind == 8) {
                if (g_paused) {
                    g_paused = 0;
                    dprintf(1, "[unity_host] foreground resume\n");
                    if (fn_nativeResume) fn_nativeResume(&g_jni_env, g_unity_player);
                    if (fn_nativeFocusChanged) fn_nativeFocusChanged(&g_jni_env, g_unity_player, 1);
                    input_send_json("{\"t\":\"paused\",\"paused\":false}");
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
        double r0 = g_framedbg ? now_ms() : 0;
        int r = fn_nativeRender ? fn_nativeRender(&g_jni_env, g_unity_player) : -1;
        if (g_framedbg) {
            double rms = now_ms() - r0;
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
        if (i == 5) g_main_cpu = pin_to_allowed_nth(0);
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
                    i, now_ms() - t0, lb.ub, lb.ib);
        }
        uint32_t gt = read_game_state(lb.ib);
        if (gt != last_gtype) {
            last_gtype = gt;
            dprintf(1, "[gstate@%d] t=%.1fms type=%u\n", i, now_ms() - t0, gt);
            input_send_json("{\"t\":\"gstate\",\"frame\":%d,\"type\":%u,\"ms\":%.1f}", i, gt, now_ms() - t0);
        }
        if (enable_uidiag && do_ui_log && lb.ib) log_ui_diag(lb.ib, i);
        uint64_t draws = 0, tex = 0, progs = 0, swaps = 0;
        unapk_gles_stats(&draws, &tex, &progs);
        unapk_egl_stats(&swaps);
        if (i < 5 || (i % 60 == 0) || (nframes > 0 && (i % 10 == 0 || i == nframes - 1))) {
            dprintf(1, "[frame %d] t=%.1fms ret=%d draws=%lu swaps=%lu tex=%lu progs=%lu gtype=%u objs=%d/%d\n",
                    i, now_ms() - t0, r, draws, swaps, tex, progs, gt, live_objs, nobjs);
            input_send_json("{\"t\":\"stats\",\"frame\":%d,\"draws\":%lu,\"swaps\":%lu,\"tex\":%lu,\"progs\":%lu,\"gtype\":%u,\"objs\":%d}",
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
            double now = now_ms();
            if (next_frame_ms <= 0.0 || now - next_frame_ms > period * 1.5) {
                next_frame_ms = (ft0 + period > now) ? (ft0 + period) : now;
            } else {
                next_frame_ms += period;
            }
            if (next_frame_ms > now) {
                double spin = g_pace_spin_ms;
                if (spin > 0.0) {
                    if (next_frame_ms - now > spin) sleep_abs_ms(next_frame_ms - spin);
                    while (now_ms() < next_frame_ms) {}
                } else {
                    sleep_abs_ms(next_frame_ms);
                }
            }
        } else if (nframes > 0) {
            usleep(1000);
        }
    }
    dprintf(1, "[unity_host] done %d frames in %.1f ms (final gtype=%u)\n", nframes, now_ms() - t0, last_gtype);
    unapk_gles_flush();
    _exit(0);
}
