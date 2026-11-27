#include <stddef.h>
typedef int int32_t;
typedef long ssize_t;

extern char *getenv(const char *name);
extern long strtol(const char *nptr, char **endptr, int base);

static int32_t env_dim(const char *k, int32_t def) {
    const char *s = getenv(k);
    if (!s || !*s) return def;
    long v = strtol(s, NULL, 10);
    return (v > 0 && v <= 8192) ? (int32_t)v : def;
}

static int dummy_window = 0x1111;
static int dummy_looper = 0x2222;
static int dummy_sensor_mgr = 0x3333;
static int dummy_sensor_q = 0x4444;

int AInputEvent_getDeviceId(const void *e) { (void)e; return 0; }
int AInputEvent_getType(const void *e) { (void)e; return 0; }
int AKeyEvent_getAction(const void *e) { (void)e; return 0; }
int AKeyEvent_getKeyCode(const void *e) { (void)e; return 0; }
int AKeyEvent_getMetaState(const void *e) { (void)e; return 0; }

void *ALooper_forThread(void) { return &dummy_looper; }
void *ALooper_prepare(int opts) { (void)opts; return &dummy_looper; }

void ANativeWindow_acquire(void *w) { (void)w; }
void *ANativeWindow_fromSurface(void *env, void *surface) { (void)env; (void)surface; return &dummy_window; }
int32_t ANativeWindow_getWidth(void *w) { (void)w; return env_dim("UNAPK_W", 720); }
int32_t ANativeWindow_getHeight(void *w) { (void)w; return env_dim("UNAPK_H", 1280); }
int32_t ANativeWindow_getFormat(void *w) { (void)w; return 1; }
void ANativeWindow_release(void *w) { (void)w; }
int32_t ANativeWindow_setBuffersGeometry(void *w, int32_t width, int32_t height, int32_t format) {
    (void)w; (void)width; (void)height; (void)format;
    return 0;
}
int32_t ANativeWindow_lock(void *w, void *outBuffer, void *inOutDirtyBounds) {
    (void)w; (void)outBuffer; (void)inOutDirtyBounds;
    return 0;
}
int32_t ANativeWindow_unlockAndPost(void *w) { (void)w; return 0; }

int ASensorEventQueue_disableSensor(void *q, const void *s) { (void)q; (void)s; return 0; }
int ASensorEventQueue_enableSensor(void *q, const void *s) { (void)q; (void)s; return 0; }
ssize_t ASensorEventQueue_getEvents(void *q, void *events, size_t count) { (void)q; (void)events; (void)count; return 0; }
int ASensorEventQueue_hasEvents(void *q) { (void)q; return 0; }
int ASensorEventQueue_setEventRate(void *q, const void *s, int32_t usec) { (void)q; (void)s; (void)usec; return 0; }

void *ASensorManager_createEventQueue(void *m, void *looper, int ident, void *cb, void *data) {
    (void)m; (void)looper; (void)ident; (void)cb; (void)data;
    return &dummy_sensor_q;
}
int ASensorManager_destroyEventQueue(void *m, void *q) { (void)m; (void)q; return 0; }
const void *ASensorManager_getDefaultSensor(void *m, int type) { (void)m; (void)type; return NULL; }
void *ASensorManager_getInstance(void) { return &dummy_sensor_mgr; }
int ASensorManager_getSensorList(void *m, void **list) { (void)m; if (list) *list = NULL; return 0; }

int ASensor_getMinDelay(const void *s) { (void)s; return 0; }
const char *ASensor_getName(const void *s) { (void)s; return "stub"; }
float ASensor_getResolution(const void *s) { (void)s; return 0.0f; }
int ASensor_getType(const void *s) { (void)s; return 0; }
const char *ASensor_getVendor(const void *s) { (void)s; return "stub"; }
