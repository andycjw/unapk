/* Generic Retro Engine (RSDK / libRetroEngineJNI.so) host for unapk.
 * Reuses unapk's Bionic shims (libGLESv1_CM -> libGLESv2 vsock, libEGL,
 * libOpenSLES, libandroid, liblog) and live vsock:5002 input/control channel. */
#include <stddef.h>
#include <stdarg.h>

typedef unsigned char uint8_t;
typedef signed char int8_t;
typedef unsigned short uint16_t;
typedef short int16_t;
typedef unsigned int uint32_t;
typedef int int32_t;
typedef unsigned long uint64_t;
typedef long int64_t;
typedef long ssize_t;
typedef long off_t;
typedef unsigned long pthread_t;

struct timespec { long tv_sec; long tv_nsec; };
struct structors_t { void (*preinit_array)(void); void (*init_array)(void); void (*fini_array)(void); };

extern void __libc_init(void *raw_args, void (*onexit)(void), int (*slingshot)(int, char **, char **), const struct structors_t *structors) __attribute__((noreturn));
extern int dprintf(int fd, const char *fmt, ...);
extern int snprintf(char *buf, size_t sz, const char *fmt, ...);
extern int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap);
extern void *malloc(size_t sz);
extern void *calloc(size_t n, size_t sz);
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
#define AF_VSOCK 40
#define SOCK_STREAM 1
#define VMADDR_CID_HOST 2
#define INPUT_VSOCK_PORT 5002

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

static void sleep_abs_ms(double deadline_ms) {
    if (deadline_ms <= 0.0) return;
    uint64_t ns = (uint64_t)(deadline_ms * 1000000.0);
    struct timespec ts = { (long)(ns / 1000000000ULL), (long)(ns % 1000000000ULL) };
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && now_ms() < deadline_ms) {}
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

/* ---- Minimal JNIEnv + JavaVM for libRetroEngineJNI.so ---- */
typedef union {
    uint8_t z; int8_t b; uint16_t c; int16_t s;
    int32_t i; int64_t j; float f; double d; void *l;
} jvalue;

enum { OK_CLS = 1, OK_OBJ = 2, OK_STR = 3, OK_BARR = 4, OK_MID = 5 };
typedef struct {
    int kind;
    char *s1; /* class name / utf8 string / method name */
    char *s2; /* method sig */
    char *s3; /* declaring class for method */
    uint8_t *bytes;
    int32_t len;
} JObj;

#define MAX_JOBJS 8192
static JObj *g_objs[MAX_JOBJS];
static int g_nobjs = 0;
static uint64_t g_jni_mtx[8];

static void *mk_obj(int kind, const char *s1, const char *s2, const char *s3) {
    pthread_mutex_lock(g_jni_mtx);
    if (g_nobjs >= MAX_JOBJS) { pthread_mutex_unlock(g_jni_mtx); return NULL; }
    JObj *o = (JObj *)calloc(1, sizeof(JObj));
    if (o) {
        o->kind = kind;
        if (s1) o->s1 = strdup(s1);
        if (s2) o->s2 = strdup(s2);
        if (s3) o->s3 = strdup(s3);
        g_objs[g_nobjs++] = o;
    }
    pthread_mutex_unlock(g_jni_mtx);
    return o;
}

static void *mk_str(const char *s) { return mk_obj(OK_STR, s ? s : "", NULL, NULL); }
static void *mk_cls(const char *nm) {
    pthread_mutex_lock(g_jni_mtx);
    for (int i = 0; i < g_nobjs; i++) {
        if (g_objs[i] && g_objs[i]->kind == OK_CLS && g_objs[i]->s1 && strcmp(g_objs[i]->s1, nm) == 0) {
            void *r = g_objs[i];
            pthread_mutex_unlock(g_jni_mtx);
            return r;
        }
    }
    pthread_mutex_unlock(g_jni_mtx);
    return mk_obj(OK_CLS, nm, NULL, NULL);
}

static void *g_jni_env;
static void *g_java_vm;
static void *g_jni_table[256];
static void *g_vm_table[16];

static int32_t jni_GetVersion(void *env) { (void)env; return 0x00010006; }
static void *jni_FindClass(void *env, const char *name) {
    (void)env;
    return mk_cls(name ? name : "java/lang/Object");
}
static void *jni_GetSuperclass(void *env, void *cls) { (void)env; (void)cls; return mk_cls("java/lang/Object"); }
static uint8_t jni_IsAssignableFrom(void *env, void *a, void *b) { (void)env; (void)a; (void)b; return 1; }
static int32_t jni_Throw(void *env, void *ex) { (void)env; (void)ex; return 0; }
static int32_t jni_ThrowNew(void *env, void *cls, const char *msg) { (void)env; (void)cls; dprintf(2, "[jni] ThrowNew: %s\n", msg ? msg : ""); return 0; }
static void *jni_ExceptionOccurred(void *env) { (void)env; return NULL; }
static void jni_ExceptionDescribe(void *env) { (void)env; }
static void jni_ExceptionClear(void *env) { (void)env; }
static uint8_t jni_ExceptionCheck(void *env) { (void)env; return 0; }
static void *jni_NewGlobalRef(void *env, void *o) { (void)env; return o; }
static void jni_DeleteGlobalRef(void *env, void *o) { (void)env; (void)o; }
static void jni_DeleteLocalRef(void *env, void *o) { (void)env; (void)o; }
static uint8_t jni_IsSameObject(void *env, void *a, void *b) { (void)env; return a == b; }
static void *jni_NewLocalRef(void *env, void *o) { (void)env; return o; }
static int32_t jni_PushLocalFrame(void *env, int32_t cap) { (void)env; (void)cap; return 0; }
static void *jni_PopLocalFrame(void *env, void *res) { (void)env; return res; }
static int32_t jni_EnsureLocalCapacity(void *env, int32_t cap) { (void)env; (void)cap; return 0; }
static void *jni_GetObjectClass(void *env, void *obj) {
    (void)env;
    JObj *o = (JObj *)obj;
    if (o && o->kind == OK_OBJ && o->s1) return mk_cls(o->s1);
    if (o && o->kind == OK_STR) return mk_cls("java/lang/String");
    return mk_cls("java/lang/Object");
}
static uint8_t jni_IsInstanceOf(void *env, void *o, void *c) { (void)env; (void)o; (void)c; return 1; }

static void *jni_GetMethodID(void *env, void *cls, const char *name, const char *sig) {
    (void)env;
    JObj *c = (JObj *)cls;
    const char *cn = (c && c->s1) ? c->s1 : "?";
    return mk_obj(OK_MID, name ? name : "", sig ? sig : "", cn);
}
static void *jni_GetFieldID(void *env, void *cls, const char *name, const char *sig) {
    return jni_GetMethodID(env, cls, name, sig);
}

static void *jni_NewString(void *env, const uint16_t *u16, int32_t len) {
    (void)env;
    if (!u16 || len <= 0) return mk_str("");
    char *buf = (char *)malloc((size_t)len * 3 + 1);
    if (!buf) return mk_str("");
    size_t o = 0;
    for (int32_t i = 0; i < len; i++) {
        uint16_t c = u16[i];
        if (c < 0x80) buf[o++] = (char)c;
        else if (c < 0x800) {
            buf[o++] = (char)(0xC0 | (c >> 6));
            buf[o++] = (char)(0x80 | (c & 0x3F));
        } else {
            buf[o++] = (char)(0xE0 | (c >> 12));
            buf[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
            buf[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    buf[o] = 0;
    void *r = mk_str(buf);
    free(buf);
    return r;
}
static void *jni_NewStringUTF(void *env, const char *s) { (void)env; return mk_str(s); }
static int32_t jni_GetStringUTFLength(void *env, void *str) {
    (void)env;
    JObj *o = (JObj *)str;
    return (o && o->kind == OK_STR && o->s1) ? (int32_t)strlen(o->s1) : 0;
}
static const char *jni_GetStringUTFChars(void *env, void *str, uint8_t *isCopy) {
    (void)env;
    if (isCopy) *isCopy = 0;
    JObj *o = (JObj *)str;
    return (o && o->kind == OK_STR && o->s1) ? o->s1 : "";
}
static void jni_ReleaseStringUTFChars(void *env, void *str, const char *chars) {
    (void)env; (void)str; (void)chars;
}

static void *jni_NewByteArray(void *env, int32_t len) {
    (void)env;
    if (len < 0) len = 0;
    JObj *o = (JObj *)mk_obj(OK_BARR, NULL, NULL, NULL);
    if (o && len > 0) {
        o->bytes = (uint8_t *)calloc(1, (size_t)len);
        o->len = len;
    }
    return o;
}
static int32_t jni_GetArrayLength(void *env, void *arr) {
    (void)env;
    JObj *o = (JObj *)arr;
    return (o && o->kind == OK_BARR) ? o->len : 0;
}
static void *jni_GetByteArrayElements(void *env, void *arr, uint8_t *isCopy) {
    (void)env;
    if (isCopy) *isCopy = 0;
    JObj *o = (JObj *)arr;
    return (o && o->kind == OK_BARR) ? o->bytes : NULL;
}
static void jni_ReleaseByteArrayElements(void *env, void *arr, void *elems, int32_t mode) {
    (void)env; (void)arr; (void)elems; (void)mode;
}
static void jni_GetByteArrayRegion(void *env, void *arr, int32_t start, int32_t len, void *buf) {
    (void)env;
    JObj *o = (JObj *)arr;
    if (!o || o->kind != OK_BARR || !o->bytes || !buf || start < 0 || len <= 0) return;
    if (start + len > o->len) len = o->len - start;
    if (len > 0) memcpy(buf, o->bytes + start, (size_t)len);
}
static void jni_SetByteArrayRegion(void *env, void *arr, int32_t start, int32_t len, const void *buf) {
    (void)env;
    JObj *o = (JObj *)arr;
    if (!o || o->kind != OK_BARR || !o->bytes || !buf || start < 0 || len <= 0) return;
    if (start + len > o->len) len = o->len - start;
    if (len > 0) memcpy(o->bytes + start, buf, (size_t)len);
}

/* Dispatch stub for RetroEngineOnline / F2F / Sega Java callbacks */
static volatile int g_video_req = 0;
static char g_video_name[256];
static volatile int g_wv_req = 0;
static char g_wv_url[256];
static volatile int g_url_req = 0;
static char g_open_url[512];
static void (*g_fn_readDataAssert)(void *, void *, void *, void *, int64_t, int64_t) = NULL;
static jvalue retro_jni_dispatch(void *target, void *mid, va_list ap) {
    (void)target;
    jvalue res;
    memset(&res, 0, sizeof(res));
    JObj *m = (JObj *)mid;
    const char *cls = (m && m->s3) ? m->s3 : "?";
    const char *name = (m && m->s1) ? m->s1 : "?";
    const char *sig = (m && m->s2) ? m->s2 : "()V";

    if (strcmp(name, "playIntroMovie") == 0) {
        void *jstr = va_arg(ap, void *);
        const char *vn = jni_GetStringUTFChars(&g_jni_env, jstr, NULL);
        if (vn && *vn) {
            snprintf(g_video_name, sizeof(g_video_name), "%s", vn);
            g_video_req = 1;
            dprintf(2, "[retro-jni] playIntroMovie(%s)\n", g_video_name);
        }
        return res;
    }
    if (strcmp(name, "showWebView") == 0 || strcmp(name, "openWebView") == 0 || strcmp(name, "showWebsite") == 0) {
        int32_t id = va_arg(ap, int32_t);
        const char *url = (id == 0)
            ? "file:///android_asset/Legal/Term_US.html"
            : "file:///android_asset/Legal/Privacy_US.html";
        snprintf(g_wv_url, sizeof(g_wv_url), "%s", url);
        g_wv_req = 1;
        dprintf(2, "[retro-jni] %s(%d) -> %s\n", name, id, g_wv_url);
        return res;
    }
    if (strcmp(name, "showURL") == 0) {
        void *jstr = va_arg(ap, void *);
        const char *u = jni_GetStringUTFChars(&g_jni_env, jstr, NULL);
        dprintf(2, "[retro-jni] showURL(%s)\n", u ? u : "");
        if (u && *u) {
            snprintf(g_open_url, sizeof(g_open_url), "%s", u);
            g_url_req = 1;
        }
        return res;
    }
    if (strcmp(name, "getLanguageCode") == 0) {
        res.l = mk_str("en");
        return res;
    }
    if (strcmp(name, "readDataInAssert") == 0 || strcmp(name, "readDataInAsset") == 0) {
        void *jfn = va_arg(ap, void *);
        const char *fn = jni_GetStringUTFChars(&g_jni_env, jfn, NULL);
        if (fn && *fn && g_fn_readDataAssert) {
            while (*fn == '/') fn++;
            char path[512];
            snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", fn);
            int fd = open(path, 0);
            if (fd >= 0) {
                int64_t flen = (int64_t)lseek(fd, 0, 2);
                close(fd);
                g_fn_readDataAssert(&g_jni_env, mk_cls("com/sega/f2fextension/F2FAndroidJNI"),
                                    jfn, mk_str(path), 0, flen);
            }
        }
        return res;
    }

    static int log_cnt = 0;
    if (log_cnt < 80) {
        dprintf(2, "[retro-jni] %s.%s %s\n", cls, name, sig);
        log_cnt++;
    }

    /* Booleans: ad-free, offline, valid */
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
    if (strcmp(name, "getInternetState") == 0) {
        res.i = 0; /* offline */
        return res;
    }
    if (strcmp(name, "getClassLoader") == 0) {
        res.l = mk_obj(OK_OBJ, "java/lang/ClassLoader", NULL, NULL);
        return res;
    }
    if (strcmp(name, "loadClass") == 0) {
        res.l = mk_cls("java/lang/Object");
        return res;
    }

    /* Return type fallback based on signature */
    const char *rp = sig;
    while (*rp && *rp != ')') rp++;
    if (*rp == ')') rp++;
    if (*rp == 'L') {
        if (strncmp(rp, "Ljava/lang/String;", 18) == 0) {
            res.l = mk_str("");
        } else if (strncmp(rp, "Lcom/sega/RESULT;", 17) == 0) {
            res.l = mk_obj(OK_OBJ, "com/sega/RESULT", NULL, NULL);
        } else {
            res.l = mk_obj(OK_OBJ, "java/lang/Object", NULL, NULL);
        }
    } else if (*rp == '[') {
        res.l = jni_NewByteArray(&g_jni_env, 0);
    }
    return res;
}

static void *jni_CallObjectMethodV(void *e, void *o, void *m, va_list ap) { (void)e; return retro_jni_dispatch(o, m, ap).l; }
static void *jni_CallObjectMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); void *r = jni_CallObjectMethodV(e, o, m, ap); va_end(ap); return r; }
static uint8_t jni_CallBooleanMethodV(void *e, void *o, void *m, va_list ap) { (void)e; return retro_jni_dispatch(o, m, ap).z; }
static uint8_t jni_CallBooleanMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); uint8_t r = jni_CallBooleanMethodV(e, o, m, ap); va_end(ap); return r; }
static int32_t jni_CallIntMethodV(void *e, void *o, void *m, va_list ap) { (void)e; return retro_jni_dispatch(o, m, ap).i; }
static int32_t jni_CallIntMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); int32_t r = jni_CallIntMethodV(e, o, m, ap); va_end(ap); return r; }
static int64_t jni_CallLongMethodV(void *e, void *o, void *m, va_list ap) { (void)e; return retro_jni_dispatch(o, m, ap).j; }
static int64_t jni_CallLongMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); int64_t r = jni_CallLongMethodV(e, o, m, ap); va_end(ap); return r; }
static float jni_CallFloatMethodV(void *e, void *o, void *m, va_list ap) { (void)e; return retro_jni_dispatch(o, m, ap).f; }
static float jni_CallFloatMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); float r = jni_CallFloatMethodV(e, o, m, ap); va_end(ap); return r; }
static double jni_CallDoubleMethodV(void *e, void *o, void *m, va_list ap) { (void)e; return retro_jni_dispatch(o, m, ap).d; }
static double jni_CallDoubleMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); double r = jni_CallDoubleMethodV(e, o, m, ap); va_end(ap); return r; }
static void jni_CallVoidMethodV(void *e, void *o, void *m, va_list ap) { (void)e; retro_jni_dispatch(o, m, ap); }
static void jni_CallVoidMethod(void *e, void *o, void *m, ...) { va_list ap; va_start(ap, m); jni_CallVoidMethodV(e, o, m, ap); va_end(ap); }
static void *jni_NewObjectV(void *e, void *c, void *m, va_list ap) { (void)e; (void)m; (void)ap; JObj *co = (JObj *)c; return mk_obj(OK_OBJ, (co && co->s1) ? co->s1 : "java/lang/Object", NULL, NULL); }
static void *jni_NewObject(void *e, void *c, void *m, ...) { va_list ap; va_start(ap, m); void *r = jni_NewObjectV(e, c, m, ap); va_end(ap); return r; }
static int32_t jni_GetJavaVM(void *e, void **vm) { (void)e; if (vm) *vm = &g_java_vm; return 0; }
static int32_t jni_RegisterNatives(void *e, void *c, const void *m, int32_t n) { (void)e; (void)c; (void)m; (void)n; return 0; }
static int32_t jni_GetIntField(void *e, void *o, void *f) { (void)e; (void)o; (void)f; return 0; }
static void *jni_GetObjectField(void *e, void *o, void *f) { (void)e; (void)o; (void)f; return NULL; }
static uint8_t jni_GetBooleanField(void *e, void *o, void *f) { (void)e; (void)o; (void)f; return 0; }
static int32_t jni_Stub0(void) { return 0; }

static int32_t vm_GetEnv(void *vm, void **penv, int32_t ver) { (void)vm; (void)ver; if (penv) *penv = &g_jni_env; return 0; }
static int32_t vm_AttachCurrentThread(void *vm, void **penv, void *args) { (void)vm; (void)args; if (penv) *penv = &g_jni_env; return 0; }
static int32_t vm_DetachCurrentThread(void *vm) { (void)vm; return 0; }

static void init_jni(void) {
    pthread_mutex_init(g_jni_mtx, NULL);
    for (int i = 0; i < 256; i++) g_jni_table[i] = (void *)jni_Stub0;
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
    g_jni_table[28]  = (void *)jni_NewObject;
    g_jni_table[29]  = (void *)jni_NewObjectV;
    g_jni_table[31]  = (void *)jni_GetObjectClass;
    g_jni_table[32]  = (void *)jni_IsInstanceOf;
    g_jni_table[33]  = (void *)jni_GetMethodID;
    /* Instance Call*Method */
    g_jni_table[34]  = (void *)jni_CallObjectMethod;  g_jni_table[35]  = (void *)jni_CallObjectMethodV;
    g_jni_table[37]  = (void *)jni_CallBooleanMethod; g_jni_table[38]  = (void *)jni_CallBooleanMethodV;
    g_jni_table[49]  = (void *)jni_CallIntMethod;     g_jni_table[50]  = (void *)jni_CallIntMethodV;
    g_jni_table[52]  = (void *)jni_CallLongMethod;    g_jni_table[53]  = (void *)jni_CallLongMethodV;
    g_jni_table[55]  = (void *)jni_CallFloatMethod;   g_jni_table[56]  = (void *)jni_CallFloatMethodV;
    g_jni_table[58]  = (void *)jni_CallDoubleMethod;  g_jni_table[59]  = (void *)jni_CallDoubleMethodV;
    g_jni_table[61]  = (void *)jni_CallVoidMethod;    g_jni_table[62]  = (void *)jni_CallVoidMethodV;
    /* Fields */
    g_jni_table[94]  = (void *)jni_GetFieldID;
    g_jni_table[95]  = (void *)jni_GetObjectField;
    g_jni_table[96]  = (void *)jni_GetBooleanField;
    g_jni_table[100] = (void *)jni_GetIntField;
    /* Static GetMethodID & CallStatic*Method */
    g_jni_table[113] = (void *)jni_GetMethodID;
    g_jni_table[114] = (void *)jni_CallObjectMethod;  g_jni_table[115] = (void *)jni_CallObjectMethodV;
    g_jni_table[117] = (void *)jni_CallBooleanMethod; g_jni_table[118] = (void *)jni_CallBooleanMethodV;
    g_jni_table[129] = (void *)jni_CallIntMethod;     g_jni_table[130] = (void *)jni_CallIntMethodV;
    g_jni_table[132] = (void *)jni_CallLongMethod;    g_jni_table[133] = (void *)jni_CallLongMethodV;
    g_jni_table[135] = (void *)jni_CallFloatMethod;   g_jni_table[136] = (void *)jni_CallFloatMethodV;
    g_jni_table[138] = (void *)jni_CallDoubleMethod;  g_jni_table[139] = (void *)jni_CallDoubleMethodV;
    g_jni_table[141] = (void *)jni_CallVoidMethod;    g_jni_table[142] = (void *)jni_CallVoidMethodV;
    g_jni_table[144] = (void *)jni_GetFieldID;
    g_jni_table[145] = (void *)jni_GetObjectField;
    g_jni_table[146] = (void *)jni_GetBooleanField;
    g_jni_table[150] = (void *)jni_GetIntField;
    /* Strings & Arrays */
    g_jni_table[163] = (void *)jni_NewString;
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
    g_jni_table[215] = (void *)jni_RegisterNatives;
    g_jni_table[219] = (void *)jni_GetJavaVM;
    g_jni_table[228] = (void *)jni_ExceptionCheck;
    g_jni_env = g_jni_table;

    for (int i = 0; i < 16; i++) g_vm_table[i] = (void *)jni_Stub0;
    g_vm_table[4] = (void *)vm_AttachCurrentThread;
    g_vm_table[5] = (void *)vm_DetachCurrentThread;
    g_vm_table[6] = (void *)vm_GetEnv;
    g_vm_table[7] = (void *)vm_AttachCurrentThread;
    g_java_vm = g_vm_table;
}

/* ---- Live browser input channel (vsock:5002) ---- */
struct sockaddr_vm_r {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

typedef struct { uint8_t kind; float x; float y; int32_t pid; } InEvt;
#define IN_CAP 256
static InEvt g_in_q[IN_CAP];
static int g_in_head = 0, g_in_tail = 0;
static uint64_t g_in_mtx[8];
static volatile int g_in_fd = -1;
static volatile int g_paused = 0;
static volatile int g_video_playing = 0;
static volatile int g_wv_open = 0;

static void input_send_json(const char *fmt, ...);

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

static int read_exact(int fd, void *dst, size_t n);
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
    write(fd, buf, (size_t)n);
}

static void *input_thread_fn(void *arg) {
    (void)arg;
    int fd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    struct sockaddr_vm_r svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK;
    svm.svm_cid = VMADDR_CID_HOST;
    svm.svm_port = INPUT_VSOCK_PORT;
    if (connect(fd, &svm, sizeof(svm)) != 0) { close(fd); return NULL; }
    g_in_fd = fd;
    dprintf(2, "[retro-input] connected vsock:5002\n");
    for (;;) {
        uint8_t hdr[11];
        if (read_exact(fd, hdr, sizeof(hdr)) != 0) break;
        InEvt ev;
        ev.kind = hdr[0];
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
        if (ev.kind == 12) { g_video_playing = 0; continue; }
        if (ev.kind == 13) { g_wv_open = 0; continue; }
        pthread_mutex_lock(g_in_mtx);
        int next = (g_in_tail + 1) % IN_CAP;
        if (next != g_in_head) { g_in_q[g_in_tail] = ev; g_in_tail = next; }
        pthread_mutex_unlock(g_in_mtx);
    }
    g_in_fd = -1;
    close(fd);
    return NULL;
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    double t0 = now_ms();
    init_jni();
    pthread_mutex_init(g_in_mtx, NULL);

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
    mkdirs_p(save_dir);

    /* Start live input thread */
    pthread_t in_thr = 0;
    pthread_create(&in_thr, NULL, input_thread_fn, NULL);

    /* Init EGL -> triggers libGLESv2 vsock:5000 connection */
    void *dpy = eglGetDisplay(NULL);
    int maj = 0, min = 0;
    eglInitialize(dpy, &maj, &min);
    void *cfg = NULL; int ncfg = 0;
    eglChooseConfig(dpy, NULL, &cfg, 1, &ncfg);
    void *surf = eglCreateWindowSurface(dpy, cfg, (void *)0x1111, NULL);
    void *ctx = eglCreateContext(dpy, cfg, NULL, NULL);
    eglMakeCurrent(dpy, surf, surf, ctx);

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
    dprintf(1, "[retro_host] Data.rsdk.xmf len=%ld\n", (long)rsdk_len);

    void *re_cls = mk_cls("com/christianwhitehead/rsdk/RetroEngine");
    void *re_online = mk_obj(OK_OBJ, "com/christianwhitehead/rsdk/RetroEngineOnline", NULL, NULL);

    if (fn_setGameLanguage)    fn_setGameLanguage(&g_jni_env, re_cls, 0); /* English */
    if (fn_setGameDeviceType)  fn_setGameDeviceType(&g_jni_env, re_cls, 0); /* touchscreen */
    if (fn_setVersionNumber)   fn_setVersionNumber(&g_jni_env, re_cls, mk_str(ver));
    if (fn_setBitDepth)        fn_setBitDepth(&g_jni_env, re_cls, 32);
    if (fn_setRefreshRateRatio) fn_setRefreshRateRatio(&g_jni_env, re_cls, 1);
    if (fn_setScreenDimensions) fn_setScreenDimensions(&g_jni_env, re_cls, disp_w, disp_h);
    if (fn_setAPKDirectory)    fn_setAPKDirectory(&g_jni_env, re_cls, mk_str(rsdk_path), 0, rsdk_len);
    if (fn_setSaveFileName)    fn_setSaveFileName(&g_jni_env, re_cls, mk_str(save_dir));
    if (fn_bindJavaObject2JNI) fn_bindJavaObject2JNI(&g_jni_env, re_cls, re_online);

    dprintf(1, "[retro_host] startup #1 (StartupRetroEngine)...\n");
    if (fn_startup) fn_startup(&g_jni_env, re_cls);
    dprintf(1, "[retro_host] createAudioBufferQueue...\n");
    if (fn_createAudio) fn_createAudio(&g_jni_env, re_cls);
    dprintf(1, "[retro_host] startup #2 (InitRenderDevice)...\n");
    if (fn_startup) fn_startup(&g_jni_env, re_cls);
    dprintf(1, "[retro_host] startAudioBufferQueue...\n");
    if (fn_startAudio) fn_startAudio(&g_jni_env, re_cls);
    if (fn_setScreenDimensions) fn_setScreenDimensions(&g_jni_env, re_cls, disp_w, disp_h);

    dprintf(1, "[retro_host] entering main loop at %.1fms (fps=%d)\n", now_ms() - t0, target_fps);
    input_send_json("{\"t\":\"gstate\",\"frame\":0,\"type\":1,\"ms\":%.1f}", now_ms() - t0);

    int was_paused = 0;
    double next_ms = 0.0;
    for (int frame = 0; ; frame++) {
        if (g_video_req) {
            g_video_req = 0;
            g_video_playing = 1;
            input_send_json("{\"t\":\"video\",\"src\":\"%s\"}", g_video_name);
        }
        if (g_wv_req) {
            g_wv_req = 0;
            g_wv_open = 1;
            input_send_json("{\"t\":\"wv\",\"op\":\"init\",\"name\":\"legal\",\"x\":0,\"y\":0,\"w\":%d,\"h\":%d,\"closeBtn\":true}", disp_w, disp_h);
            input_send_json("{\"t\":\"wv\",\"op\":\"load\",\"name\":\"legal\",\"url\":\"%s\"}", g_wv_url);
        }
        if (g_url_req) {
            g_url_req = 0;
            input_send_json("{\"t\":\"openurl\",\"url\":\"%s\"}", g_open_url);
        }
        int hold = g_paused || g_video_playing || g_wv_open;
        if (hold) {
            if (!was_paused) {
                was_paused = 1;
                if (fn_stopAudio) fn_stopAudio(&g_jni_env, re_cls);
                if (g_paused) input_send_json("{\"t\":\"paused\",\"paused\":true}");
            }
            next_ms = 0.0;
            usleep(30000);
            continue;
        } else if (was_paused) {
            was_paused = 0;
            if (fn_startAudio) fn_startAudio(&g_jni_env, re_cls);
            input_send_json("{\"t\":\"paused\",\"paused\":false}");
        }

        /* Drain live input events */
        int back_pulse = 0;
        for (;;) {
            InEvt ev;
            pthread_mutex_lock(g_in_mtx);
            int has = (g_in_head != g_in_tail);
            if (has) { ev = g_in_q[g_in_head]; g_in_head = (g_in_head + 1) % IN_CAP; }
            pthread_mutex_unlock(g_in_mtx);
            if (!has) break;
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
            input_send_json("{\"t\":\"stats\",\"frame\":%d,\"swaps\":%lu,\"gtype\":1}", frame, (unsigned long)swaps);
        }

        if (target_fps > 0) {
            double period = 1000.0 / (double)target_fps;
            double now = now_ms();
            if (next_ms <= 0.0 || now - next_ms > period * 1.5) next_ms = now + period;
            else next_ms += period;
            if (next_ms > now) sleep_abs_ms(next_ms);
        }
    }
    return 0;
}
