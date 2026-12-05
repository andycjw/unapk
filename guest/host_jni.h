/* Minimal reusable JNIEnv + JavaVM shim for unapk Bionic native hosts
 * (e.g. ka3d_host.c, retro_host.c). Include after host_common.h. */
#ifndef UNAPK_HOST_JNI_H
#define UNAPK_HOST_JNI_H

typedef union {
    uint8_t z; int8_t b; uint16_t c; int16_t s;
    int32_t i; int64_t j; float f; double d; void *l;
} jvalue;

enum { JOK_CLS = 1, JOK_OBJ = 2, JOK_STR = 3, JOK_BARR = 4, JOK_MID = 5 };

typedef struct {
    int kind;
    int is_global;
    int slot; /* index into g_jni_objs, or -1 if not table-tracked */
    char *s1; /* class name / utf8 string / method name */
    char *s2; /* method sig */
    char *s3; /* declaring class for method */
    uint8_t *bytes;
    int32_t len;
} JObj;

typedef struct {
    const char *default_obj_class;
    void *(*on_new_object)(void *cls, void *mid, va_list *ap, const jvalue *args);
    jvalue (*on_call_method)(int is_static, void *target, void *mid, va_list *ap, const jvalue *args);
} HostJniHooks;

#ifndef HOST_JNI_MAX_OBJS
#define HOST_JNI_MAX_OBJS 32768
#endif

static JObj *g_jni_objs[HOST_JNI_MAX_OBJS];
static int g_jni_nobjs = 0;    /* live object count (ka3d prints this as [fdbg] nobjs=) */
static int g_jni_hiwater = 0;  /* append end of g_jni_objs; slots before it may be live or free */
static int g_jni_freehead = -1; /* head of free-slot chain; a free slot holds (JObj *)(long)next_idx, chain ends at -1 */
static JObj **g_jni_cls_cache = NULL;
static int g_jni_ncls = 0, g_jni_cls_cap = 0;
static JObj **g_jni_mid_cache = NULL;
static int g_jni_nmids = 0, g_jni_mid_cap = 0;
static host_mutex_t g_jni_mtx;
static HostJniHooks g_jni_hooks;

static void *g_jni_env;
static void *g_java_vm;
static void *g_jni_table[256];
static void *g_vm_table[16];

/* Caller must hold g_jni_mtx. */
static JObj *jni_mk_obj_locked(int kind, const char *s1, const char *s2, const char *s3) {
    JObj *o = (JObj *)calloc(1, sizeof(JObj));
    if (!o) return NULL;
    o->kind = kind;
    o->slot = -1;
    if (s1) o->s1 = strdup(s1);
    if (s2) o->s2 = strdup(s2);
    if (s3) o->s3 = strdup(s3);
    int slot = -1;
    if (g_jni_freehead >= 0) {
        slot = g_jni_freehead;
        g_jni_freehead = (int)(long)g_jni_objs[slot];
    } else if (g_jni_hiwater < HOST_JNI_MAX_OBJS) {
        slot = g_jni_hiwater++;
    }
    if (slot >= 0) {
        g_jni_objs[slot] = o;
        o->slot = slot;
    }
    g_jni_nobjs++;
    return o;
}

static JObj *jni_mk_obj(int kind, const char *s1, const char *s2, const char *s3) {
    HOST_MTX_LOCK(g_jni_mtx);
    JObj *o = jni_mk_obj_locked(kind, s1, s2, s3);
    HOST_MTX_UNLOCK(g_jni_mtx);
    return o;
}

/* Atomically validates and reclaims a heap JObj's table slot, then frees it.
 * want_global: 0 for DeleteLocalRef (object must be non-global), 1 for
 * DeleteGlobalRef (object must be global; is_global is cleared in the same
 * critical section). If the slot-occupant or global-state validation fails
 * (duplicate/concurrent delete, or a stack JObj aliasing a slot index),
 * nothing is freed. Memory is released outside the lock. */
static void hjni_free_obj(JObj *j, int want_global) {
    if (!j) return;
    int owned = 0;
    HOST_MTX_LOCK(g_jni_mtx);
    if (j->slot >= 0 && j->slot < HOST_JNI_MAX_OBJS && g_jni_objs[j->slot] == j &&
        (want_global ? j->is_global : !j->is_global)) {
        j->is_global = 0;
        g_jni_objs[j->slot] = (JObj *)(long)g_jni_freehead;
        g_jni_freehead = j->slot;
        if (g_jni_nobjs > 0) g_jni_nobjs--;
        owned = 1;
    }
    HOST_MTX_UNLOCK(g_jni_mtx);
    if (!owned) return;
    if (j->s1) free(j->s1);
    if (j->s2) free(j->s2);
    if (j->s3) free(j->s3);
    if (j->bytes) free(j->bytes);
    free(j);
}

static void *jni_mk_str(const char *s) { return jni_mk_obj(JOK_STR, s ? s : "", NULL, NULL); }

static void *jni_mk_cls(const char *nm) {
    if (!nm) nm = "java/lang/Object";
    HOST_MTX_LOCK(g_jni_mtx);
    for (int i = 0; i < g_jni_ncls; i++) {
        if (g_jni_cls_cache[i]->s1 && strcmp(g_jni_cls_cache[i]->s1, nm) == 0) {
            void *r = g_jni_cls_cache[i];
            HOST_MTX_UNLOCK(g_jni_mtx);
            return r;
        }
    }
    if (g_jni_ncls >= g_jni_cls_cap) {
        int ncap = g_jni_cls_cap ? g_jni_cls_cap * 2 : 64;
        JObj **nc = (JObj **)realloc(g_jni_cls_cache, (size_t)ncap * sizeof(JObj *));
        if (nc) { g_jni_cls_cache = nc; g_jni_cls_cap = ncap; }
    }
    JObj *c = jni_mk_obj_locked(JOK_CLS, nm, NULL, NULL);
    if (c) {
        c->is_global = 1;
        if (g_jni_ncls < g_jni_cls_cap) g_jni_cls_cache[g_jni_ncls++] = c;
    }
    HOST_MTX_UNLOCK(g_jni_mtx);
    return c;
}

static void *jni_mk_barr(const uint8_t *data, int32_t len) {
    if (len < 0) len = 0;
    JObj *o = jni_mk_obj(JOK_BARR, NULL, NULL, NULL);
    if (!o) return NULL;
    o->bytes = (uint8_t *)malloc((size_t)(len > 0 ? len : 1));
    if (!o->bytes) { o->len = 0; return o; }
    if (data && len > 0) memcpy(o->bytes, data, (size_t)len);
    else if (len > 0) memset(o->bytes, 0, (size_t)len);
    o->len = len;
    return o;
}

/* ---- Core JNIEnv methods ---- */
static void *hjni_unimpl_stub(void *e, ...) { (void)e; return NULL; }
static int32_t hjni_GetVersion(void *e) { (void)e; return 0x00010006; }
static void *hjni_FindClass(void *e, const char *nm) { (void)e; return jni_mk_cls(nm); }
static void *hjni_GetSuperclass(void *e, void *c) { (void)e; (void)c; return jni_mk_cls("java/lang/Object"); }
static uint8_t hjni_IsAssignableFrom(void *e, void *a, void *b) { (void)e; (void)a; (void)b; return 1; }
static int32_t hjni_Throw(void *e, void *x) { (void)e; (void)x; return 0; }
static int32_t hjni_ThrowNew(void *e, void *c, const char *m) { (void)e; (void)c; dprintf(2, "[jni] ThrowNew: %s\n", m ? m : ""); return 0; }
static void *hjni_ExceptionOccurred(void *e) { (void)e; return NULL; }
static void hjni_ExceptionDescribe(void *e) { (void)e; }
static void hjni_ExceptionClear(void *e) { (void)e; }
static uint8_t hjni_ExceptionCheck(void *e) { (void)e; return 0; }
static int32_t hjni_PushLocalFrame(void *e, int32_t c) { (void)e; (void)c; return 0; }
static void *hjni_PopLocalFrame(void *e, void *r) { (void)e; return r; }
static void *hjni_NewGlobalRef(void *e, void *o) { (void)e; if (o) ((JObj *)o)->is_global = 1; return o; }
static void hjni_DeleteGlobalRef(void *e, void *o) {
    (void)e;
    JObj *j = (JObj *)o;
    if (!j || j->kind == JOK_CLS || j->kind == JOK_MID || j->slot < 0) return;
    if (j->slot >= HOST_JNI_MAX_OBJS || g_jni_objs[j->slot] != j) return;
    hjni_free_obj(j, 1);
}
static void hjni_DeleteLocalRef(void *e, void *o) {
    (void)e;
    JObj *j = (JObj *)o;
    if (!j || j->kind == JOK_CLS || j->kind == JOK_MID || j->slot < 0) return;
    if (j->slot >= HOST_JNI_MAX_OBJS || g_jni_objs[j->slot] != j) return;
    hjni_free_obj(j, 0);
}
static uint8_t hjni_IsSameObject(void *e, void *a, void *b) { (void)e; return a == b ? 1 : 0; }
static void *hjni_NewLocalRef(void *e, void *o) { (void)e; return o; }
static int32_t hjni_EnsureLocalCapacity(void *e, int32_t c) { (void)e; (void)c; return 0; }
static void *hjni_AllocObject(void *e, void *c) {
    (void)e;
    JObj *cl = (JObj *)c;
    return jni_mk_obj(JOK_OBJ, (cl && cl->s1) ? cl->s1 : "java/lang/Object", NULL, NULL);
}
static void *hjni_GetObjectClass(void *e, void *o) {
    (void)e;
    JObj *j = (JObj *)o;
    if (j && j->kind == JOK_OBJ && j->s1) return jni_mk_cls(j->s1);
    if (j && j->kind == JOK_STR) return jni_mk_cls("java/lang/String");
    return jni_mk_cls(g_jni_hooks.default_obj_class ? g_jni_hooks.default_obj_class : "java/lang/Object");
}
static uint8_t hjni_IsInstanceOf(void *e, void *o, void *c) { (void)e; (void)o; (void)c; return 1; }

static void *hjni_GetMethodID(void *e, void *c, const char *nm, const char *sig) {
    (void)e;
    JObj *cl = (JObj *)c;
    const char *cn = (cl && cl->s1) ? cl->s1 : "?";
    if (!nm) nm = "";
    if (!sig) sig = "";
    HOST_MTX_LOCK(g_jni_mtx);
    for (int i = 0; i < g_jni_nmids; i++) {
        JObj *m = g_jni_mid_cache[i];
        if (m->s1 && m->s2 && m->s3 &&
            strcmp(m->s1, nm) == 0 && strcmp(m->s2, sig) == 0 && strcmp(m->s3, cn) == 0) {
            HOST_MTX_UNLOCK(g_jni_mtx);
            return m;
        }
    }
    if (g_jni_nmids >= g_jni_mid_cap) {
        int ncap = g_jni_mid_cap ? g_jni_mid_cap * 2 : 256;
        JObj **nc = (JObj **)realloc(g_jni_mid_cache, (size_t)ncap * sizeof(JObj *));
        if (nc) { g_jni_mid_cache = nc; g_jni_mid_cap = ncap; }
    }
    JObj *m = NULL;
    if (g_jni_nmids < g_jni_mid_cap) {
        m = jni_mk_obj_locked(JOK_MID, nm, sig, cn);
        if (m) {
            m->is_global = 1;
            g_jni_mid_cache[g_jni_nmids++] = m;
        }
    }
    HOST_MTX_UNLOCK(g_jni_mtx);
    /* OOM fallback: non-interned MID (never freed, but bounded by distinct methods). */
    if (!m) {
        m = jni_mk_obj(JOK_MID, nm, sig, cn);
        if (m) m->is_global = 1;
    }
    return m;
}

static void *hjni_NewObjectV(void *e, void *cls, void *mid, va_list ap) {
    (void)e;
    if (g_jni_hooks.on_new_object) {
        va_list copy;
        va_copy(copy, ap);
        void *r = g_jni_hooks.on_new_object(cls, mid, &copy, NULL);
        va_end(copy);
        if (r) return r;
    }
    JObj *cl = (JObj *)cls;
    return jni_mk_obj(JOK_OBJ, (cl && cl->s1) ? cl->s1 : "java/lang/Object", NULL, NULL);
}
static void *hjni_NewObject(void *e, void *cls, void *mid, ...) {
    va_list ap; va_start(ap, mid);
    void *r = hjni_NewObjectV(e, cls, mid, ap);
    va_end(ap);
    return r;
}
static void *hjni_NewObjectA(void *e, void *cls, void *mid, const jvalue *args) {
    (void)e;
    if (g_jni_hooks.on_new_object) {
        void *r = g_jni_hooks.on_new_object(cls, mid, NULL, args);
        if (r) return r;
    }
    JObj *cl = (JObj *)cls;
    return jni_mk_obj(JOK_OBJ, (cl && cl->s1) ? cl->s1 : "java/lang/Object", NULL, NULL);
}

static jvalue hjni_dispatch_v(int is_static, void *target, void *mid, va_list ap) {
    jvalue z;
    memset(&z, 0, sizeof(z));
    if (!g_jni_hooks.on_call_method) return z;
    va_list copy;
    va_copy(copy, ap);
    z = g_jni_hooks.on_call_method(is_static, target, mid, &copy, NULL);
    va_end(copy);
    return z;
}
static jvalue hjni_dispatch_a(int is_static, void *target, void *mid, const jvalue *args) {
    jvalue z;
    memset(&z, 0, sizeof(z));
    if (!g_jni_hooks.on_call_method) return z;
    return g_jni_hooks.on_call_method(is_static, target, mid, NULL, args);
}

#define DEF_JNI_CALL(NAME, RET, FIELD, IS_STATIC) \
    static RET hjni_##NAME##V(void *e, void *t, void *m, va_list ap) { (void)e; return hjni_dispatch_v(IS_STATIC, t, m, ap).FIELD; } \
    static RET hjni_##NAME(void *e, void *t, void *m, ...) { va_list ap; va_start(ap, m); RET r = hjni_##NAME##V(e, t, m, ap); va_end(ap); return r; } \
    static RET hjni_##NAME##A(void *e, void *t, void *m, const jvalue *a) { (void)e; return hjni_dispatch_a(IS_STATIC, t, m, a).FIELD; }

DEF_JNI_CALL(CallObjectMethod,        void *,  l, 0)
DEF_JNI_CALL(CallBooleanMethod,       uint8_t, z, 0)
DEF_JNI_CALL(CallIntMethod,           int32_t, i, 0)
DEF_JNI_CALL(CallLongMethod,          int64_t, j, 0)
DEF_JNI_CALL(CallFloatMethod,         float,   f, 0)
DEF_JNI_CALL(CallDoubleMethod,        double,  d, 0)
DEF_JNI_CALL(CallStaticObjectMethod,  void *,  l, 1)
DEF_JNI_CALL(CallStaticBooleanMethod, uint8_t, z, 1)
DEF_JNI_CALL(CallStaticIntMethod,     int32_t, i, 1)
DEF_JNI_CALL(CallStaticLongMethod,    int64_t, j, 1)
DEF_JNI_CALL(CallStaticFloatMethod,   float,   f, 1)
DEF_JNI_CALL(CallStaticDoubleMethod,  double,  d, 1)
#undef DEF_JNI_CALL

static void hjni_CallVoidMethodV(void *e, void *t, void *m, va_list ap) { (void)e; (void)hjni_dispatch_v(0, t, m, ap); }
static void hjni_CallVoidMethod(void *e, void *t, void *m, ...) { va_list ap; va_start(ap, m); hjni_CallVoidMethodV(e, t, m, ap); va_end(ap); }
static void hjni_CallVoidMethodA(void *e, void *t, void *m, const jvalue *a) { (void)e; (void)hjni_dispatch_a(0, t, m, a); }
static void hjni_CallStaticVoidMethodV(void *e, void *t, void *m, va_list ap) { (void)e; (void)hjni_dispatch_v(1, t, m, ap); }
static void hjni_CallStaticVoidMethod(void *e, void *t, void *m, ...) { va_list ap; va_start(ap, m); hjni_CallStaticVoidMethodV(e, t, m, ap); va_end(ap); }
static void hjni_CallStaticVoidMethodA(void *e, void *t, void *m, const jvalue *a) { (void)e; (void)hjni_dispatch_a(1, t, m, a); }

static void *hjni_GetObjectField(void *e, void *o, void *f) { (void)e; (void)o; (void)f; return NULL; }
static uint8_t hjni_GetBooleanField(void *e, void *o, void *f) { (void)e; (void)o; (void)f; return 0; }
static int32_t hjni_GetIntField(void *e, void *o, void *f) { (void)e; (void)o; (void)f; return 0; }

/* ---- Strings & Byte Arrays ---- */
static void *hjni_NewString(void *e, const uint16_t *u, int32_t len) {
    (void)e;
    if (!u || len <= 0) return jni_mk_str("");
    char *buf = (char *)malloc((size_t)len * 3 + 1);
    if (!buf) return jni_mk_str("");
    size_t o = 0;
    for (int32_t i = 0; i < len; i++) {
        uint16_t c = u[i];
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
    void *r = jni_mk_str(buf);
    free(buf);
    return r;
}
static int32_t hjni_GetStringLength(void *e, void *s) {
    (void)e;
    JObj *j = (JObj *)s;
    return (j && j->s1) ? (int32_t)strlen(j->s1) : 0;
}
static const uint16_t *hjni_GetStringChars(void *e, void *s, uint8_t *ic) {
    (void)e;
    if (ic) *ic = 1;
    JObj *j = (JObj *)s;
    const char *src = (j && j->s1) ? j->s1 : "";
    size_t n = strlen(src);
    uint16_t *out = (uint16_t *)malloc((n + 1) * sizeof(uint16_t));
    if (!out) return NULL;
    for (size_t i = 0; i <= n; i++) out[i] = (uint8_t)src[i];
    return out;
}
static void hjni_ReleaseStringChars(void *e, void *s, const uint16_t *c) {
    (void)e; (void)s;
    if (c) free((void *)c);
}
static void *hjni_NewStringUTF(void *e, const char *s) { (void)e; return jni_mk_str(s); }
static int32_t hjni_GetStringUTFLength(void *e, void *s) {
    (void)e;
    JObj *j = (JObj *)s;
    return (j && j->s1) ? (int32_t)strlen(j->s1) : 0;
}
static const char *hjni_GetStringUTFChars(void *e, void *s, uint8_t *ic) {
    (void)e;
    if (ic) *ic = 0;
    JObj *j = (JObj *)s;
    return (j && j->s1) ? j->s1 : "";
}
static void hjni_ReleaseStringUTFChars(void *e, void *s, const char *c) { (void)e; (void)s; (void)c; }
static void hjni_GetStringUTFRegion(void *e, void *s, int32_t start, int32_t len, char *buf) {
    (void)e;
    JObj *j = (JObj *)s;
    if (!buf || start < 0 || len < 0) return;
    const char *src = (j && j->s1) ? j->s1 : "";
    int32_t sl = (int32_t)strlen(src);
    if (start >= sl) { buf[0] = 0; return; }
    if (start + len > sl) len = sl - start;
    memcpy(buf, src + start, (size_t)len);
    buf[len] = 0;
}

static int32_t hjni_GetArrayLength(void *e, void *a) {
    (void)e;
    JObj *j = (JObj *)a;
    return (j && j->kind == JOK_BARR) ? j->len : 0;
}
static void *hjni_NewByteArray(void *e, int32_t len) { (void)e; return jni_mk_barr(NULL, len); }
static void *hjni_GetByteArrayElements(void *e, void *a, uint8_t *ic) {
    (void)e;
    if (ic) *ic = 0;
    JObj *j = (JObj *)a;
    return (j && j->kind == JOK_BARR) ? j->bytes : NULL;
}
static void hjni_ReleaseByteArrayElements(void *e, void *a, void *el, int32_t m) { (void)e; (void)a; (void)el; (void)m; }
static void hjni_GetByteArrayRegion(void *e, void *a, int32_t start, int32_t len, void *buf) {
    (void)e;
    JObj *j = (JObj *)a;
    if (!j || j->kind != JOK_BARR || !j->bytes || !buf || start < 0 || len <= 0) return;
    if (start >= j->len) return;
    if (start + len > j->len) len = j->len - start;
    memcpy(buf, j->bytes + start, (size_t)len);
}
static void hjni_SetByteArrayRegion(void *e, void *a, int32_t start, int32_t len, const void *buf) {
    (void)e;
    JObj *j = (JObj *)a;
    if (!j || j->kind != JOK_BARR || !j->bytes || !buf || start < 0 || len <= 0) return;
    if (start >= j->len) return;
    if (start + len > j->len) len = j->len - start;
    memcpy(j->bytes + start, buf, (size_t)len);
}
static void *hjni_GetPrimitiveArrayCritical(void *e, void *a, uint8_t *ic) {
    return hjni_GetByteArrayElements(e, a, ic);
}
static void hjni_ReleasePrimitiveArrayCritical(void *e, void *a, void *el, int32_t m) { (void)e; (void)a; (void)el; (void)m; }
static int32_t hjni_RegisterNatives(void *e, void *c, const void *m, int32_t n) { (void)e; (void)c; (void)m; (void)n; return 0; }
static int32_t hjni_GetJavaVM(void *e, void **vm) { (void)e; if (vm) *vm = &g_java_vm; return 0; }

/* ---- JavaVM ---- */
static int32_t hvm_DestroyJavaVM(void *vm) { (void)vm; return 0; }
static int32_t hvm_AttachCurrentThread(void *vm, void **penv, void *a) { (void)vm; (void)a; if (penv) *penv = &g_jni_env; return 0; }
static int32_t hvm_DetachCurrentThread(void *vm) { (void)vm; return 0; }
static int32_t hvm_GetEnv(void *vm, void **penv, int32_t ver) { (void)vm; (void)ver; if (penv) *penv = &g_jni_env; return 0; }

static void host_jni_init(const HostJniHooks *hooks) {
    HOST_MTX_INIT(g_jni_mtx);
    memset(&g_jni_hooks, 0, sizeof(g_jni_hooks));
    if (hooks) g_jni_hooks = *hooks;

    for (int i = 0; i < 256; i++) g_jni_table[i] = (void *)hjni_unimpl_stub;
    g_jni_table[4]   = (void *)hjni_GetVersion;
    g_jni_table[6]   = (void *)hjni_FindClass;
    g_jni_table[10]  = (void *)hjni_GetSuperclass;
    g_jni_table[11]  = (void *)hjni_IsAssignableFrom;
    g_jni_table[13]  = (void *)hjni_Throw;
    g_jni_table[14]  = (void *)hjni_ThrowNew;
    g_jni_table[15]  = (void *)hjni_ExceptionOccurred;
    g_jni_table[16]  = (void *)hjni_ExceptionDescribe;
    g_jni_table[17]  = (void *)hjni_ExceptionClear;
    g_jni_table[19]  = (void *)hjni_PushLocalFrame;
    g_jni_table[20]  = (void *)hjni_PopLocalFrame;
    g_jni_table[21]  = (void *)hjni_NewGlobalRef;
    g_jni_table[22]  = (void *)hjni_DeleteGlobalRef;
    g_jni_table[23]  = (void *)hjni_DeleteLocalRef;
    g_jni_table[24]  = (void *)hjni_IsSameObject;
    g_jni_table[25]  = (void *)hjni_NewLocalRef;
    g_jni_table[26]  = (void *)hjni_EnsureLocalCapacity;
    g_jni_table[27]  = (void *)hjni_AllocObject;
    g_jni_table[28]  = (void *)hjni_NewObject;
    g_jni_table[29]  = (void *)hjni_NewObjectV;
    g_jni_table[30]  = (void *)hjni_NewObjectA;
    g_jni_table[31]  = (void *)hjni_GetObjectClass;
    g_jni_table[32]  = (void *)hjni_IsInstanceOf;
    g_jni_table[33]  = (void *)hjni_GetMethodID;
    /* Instance Call*Method */
    g_jni_table[34]  = (void *)hjni_CallObjectMethod;  g_jni_table[35] = (void *)hjni_CallObjectMethodV;  g_jni_table[36] = (void *)hjni_CallObjectMethodA;
    g_jni_table[37]  = (void *)hjni_CallBooleanMethod; g_jni_table[38] = (void *)hjni_CallBooleanMethodV; g_jni_table[39] = (void *)hjni_CallBooleanMethodA;
    g_jni_table[49]  = (void *)hjni_CallIntMethod;     g_jni_table[50] = (void *)hjni_CallIntMethodV;     g_jni_table[51] = (void *)hjni_CallIntMethodA;
    g_jni_table[52]  = (void *)hjni_CallLongMethod;    g_jni_table[53] = (void *)hjni_CallLongMethodV;    g_jni_table[54] = (void *)hjni_CallLongMethodA;
    g_jni_table[55]  = (void *)hjni_CallFloatMethod;   g_jni_table[56] = (void *)hjni_CallFloatMethodV;   g_jni_table[57] = (void *)hjni_CallFloatMethodA;
    g_jni_table[58]  = (void *)hjni_CallDoubleMethod;  g_jni_table[59] = (void *)hjni_CallDoubleMethodV;  g_jni_table[60] = (void *)hjni_CallDoubleMethodA;
    g_jni_table[61]  = (void *)hjni_CallVoidMethod;    g_jni_table[62] = (void *)hjni_CallVoidMethodV;    g_jni_table[63] = (void *)hjni_CallVoidMethodA;
    /* Instance Fields */
    g_jni_table[94]  = (void *)hjni_GetMethodID;
    g_jni_table[95]  = (void *)hjni_GetObjectField;
    g_jni_table[96]  = (void *)hjni_GetBooleanField;
    g_jni_table[100] = (void *)hjni_GetIntField;
    /* Static Call*Method & Fields */
    g_jni_table[113] = (void *)hjni_GetMethodID;
    g_jni_table[114] = (void *)hjni_CallStaticObjectMethod;  g_jni_table[115] = (void *)hjni_CallStaticObjectMethodV;  g_jni_table[116] = (void *)hjni_CallStaticObjectMethodA;
    g_jni_table[117] = (void *)hjni_CallStaticBooleanMethod; g_jni_table[118] = (void *)hjni_CallStaticBooleanMethodV; g_jni_table[119] = (void *)hjni_CallStaticBooleanMethodA;
    g_jni_table[129] = (void *)hjni_CallStaticIntMethod;     g_jni_table[130] = (void *)hjni_CallStaticIntMethodV;     g_jni_table[131] = (void *)hjni_CallStaticIntMethodA;
    g_jni_table[132] = (void *)hjni_CallStaticLongMethod;    g_jni_table[133] = (void *)hjni_CallStaticLongMethodV;    g_jni_table[134] = (void *)hjni_CallStaticLongMethodA;
    g_jni_table[135] = (void *)hjni_CallStaticFloatMethod;   g_jni_table[136] = (void *)hjni_CallStaticFloatMethodV;   g_jni_table[137] = (void *)hjni_CallStaticFloatMethodA;
    g_jni_table[138] = (void *)hjni_CallStaticDoubleMethod;  g_jni_table[139] = (void *)hjni_CallStaticDoubleMethodV;  g_jni_table[140] = (void *)hjni_CallStaticDoubleMethodA;
    g_jni_table[141] = (void *)hjni_CallStaticVoidMethod;    g_jni_table[142] = (void *)hjni_CallStaticVoidMethodV;    g_jni_table[143] = (void *)hjni_CallStaticVoidMethodA;
    g_jni_table[144] = (void *)hjni_GetMethodID;
    g_jni_table[145] = (void *)hjni_GetObjectField;
    g_jni_table[146] = (void *)hjni_GetBooleanField;
    g_jni_table[150] = (void *)hjni_GetIntField;
    /* Strings & Arrays */
    g_jni_table[163] = (void *)hjni_NewString;
    g_jni_table[164] = (void *)hjni_GetStringLength;
    g_jni_table[165] = (void *)hjni_GetStringChars;
    g_jni_table[166] = (void *)hjni_ReleaseStringChars;
    g_jni_table[167] = (void *)hjni_NewStringUTF;
    g_jni_table[168] = (void *)hjni_GetStringUTFLength;
    g_jni_table[169] = (void *)hjni_GetStringUTFChars;
    g_jni_table[170] = (void *)hjni_ReleaseStringUTFChars;
    g_jni_table[171] = (void *)hjni_GetArrayLength;
    g_jni_table[176] = (void *)hjni_NewByteArray;
    g_jni_table[184] = (void *)hjni_GetByteArrayElements;
    g_jni_table[192] = (void *)hjni_ReleaseByteArrayElements;
    g_jni_table[200] = (void *)hjni_GetByteArrayRegion;
    g_jni_table[208] = (void *)hjni_SetByteArrayRegion;
    g_jni_table[215] = (void *)hjni_RegisterNatives;
    g_jni_table[219] = (void *)hjni_GetJavaVM;
    g_jni_table[221] = (void *)hjni_GetStringUTFRegion;
    g_jni_table[222] = (void *)hjni_GetPrimitiveArrayCritical;
    g_jni_table[223] = (void *)hjni_ReleasePrimitiveArrayCritical;
    g_jni_table[228] = (void *)hjni_ExceptionCheck;
    g_jni_env = g_jni_table;

    for (int i = 0; i < 16; i++) g_vm_table[i] = (void *)hjni_unimpl_stub;
    g_vm_table[3] = (void *)hvm_DestroyJavaVM;
    g_vm_table[4] = (void *)hvm_AttachCurrentThread;
    g_vm_table[5] = (void *)hvm_DetachCurrentThread;
    g_vm_table[6] = (void *)hvm_GetEnv;
    g_vm_table[7] = (void *)hvm_AttachCurrentThread;
    g_java_vm = g_vm_table;
}

#endif /* UNAPK_HOST_JNI_H */
