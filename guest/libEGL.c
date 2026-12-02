#include <stddef.h>
typedef unsigned long long uint64_t;

extern int dprintf(int fd, const char *fmt, ...);
extern void *dlopen(const char *filename, int flag);
extern void *dlsym(void *handle, const char *symbol);
extern char *getenv(const char *name);
extern long strtol(const char *nptr, char **endptr, int base);

static int env_dim(const char *k, int def) {
    const char *s = getenv(k);
    if (!s || !*s) return def;
    long v = strtol(s, NULL, 10);
    return (v > 0 && v <= 8192) ? (int)v : def;
}

static void *cur_dpy = (void *)0x1;
static void *cur_draw = (void *)0x0;
static void *cur_read = (void *)0x0;
static void *cur_ctx = (void *)0x0;
static uint64_t next_ctx = 0x2000;
static uint64_t next_surf = 0x3000;
static uint64_t stat_swaps = 0;
static void *gles_handle = NULL;
static void (*fn_gles_swap)(void) = NULL;

static unsigned int generic_gl_stub(void) { return 0; }

void unapk_egl_stats(uint64_t *swaps) {
    if (swaps) *swaps = __atomic_load_n(&stat_swaps, __ATOMIC_RELAXED);
}

unsigned int eglChooseConfig(void *dpy, const int *attrib, void **configs, int config_size, int *num_config) {
    (void)dpy; (void)attrib;
    if (configs && config_size > 0) configs[0] = (void *)0x100;
    if (num_config) *num_config = 1;
    return 1;
}
void *eglCreateContext(void *dpy, void *cfg, void *share, const int *attrib) {
    (void)dpy; (void)cfg; (void)share; (void)attrib;
    return (void *)__atomic_fetch_add(&next_ctx, 1, __ATOMIC_RELAXED);
}
void *eglCreatePbufferSurface(void *dpy, void *cfg, const int *attrib) {
    (void)dpy; (void)cfg; (void)attrib;
    return (void *)__atomic_fetch_add(&next_surf, 1, __ATOMIC_RELAXED);
}
void *eglCreateWindowSurface(void *dpy, void *cfg, void *win, const int *attrib) {
    (void)dpy; (void)cfg; (void)win; (void)attrib;
    return (void *)__atomic_fetch_add(&next_surf, 1, __ATOMIC_RELAXED);
}
unsigned int eglDestroyContext(void *dpy, void *ctx) { (void)dpy; (void)ctx; return 1; }
unsigned int eglDestroySurface(void *dpy, void *surf) { (void)dpy; (void)surf; return 1; }
unsigned int eglGetConfigAttrib(void *dpy, void *cfg, int attr, int *val) {
    (void)dpy; (void)cfg;
    if (val) {
        switch (attr) {
            case 0x3024: case 0x3023: case 0x3022: case 0x3021: *val = 8; break;
            case 0x3025: *val = 24; break;
            case 0x3026: *val = 8; break;
            case 0x3033: *val = 5; break;             /* EGL_WINDOW_BIT | EGL_PBUFFER_BIT */
            case 0x3040: *val = 0x1 | 0x4 | 0x40; break; /* ES1|ES2|ES3 */
            case 0x3039: *val = 0x3054; break;        /* EGL_NATIVE_VISUAL_TYPE */
            case 0x3027: *val = 0x3038; break;        /* EGL_NONE */
            default: *val = 1; break;
        }
    }
    return 1;
}
void *eglGetCurrentContext(void) { return cur_ctx; }
void *eglGetCurrentSurface(int readdraw) { return readdraw == 0x305A ? cur_read : cur_draw; }
void *eglGetDisplay(void *nat) { (void)nat; return cur_dpy; }
int eglGetError(void) { return 0x3000; }
void (*eglGetProcAddress(const char *name))(void) {
    if (!gles_handle) gles_handle = dlopen("libGLESv2.so", 2);
    if (gles_handle && name) {
        void *fn = dlsym(gles_handle, name);
        if (fn) return (void (*)(void))fn;
    }
    return (void (*)(void))generic_gl_stub;
}
unsigned int eglInitialize(void *dpy, int *maj, int *min) {
    (void)dpy;
    if (maj) *maj = 1;
    if (min) *min = 4;
    dprintf(2, "[egl] eglInitialize -> 1.4\n");
    return 1;
}
unsigned int eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx) {
    cur_dpy = dpy; cur_draw = draw; cur_read = read; cur_ctx = ctx;
    return 1;
}
const char *eglQueryString(void *dpy, int name) {
    (void)dpy;
    switch (name) {
        case 0x3053: return "unkernel";
        case 0x3054: return "1.4 AndroidMETA-EGL";
        case 0x3055: return "EGL_KHR_surfaceless_context EGL_KHR_image_base";
        case 0x308D: return "OpenGL_ES";
        default: return "";
    }
}
unsigned int eglQuerySurface(void *dpy, void *surf, int attr, int *val) {
    (void)dpy; (void)surf;
    if (val) {
        if (attr == 0x3057) *val = env_dim("UNAPK_W", 720);
        else if (attr == 0x3056) *val = env_dim("UNAPK_H", 1280);
        else *val = 1;
    }
    return 1;
}
unsigned int eglSwapBuffers(void *dpy, void *surf) {
    (void)dpy; (void)surf;
    __atomic_fetch_add(&stat_swaps, 1, __ATOMIC_RELAXED);
    if (!fn_gles_swap) {
        if (!gles_handle) gles_handle = dlopen("libGLESv2.so", 2);
        if (gles_handle) fn_gles_swap = (void (*)(void))dlsym(gles_handle, "unapk_gles_emit_swap");
    }
    if (fn_gles_swap) fn_gles_swap();
    return 1;
}
unsigned int eglSwapInterval(void *dpy, int interval) { (void)dpy; (void)interval; return 1; }
unsigned int eglTerminate(void *dpy) { (void)dpy; return 1; }
