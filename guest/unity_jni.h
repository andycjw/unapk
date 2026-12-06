/* Thread-safe JNI runtime for the Unity host: object table, local frames,
 * SharedPreferences store, method/field dispatch and the JNI/VM tables.
 * Extracted from unity_host.c — internal header, included once by unity_host.c.
 * Requires host_common.h. The UniWebView/UnityWebRequest case handlers it
 * delegates to are defined later in unity_webview.h / unity_uwr.h. */
#ifndef UNAPK_UNITY_JNI_H
#define UNAPK_UNITY_JNI_H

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


/* Case handlers extracted to unity_uwr.h / unity_webview.h (included later). */
static int unity_uwr_run_case(void *target, JObj *obj, const char *cls, const char *name, JMemberID *m, const jvalue *args, int nargs, jvalue *out);
static int unity_wv_iface_case(void *target, JObj *obj, const char *cls, const char *name, JMemberID *m, const jvalue *args, int nargs, jvalue *out);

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

    /* com/unity3d/player/UnityWebRequest.run() — streaming implementation in unity_uwr.h */
    if (strcmp(cls, "com/unity3d/player/UnityWebRequest") == 0 && strcmp(name, "run") == 0) {
        jvalue ur;
        if (unity_uwr_run_case(target, obj, cls, name, m, args, nargs, &ur)) return ur;
    }

    /* com/onevcat/uniwebview/UniWebViewInterface — DOM iframe webview, implementation
     * in unity_webview.h. Events back to managed code go through
     * UniWebViewAndroidStaticListener.OnJavaMessage("<name>@<method>@<param>"). */
    if (strcmp(cls, "com/onevcat/uniwebview/UniWebViewInterface") == 0) {
        jvalue wr;
        if (unity_wv_iface_case(target, obj, cls, name, m, args, nargs, &wr)) return wr;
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
                struct host_bionic_dirent *de;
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
            host_mkdirs_p(p); res.z = 1; return res;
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
            host_input_send_json("{\"t\":\"softinput\",\"open\":true,\"text\":\"%s\"}", txt);
            return res;
        }
        if (strcmp(name, "hideSoftInput") == 0) {
            dprintf(2, "[UnityPlayer.hideSoftInput]\n");
            host_input_send_json("{\"t\":\"softinput\",\"open\":false}");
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
            host_input_send_json("{\"t\":\"alert\",\"title\":\"%s\",\"msg\":\"%s\",\"pos\":\"%s\",\"neg\":\"%s\"}", jt, jm, jp, jn);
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

#endif /* UNAPK_UNITY_JNI_H */
