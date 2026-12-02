#include <stddef.h>
typedef int int32_t;
typedef long ssize_t;
typedef long off_t;
typedef unsigned long long uint64_t;
typedef long long int64_t;
typedef unsigned short uint16_t;
typedef unsigned char uint8_t;

extern char *getenv(const char *name);
extern long strtol(const char *nptr, char **endptr, int base);
extern int snprintf(char *buf, size_t sz, const char *fmt, ...);
extern void *malloc(size_t sz);
extern void free(void *p);
extern int open(const char *path, int flags, ...);
extern ssize_t read(int fd, void *buf, size_t count);
extern off_t lseek(int fd, off_t offset, int whence);
extern int close(int fd);
extern void *opendir(const char *name);
extern void *readdir(void *dirp);
extern int closedir(void *dirp);

struct bionic_dirent {
    uint64_t d_ino;
    int64_t d_off;
    uint16_t d_reclen;
    uint8_t d_type;
    char d_name[256];
};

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

/* ---- Generic AAssetManager backed by /mnt/work/app/apk_assets/assets ---- */
static int dummy_asset_mgr = 0x5555;
typedef struct {
    int fd;
    off_t len;
} SimpleAsset;

void *AAssetManager_fromJava(void *env, void *assetManager) {
    (void)env; (void)assetManager;
    return &dummy_asset_mgr;
}

void *AAssetManager_open(void *mgr, const char *filename, int mode) {
    (void)mgr; (void)mode;
    if (!filename) return NULL;
    while (*filename == '/') filename++;
    char path[1024];
    snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", filename);
    int fd = open(path, 0 /* O_RDONLY */);
    if (fd < 0) return NULL;
    off_t len = lseek(fd, 0, 2 /* SEEK_END */);
    lseek(fd, 0, 0 /* SEEK_SET */);
    SimpleAsset *a = (SimpleAsset *)malloc(sizeof(SimpleAsset));
    if (!a) { close(fd); return NULL; }
    a->fd = fd;
    a->len = (len >= 0) ? len : 0;
    return a;
}

int AAsset_read(void *asset, void *buf, size_t count) {
    SimpleAsset *a = (SimpleAsset *)asset;
    if (!a || a->fd < 0 || !buf) return -1;
    ssize_t r = read(a->fd, buf, count);
    return (int)r;
}

off_t AAsset_seek(void *asset, off_t offset, int whence) {
    SimpleAsset *a = (SimpleAsset *)asset;
    if (!a || a->fd < 0) return -1;
    return lseek(a->fd, offset, whence);
}

off_t AAsset_getLength(void *asset) {
    SimpleAsset *a = (SimpleAsset *)asset;
    return a ? a->len : 0;
}

void AAsset_close(void *asset) {
    SimpleAsset *a = (SimpleAsset *)asset;
    if (!a) return;
    if (a->fd >= 0) close(a->fd);
    free(a);
}

void *AAssetManager_openDir(void *mgr, const char *dirName) {
    (void)mgr;
    const char *sub = dirName ? dirName : "";
    while (*sub == '/') sub++;
    char path[1024];
    if (*sub) snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets/%s", sub);
    else snprintf(path, sizeof(path), "/mnt/work/app/apk_assets/assets");
    return opendir(path);
}

const char *AAssetDir_getNextFileName(void *assetDir) {
    if (!assetDir) return NULL;
    struct bionic_dirent *de;
    while ((de = (struct bionic_dirent *)readdir(assetDir))) {
        if (de->d_name[0] == '.' && (de->d_name[1] == 0 || (de->d_name[1] == '.' && de->d_name[2] == 0)))
            continue;
        return de->d_name;
    }
    return NULL;
}

void AAssetDir_close(void *assetDir) {
    if (assetDir) closedir(assetDir);
}
