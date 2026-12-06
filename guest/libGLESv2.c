#include <stddef.h>

typedef unsigned char uint8_t;
typedef signed char int8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef int int32_t;
typedef unsigned long long uint64_t;
typedef long long int64_t;
typedef unsigned long uintptr_t;
typedef long ssize_t;

extern void *malloc(size_t sz);
extern void *realloc(void *p, size_t sz);
extern void free(void *p);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern size_t strlen(const char *s);
extern int strcmp(const char *a, const char *b);
extern int strncmp(const char *a, const char *b, size_t n);
extern char *getenv(const char *name);
extern long strtol(const char *s, char **end, int base);
extern int dprintf(int fd, const char *fmt, ...);
extern int socket(int domain, int type, int protocol);
extern int connect(int fd, const void *addr, uint32_t addrlen);
extern ssize_t write(int fd, const void *buf, size_t count);
extern int close(int fd);
extern int sched_yield(void);

#define AF_VSOCK 40
#define SOCK_STREAM 1
#define VMADDR_CID_HOST 2
#define GLES_VSOCK_PORT 5000

struct sockaddr_vm_s {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

static uint64_t next_id = 16;
static uint64_t stat_draws = 0;
static uint64_t stat_tex = 0;
static uint64_t stat_progs = 0;
static uint8_t *map_scratch = NULL;
#define MAP_SCRATCH_SZ ((size_t)4 << 20)

/* Lazily allocate the 4 MiB map scratch on first use; CAS so concurrent
 * first-use on two threads leaks nothing. Returns NULL on malloc failure. */
static uint8_t *get_map_scratch(void) {
    uint8_t *p = (uint8_t *)__atomic_load_n(&map_scratch, __ATOMIC_ACQUIRE);
    if (p) return p;
    uint8_t *n = (uint8_t *)malloc(MAP_SCRATCH_SZ);
    if (!n) return NULL;
    uint8_t *expected = NULL;
    if (__atomic_compare_exchange_n(&map_scratch, &expected, n, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return n;
    free(n);
    return expected;
}
static int32_t g_unpack_align = 4;

/* Mapped buffer tracking for glMapBufferRange/OES -> glBufferSubData on unmap */
typedef struct {
    int active;
    uint32_t target;
    ssize_t offset;
    ssize_t length;
} MapState;
static MapState g_map_array = {0, 0, 0, 0};
static MapState g_map_elem = {0, 0, 0, 0};

/* ---- vsock command stream ---- */
static volatile int g_lock = 0;
static int g_vsock_inited = 0;
static int g_vsock_fd = -1;
static uint8_t g_txbuf[256 * 1024];
static size_t g_txlen = 0;

static void gl_lock(void) {
    int spins = 0;
    while (__atomic_exchange_n(&g_lock, 1, __ATOMIC_ACQUIRE)) {
        /* the lock is held across blocking vsock writes: yield so a
         * descheduled holder can finish instead of burning a timeslice */
        if (++spins >= 32) { sched_yield(); spins = 0; }
    }
}
static void gl_unlock(void) {
    __atomic_store_n(&g_lock, 0, __ATOMIC_RELEASE);
}

static void vsock_write_all_locked(const uint8_t *p, size_t n) {
    if (g_vsock_fd < 0 || !p || n == 0) return;
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(g_vsock_fd, p + off, n - off);
        if (w <= 0) {
            dprintf(2, "[gles-vsock] write failed w=%ld off=%zu/%zu\n", (long)w, off, n);
            close(g_vsock_fd);
            g_vsock_fd = -1;
            return;
        }
        off += (size_t)w;
    }
}

static void vsock_flush_locked(void) {
    if (g_txlen > 0) {
        vsock_write_all_locked(g_txbuf, g_txlen);
        g_txlen = 0;
    }
}

static void vsock_ensure_locked(void) {
    if (g_vsock_inited) return;
    g_vsock_inited = 1;
    const char *e = getenv("UNAPK_GLES_VSOCK");
    if (!e || e[0] != '1') return;
    int fd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) {
        dprintf(2, "[gles-vsock] socket(AF_VSOCK) failed\n");
        return;
    }
    struct sockaddr_vm_s svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK;
    svm.svm_cid = VMADDR_CID_HOST;
    svm.svm_port = GLES_VSOCK_PORT;
    if (connect(fd, &svm, (uint32_t)sizeof(svm)) != 0) {
        dprintf(2, "[gles-vsock] connect(cid=2,port=%u) failed\n", GLES_VSOCK_PORT);
        close(fd);
        return;
    }
    g_vsock_fd = fd;
    dprintf(2, "[gles-vsock] connected fd=%d -> cid=2 port=%u\n", fd, GLES_VSOCK_PORT);
}

static void vsock_append_locked(const void *src, size_t n) {
    if (g_vsock_fd < 0 || n == 0) return;
    if (n >= sizeof(g_txbuf)) {
        vsock_flush_locked();
        vsock_write_all_locked((const uint8_t *)src, n);
        return;
    }
    if (g_txlen + n > sizeof(g_txbuf)) {
        vsock_flush_locked();
    }
    memcpy(g_txbuf + g_txlen, src, n);
    g_txlen += n;
}

/* Compact binary GLES opcode protocol (v2) streamed over AF_VSOCK:5000 */
enum {
    OP_GEN_TEX = 1, OP_GEN_BUF = 2, OP_GEN_FB = 3, OP_GEN_RB = 4, OP_GEN_VAO = 5,
    OP_DEL_TEX = 6, OP_DEL_BUF = 7, OP_DEL_FB = 8, OP_DEL_RB = 9, OP_DEL_VAO = 10,
    OP_CREATE_SHADER = 11, OP_CREATE_PROG = 12, OP_SHADER_SRC = 13, OP_COMPILE_SHADER = 14,
    OP_ATTACH_SHADER = 15, OP_DETACH_SHADER = 16, OP_DEL_SHADER = 17, OP_DEL_PROG = 18,
    OP_LINK_PROG = 19, OP_USE_PROG = 20, OP_BIND_ATTRIB_LOC = 21, OP_GET_UNI_LOC = 22,
    OP_BIND_TEX = 23, OP_ACTIVE_TEX = 24, OP_BIND_BUF = 25, OP_BUF_DATA = 26, OP_BUF_SUB_DATA = 27,
    OP_ENABLE_VAA = 28, OP_DISABLE_VAA = 29, OP_VERTEX_ATTRIB_PTR = 30,
    OP_DRAW_ELEMS = 31, OP_DRAW_ARRAYS = 32,
    OP_TEX_IMG_2D = 33, OP_TEX_SUB_IMG_2D = 34, OP_COMP_TEX_IMG_2D = 35, OP_COMP_TEX_SUB_IMG_2D = 36,
    OP_COPY_TEX_IMG_2D = 37, OP_COPY_TEX_SUB_IMG_2D = 38,
    OP_TEX_PARAM_I = 39, OP_TEX_PARAM_F = 40, OP_TEX_STOR_2D = 41, OP_TEX_STOR_3D = 42, OP_GEN_MIPMAP = 43,
    OP_CLEAR = 44, OP_CLEAR_COLOR = 45, OP_CLEAR_DEPTH = 46, OP_CLEAR_STENCIL = 47,
    OP_VIEWPORT = 48, OP_SCISSOR = 49, OP_ENABLE = 50, OP_DISABLE = 51,
    OP_DEPTH_MASK = 52, OP_DEPTH_FUNC = 53, OP_COLOR_MASK = 54,
    OP_BLEND_FUNC = 55, OP_BLEND_FUNC_SEP = 56, OP_BLEND_EQ = 57, OP_BLEND_EQ_SEP = 58, OP_BLEND_COLOR = 59,
    OP_STENCIL_FUNC = 60, OP_STENCIL_FUNC_SEP = 61, OP_STENCIL_OP = 62, OP_STENCIL_OP_SEP = 63,
    OP_STENCIL_MASK = 64, OP_STENCIL_MASK_SEP = 65,
    OP_CULL_FACE = 66, OP_FRONT_FACE = 67, OP_LINE_WIDTH = 68, OP_PIXEL_STORE_I = 69,
    OP_POLY_OFFSET = 70, OP_SAMPLE_COV = 71, OP_HINT = 72,
    OP_BIND_FB = 73, OP_FB_TEX_2D = 74, OP_BIND_RB = 75, OP_RB_STOR = 76, OP_RB_STOR_MS = 77,
    OP_FB_RB = 78, OP_BIND_VAO = 79, OP_BLIT_FB = 80, OP_READ_BUF = 81, OP_DRAW_BUFS = 82, OP_SWAP = 83,
    OP_UNI_1I = 84, OP_UNI_2I = 85, OP_UNI_3I = 86, OP_UNI_4I = 87,
    OP_UNI_1F = 88, OP_UNI_2F = 89, OP_UNI_3F = 90, OP_UNI_4F = 91,
    OP_UNI_1IV = 92, OP_UNI_2IV = 93, OP_UNI_3IV = 94, OP_UNI_4IV = 95,
    OP_UNI_1FV = 96, OP_UNI_2FV = 97, OP_UNI_3FV = 98, OP_UNI_4FV = 99,
    OP_UNI_MAT2 = 100, OP_UNI_MAT3 = 101, OP_UNI_MAT4 = 102,
    OP_DRAW_ELEMS_INST = 103, OP_DRAW_ARRAYS_INST = 104, OP_VERTEX_ATTRIB_DIVISOR = 105,
    OP_UPLOAD_ATTRIB = 106,
};

/* Guest-side GL state cache to suppress redundant per-draw calls before vsock */
static uint32_t st_prog = 0xffffffffu;
static uint32_t st_act_unit = 0;
static uint32_t st_tex2d[16] = {
    0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,
    0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu
};
static uint32_t st_ab = 0xffffffffu, st_eb = 0xffffffffu, st_fb = 0xffffffffu;
static int32_t st_vp[4] = {-1,-1,-1,-1};
static int32_t st_sc[4] = {-1,-1,-1,-1};
static int st_dmask = -1, st_dfunc = -1, st_cull = -1, st_fface = -1;
static int st_cmask = -1;
static uint32_t st_bfn[4] = {0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu};
static uint32_t st_beq[2] = {0xffffffffu,0xffffffffu};
static int8_t st_cap_blend = -1, st_cap_depth = -1, st_cap_sciss = -1, st_cap_cull = -1, st_cap_stenc = -1;

static int8_t *cap_slot(uint32_t cap) {
    switch (cap) {
        case 0x0BE2: return &st_cap_blend; /* GL_BLEND */
        case 0x0B71: return &st_cap_depth; /* GL_DEPTH_TEST */
        case 0x0C11: return &st_cap_sciss; /* GL_SCISSOR_TEST */
        case 0x0B44: return &st_cap_cull;  /* GL_CULL_FACE */
        case 0x0B90: return &st_cap_stenc; /* GL_STENCIL_TEST */
        default: return NULL;
    }
}

static void emit_op(uint8_t op, uint8_t nx, const uint32_t *xs,
                    uint8_t nf, const float *fs,
                    const void *pay, uint32_t plen, int flush_now) {
    gl_lock();
    vsock_ensure_locked();
    if (g_vsock_fd < 0) {
        gl_unlock();
        return;
    }
    uint8_t has_pay = (pay && plen > 0) ? 1 : 0;
    uint32_t hdr[16];
    uint8_t *hb = (uint8_t *)hdr;
    hb[0] = op;
    hb[1] = nx;
    hb[2] = nf;
    hb[3] = has_pay;
    size_t pos = 4;
    if (nx > 0) { memcpy(hb + pos, xs, (size_t)nx * 4); pos += (size_t)nx * 4; }
    if (nf > 0) { memcpy(hb + pos, fs, (size_t)nf * 4); pos += (size_t)nf * 4; }
    if (has_pay) { memcpy(hb + pos, &plen, 4); pos += 4; }
    vsock_append_locked(hb, pos);
    if (has_pay) vsock_append_locked(pay, plen);
    if (flush_now || g_txlen >= 128 * 1024) vsock_flush_locked();
    gl_unlock();
}

static inline void emit_x0(uint8_t op) { emit_op(op, 0, NULL, 0, NULL, NULL, 0, 0); }
static inline void emit_x1(uint8_t op, uint32_t a) { uint32_t x[1] = {a}; emit_op(op, 1, x, 0, NULL, NULL, 0, 0); }
static inline void emit_x2(uint8_t op, uint32_t a, uint32_t b) { uint32_t x[2] = {a, b}; emit_op(op, 2, x, 0, NULL, NULL, 0, 0); }
static inline void emit_x3(uint8_t op, uint32_t a, uint32_t b, uint32_t c) { uint32_t x[3] = {a, b, c}; emit_op(op, 3, x, 0, NULL, NULL, 0, 0); }
static inline void emit_x4(uint8_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { uint32_t x[4] = {a, b, c, d}; emit_op(op, 4, x, 0, NULL, NULL, 0, 0); }
static inline void emit_x5(uint8_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) { uint32_t x[5] = {a, b, c, d, e}; emit_op(op, 5, x, 0, NULL, NULL, 0, 0); }
static inline void emit_x6(uint8_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) { uint32_t x[6] = {a, b, c, d, e, f}; emit_op(op, 6, x, 0, NULL, NULL, 0, 0); }

void unapk_gles_emit_swap(void) {
    emit_op(OP_SWAP, 0, NULL, 0, NULL, NULL, 0, 1);
}

void unapk_gles_flush(void) {
    gl_lock();
    vsock_flush_locked();
    gl_unlock();
}

void unapk_gles_stats(uint64_t *draws, uint64_t *tex, uint64_t *progs) {
    if (draws) *draws = __atomic_load_n(&stat_draws, __ATOMIC_RELAXED);
    if (tex) *tex = __atomic_load_n(&stat_tex, __ATOMIC_RELAXED);
    if (progs) *progs = __atomic_load_n(&stat_progs, __ATOMIC_RELAXED);
}

static uint32_t mint_id(void) {
    return (uint32_t)__atomic_fetch_add(&next_id, 1, __ATOMIC_RELAXED);
}

static void gen_ids(int32_t n, uint32_t *out) {
    if (!out || n <= 0) return;
    for (int32_t i = 0; i < n; i++) out[i] = mint_id();
}

/* ---- Local GLSL reflection tables (for glGetProgramiv + glGetActiveUniform/Attrib) ---- */
#define MAX_SHADERS 512
#define MAX_PROGS   256
#define MAX_DECLS   128
#define MAX_NAME    128

typedef struct {
    uint32_t id;
    uint32_t type;
    char *src;
    size_t len;
} ShaderEnt;

typedef struct {
    char name[MAX_NAME];
    uint32_t gltype;
    int32_t arrsize;
} DeclEnt;

typedef struct {
    uint32_t id;
    uint32_t shaders[8];
    int nshaders;
    DeclEnt unis[MAX_DECLS];
    int nunis;
    DeclEnt attrs[MAX_DECLS];
    int nattrs;
    char bound_names[16][MAX_NAME];
    int32_t bound_locs[16];
    int nbound;
} ProgEnt;

static ShaderEnt g_shaders[MAX_SHADERS];
static int g_nshaders = 0;
static ProgEnt g_progs[MAX_PROGS];
static int g_nprogs = 0;

static ShaderEnt *find_shader_locked(uint32_t id, int create) {
    for (int i = 0; i < g_nshaders; i++) if (g_shaders[i].id == id) return &g_shaders[i];
    if (create) {
        for (int i = 0; i < g_nshaders; i++) {
            if (g_shaders[i].id == 0) {
                ShaderEnt *s = &g_shaders[i];
                memset(s, 0, sizeof(*s));
                s->id = id;
                return s;
            }
        }
        if (g_nshaders < MAX_SHADERS) {
            ShaderEnt *s = &g_shaders[g_nshaders++];
            memset(s, 0, sizeof(*s));
            s->id = id;
            return s;
        }
    }
    return NULL;
}

static ProgEnt *find_prog_locked(uint32_t id, int create) {
    for (int i = 0; i < g_nprogs; i++) if (g_progs[i].id == id) return &g_progs[i];
    if (create) {
        for (int i = 0; i < g_nprogs; i++) {
            if (g_progs[i].id == 0) {
                ProgEnt *p = &g_progs[i];
                memset(p, 0, sizeof(*p));
                p->id = id;
                return p;
            }
        }
        if (g_nprogs < MAX_PROGS) {
            ProgEnt *p = &g_progs[g_nprogs++];
            memset(p, 0, sizeof(*p));
            p->id = id;
            return p;
        }
    }
    return NULL;
}

static uint32_t glsl_type_enum(const char *t) {
    if (strcmp(t, "float") == 0) return 0x1406;
    if (strcmp(t, "vec2") == 0) return 0x8B50;
    if (strcmp(t, "vec3") == 0) return 0x8B51;
    if (strcmp(t, "vec4") == 0) return 0x8B52;
    if (strcmp(t, "int") == 0) return 0x1404;
    if (strcmp(t, "ivec2") == 0) return 0x8B53;
    if (strcmp(t, "ivec3") == 0) return 0x8B54;
    if (strcmp(t, "ivec4") == 0) return 0x8B55;
    if (strcmp(t, "bool") == 0) return 0x8B56;
    if (strcmp(t, "bvec2") == 0) return 0x8B57;
    if (strcmp(t, "bvec3") == 0) return 0x8B58;
    if (strcmp(t, "bvec4") == 0) return 0x8B59;
    if (strcmp(t, "mat2") == 0) return 0x8B5A;
    if (strcmp(t, "mat3") == 0) return 0x8B5B;
    if (strcmp(t, "mat4") == 0) return 0x8B5C;
    if (strcmp(t, "sampler2D") == 0) return 0x8B5E;
    if (strcmp(t, "sampler3D") == 0 || strcmp(t, "sampler3DOES") == 0) return 0x8B5F;
    if (strcmp(t, "samplerCube") == 0) return 0x8B60;
    if (strcmp(t, "sampler2DShadow") == 0) return 0x8B62;
    return 0x1406;
}

static int is_ident_ch(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

static int is_qual(const char *t) {
    return strcmp(t, "highp") == 0 || strcmp(t, "mediump") == 0 || strcmp(t, "lowp") == 0 ||
           strcmp(t, "const") == 0 || strcmp(t, "invariant") == 0 || strcmp(t, "centroid") == 0 ||
           strcmp(t, "flat") == 0 || strcmp(t, "smooth") == 0;
}

static int is_type_kw(const char *t) {
    return strcmp(t, "float") == 0 || strcmp(t, "int") == 0 || strcmp(t, "bool") == 0 ||
           strcmp(t, "vec2") == 0 || strcmp(t, "vec3") == 0 || strcmp(t, "vec4") == 0 ||
           strcmp(t, "mat2") == 0 || strcmp(t, "mat3") == 0 || strcmp(t, "mat4") == 0;
}

static void add_decl(DeclEnt *arr, int *cnt, const char *name, uint32_t ty, int32_t sz) {
    char final_name[MAX_NAME];
    size_t nl = strlen(name);
    if (nl >= MAX_NAME - 4) nl = MAX_NAME - 5;
    memcpy(final_name, name, nl);
    final_name[nl] = 0;
    if (sz > 1 && (nl < 3 || strcmp(final_name + nl - 3, "[0]") != 0)) {
        final_name[nl] = '['; final_name[nl+1] = '0'; final_name[nl+2] = ']'; final_name[nl+3] = 0;
    }
    for (int i = 0; i < *cnt; i++) {
        if (strcmp(arr[i].name, final_name) == 0) return;
    }
    if (*cnt < MAX_DECLS) {
        DeclEnt *e = &arr[(*cnt)++];
        memcpy(e->name, final_name, sizeof(e->name));
        e->gltype = ty;
        e->arrsize = sz;
    }
}

static void parse_glsl_decls(const char *src, size_t len, const char *kw, DeclEnt *out, int *cnt) {
    if (!src || len == 0) return;
    /* Strip comments & preprocessor lines */
    char *clean = (char *)malloc(len + 2);
    if (!clean) return;
    size_t cl = 0;
    int line_start = 1;
    for (size_t i = 0; i < len; ) {
        char c = src[i];
        if (line_start && c == '#') {
            while (i < len && src[i] != '\n') i++;
            clean[cl++] = '\n';
            if (i < len) i++;
            line_start = 1;
            continue;
        }
        if (c == '/' && i + 1 < len && src[i+1] == '/') {
            while (i < len && src[i] != '\n') i++;
            clean[cl++] = '\n';
            if (i < len) i++;
            line_start = 1;
            continue;
        }
        if (c == '/' && i + 1 < len && src[i+1] == '*') {
            i += 2;
            while (i + 1 < len && !(src[i] == '*' && src[i+1] == '/')) i++;
            if (i + 1 < len) i += 2;
            clean[cl++] = ' ';
            continue;
        }
        if (c == '\n') line_start = 1;
        else if (c != ' ' && c != '\t' && c != '\r') line_start = 0;
        clean[cl++] = c;
        i++;
    }
    clean[cl] = 0;

    /* Tokenize (heap buffer; static storage cost 128 KiB per-library BSS) */
    char (*toks)[MAX_NAME] = (char (*)[MAX_NAME])malloc((size_t)1024 * MAX_NAME);
    if (!toks) { free(clean); return; }
    int ntoks = 0;
    for (size_t i = 0; i < cl && ntoks < 1024; ) {
        char c = clean[i];
        if (is_ident_ch(c)) {
            int k = 0;
            while (i < cl && is_ident_ch(clean[i])) {
                if (k < MAX_NAME - 1) toks[ntoks][k++] = clean[i];
                i++;
            }
            toks[ntoks][k] = 0;
            ntoks++;
        } else if (c == '[' || c == ']' || c == ';' || c == ',') {
            toks[ntoks][0] = c; toks[ntoks][1] = 0;
            ntoks++;
            i++;
        } else {
            i++;
        }
    }
    free(clean);

    for (int i = 0; i < ntoks; ) {
        if (strcmp(toks[i], kw) == 0 && i + 2 < ntoks) {
            int j = i + 1;
            while (j < ntoks && is_qual(toks[j])) j++;
            if (j + 1 >= ntoks) break;
            const char *ty = toks[j++];
            uint32_t glty = glsl_type_enum(ty);
            while (j < ntoks && strcmp(toks[j], ";") != 0) {
                if (strcmp(toks[j], ",") == 0) { j++; continue; }
                const char *nm = toks[j];
                int32_t sz = 1;
                int k = j + 1;
                if (k < ntoks && strcmp(toks[k], "[") == 0) {
                    if (k + 1 < ntoks) {
                        int32_t v = 0;
                        const char *p = toks[k + 1];
                        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
                        if (v > 0) sz = v;
                    }
                    k += 3;
                }
                if (((nm[0] >= 'a' && nm[0] <= 'z') || (nm[0] >= 'A' && nm[0] <= 'Z') || nm[0] == '_') &&
                    !is_type_kw(nm)) {
                    add_decl(out, cnt, nm, glty, sz);
                }
                j = k;
            }
            i = j;
        } else {
            i++;
        }
    }
    free(toks);
}

/* ---- Texture byte size helper ---- */
static size_t tex_bytes(int32_t w, int32_t h, uint32_t fmt, uint32_t ty) {
    if (w <= 0 || h <= 0) return 0;
    size_t bpp = 4;
    if (ty == 0x8363 || ty == 0x8033 || ty == 0x8034) {
        bpp = 2; /* 565 / 4444 / 5551 */
    } else {
        size_t ch = 4;
        switch (fmt) {
            case 0x1906: case 0x1909: case 0x1903: case 0x1902: ch = 1; break; /* ALPHA/LUMINANCE/RED/DEPTH */
            case 0x190A: case 0x8227: ch = 2; break; /* LUMINANCE_ALPHA/RG */
            case 0x1907: case 0x8051: ch = 3; break; /* RGB */
            default: ch = 4; break; /* RGBA / BGRA / DEPTH_STENCIL */
        }
        size_t tsz = 1;
        if (ty == 0x1406 || ty == 0x1405 || ty == 0x84FA) tsz = 4; /* FLOAT/UINT/UINT_24_8 */
        else if (ty == 0x1403 || ty == 0x140B || ty == 0x8D61) tsz = 2; /* USHORT/HALF_FLOAT */
        bpp = ch * tsz;
    }
    size_t align = (g_unpack_align > 0) ? (size_t)g_unpack_align : 4;
    size_t row = ((size_t)w * bpp + align - 1) & ~(align - 1);
    return row * (size_t)h;
}

/* ---- Queries ---- */
const uint8_t *glGetString(uint32_t name) {
    switch (name) {
        case 0x1F00: return (const uint8_t *)"unkernel";
        case 0x1F01: return (const uint8_t *)"unkernel GLES";
        case 0x1F02: return (const uint8_t *)"OpenGL ES 3.0 unkernel";
        case 0x8B8C: return (const uint8_t *)"OpenGL ES GLSL ES 3.00";
        case 0x1F03: return (const uint8_t *)(
            "GL_OES_depth_texture GL_OES_packed_depth_stencil "
            "GL_OES_rgb8_rgba8 GL_OES_standard_derivatives "
            "GL_OES_texture_npot GL_OES_vertex_half_float "
            "GL_OES_vertex_array_object GL_OES_element_index_uint "
            "GL_OES_mapbuffer GL_OES_fbo_render_mipmap "
            "GL_EXT_texture_format_BGRA8888 GL_EXT_texture_type_2_10_10_10_REV "
            "GL_EXT_texture_compression_dxt1 GL_EXT_texture_compression_s3tc "
            "GL_EXT_texture_compression_rgtc GL_EXT_texture_compression_bptc "
            "GL_OES_compressed_ETC1_RGB8_texture "
            "GL_KHR_texture_compression_astc_ldr "
            "GL_EXT_sRGB GL_EXT_sRGB_write_control "
            "GL_EXT_draw_buffers "
            "GL_EXT_color_buffer_float GL_EXT_color_buffer_half_float "
            "GL_EXT_shader_texture_lod GL_EXT_shadow_samplers "
            "GL_APPLE_texture_max_level GL_EXT_texture_storage "
            "GL_NV_pack_subimage GL_EXT_unpack_subimage "
            "GL_EXT_robustness GL_EXT_texture_filter_anisotropic "
            "GL_EXT_texture_rg GL_EXT_texture_float "
            "GL_EXT_texture_half_float GL_EXT_render_snorm "
            "GL_KHR_parallel_shader_compile GL_EXT_instanced_arrays"
        );
        default: return (const uint8_t *)"";
    }
}

const uint8_t *glGetStringi(uint32_t name, uint32_t index) {
    (void)name; (void)index;
    return (const uint8_t *)"";
}

/* Default framebuffer dimensions for viewport/scissor queries before the
 * first glViewport/glScissor call. Parsed once from UNAPK_W/UNAPK_H. */
static int g_defw = 0, g_defh = 0;
static void def_dims(void) {
    if (g_defw > 0) return;
    int w = 720, h = 1280;
    const char *e = getenv("UNAPK_W");
    if (e && *e) { long v = strtol(e, NULL, 10); if (v > 0 && v < 65536) w = (int)v; }
    e = getenv("UNAPK_H");
    if (e && *e) { long v = strtol(e, NULL, 10); if (v > 0 && v < 65536) h = (int)v; }
    g_defw = w; g_defh = h;
}

void glGetIntegerv(uint32_t pname, int32_t *data) {
    if (!data) return;
    /* Multi-element queries: viewport/scissor report the env-sized defaults
     * until first use (negative width is illegal GL, so st_vp[2] < 0 means unset). */
    if (pname == 0x0BA2) { /* GL_VIEWPORT */
        def_dims();
        int set = st_vp[2] >= 0;
        data[0] = set ? st_vp[0] : 0;
        data[1] = set ? st_vp[1] : 0;
        data[2] = set ? st_vp[2] : g_defw;
        data[3] = set ? st_vp[3] : g_defh;
        return;
    }
    if (pname == 0x0C10) { /* GL_SCISSOR_BOX */
        def_dims();
        int set = st_sc[2] >= 0;
        data[0] = set ? st_sc[0] : 0;
        data[1] = set ? st_sc[1] : 0;
        data[2] = set ? st_sc[2] : g_defw;
        data[3] = set ? st_sc[3] : g_defh;
        return;
    }
    if (pname == 0x0D3A) { /* GL_MAX_VIEWPORT_DIMS */
        data[0] = 4096; data[1] = 4096;
        return;
    }
    int32_t v = 8;
    switch (pname) {
        case 0x0D33: v = 16384; break;
        case 0x84E8: v = 16384; break;
        case 0x8869: v = 16; break;
        case 0x8872: v = 16; break;
        case 0x8B4D: v = 32; break;
        case 0x8B4C: v = 16; break;
        case 0x8D57: v = 4; break;
        case 0x8DFB: v = 1; break;
        case 0x8B4A: v = 256; break;
        case 0x8B4B: v = 32; break;
        case 0x8B49: v = 256; break;
        case 0x8073: v = 256; break;
        case 0x851C: v = 4096; break;
        case 0x821D: v = 0; break;
        case 0x86A2: v = 0; break;
        case 0x821B: v = 3; break;
        case 0x821C: v = 0; break;
        case 0x8824: v = 4; break;
        case 0x8CDF: v = 4; break;
        /* Tracked bindings: 0xffffffffu is the internal not-yet-bound sentinel;
         * the true GL default binding in each case is 0. */
        case 0x8CA6: v = (st_fb == 0xffffffffu) ? 0 : (int32_t)st_fb; break;          /* GL_FRAMEBUFFER_BINDING */
        case 0x8B8D: v = (st_prog == 0xffffffffu) ? 0 : (int32_t)st_prog; break;      /* GL_CURRENT_PROGRAM */
        case 0x8894: v = (st_ab == 0xffffffffu) ? 0 : (int32_t)st_ab; break;          /* GL_ARRAY_BUFFER_BINDING */
        case 0x8895: v = (st_eb == 0xffffffffu) ? 0 : (int32_t)st_eb; break;          /* GL_ELEMENT_ARRAY_BUFFER_BINDING */
        case 0x84E0: v = 0x84C0 + (int32_t)st_act_unit; break;                        /* GL_ACTIVE_TEXTURE (enum, not unit index) */
        case 0x8069: v = (st_act_unit < 16 && st_tex2d[st_act_unit] != 0xffffffffu)   /* GL_TEXTURE_BINDING_2D */
                         ? (int32_t)st_tex2d[st_act_unit] : 0; break;
        case 0x0CF5: v = g_unpack_align; break;                                       /* GL_UNPACK_ALIGNMENT */
        default: v = 8; break;
    }
    *data = v;
}

void glGetFloatv(uint32_t pname, float *data) { (void)pname; if (data) *data = 0.0f; }
void glGetBooleanv(uint32_t pname, uint8_t *data) { (void)pname; if (data) *data = 0; }
uint32_t glGetError(void) { return 0; }
uint32_t glCheckFramebufferStatus(uint32_t target) { (void)target; return 0x8CD5; }

/* ---- Shaders & Programs ---- */
uint32_t glCreateShader(uint32_t type) {
    uint32_t id = mint_id();
    gl_lock();
    ShaderEnt *s = find_shader_locked(id, 1);
    if (s) s->type = type;
    gl_unlock();
    emit_x2(OP_CREATE_SHADER, type, id);
    return id;
}

uint32_t glCreateProgram(void) {
    __atomic_fetch_add(&stat_progs, 1, __ATOMIC_RELAXED);
    uint32_t id = mint_id();
    gl_lock();
    find_prog_locked(id, 1);
    gl_unlock();
    emit_x1(OP_CREATE_PROG, id);
    return id;
}

void glShaderSource(uint32_t sh, int32_t cnt, const char **str, const int32_t *len) {
    if (cnt <= 0 || !str) return;
    size_t total = 0;
    for (int32_t i = 0; i < cnt; i++) {
        size_t sl = (len && len[i] >= 0) ? (size_t)len[i] : (str[i] ? strlen(str[i]) : 0);
        total += sl + 1;
    }
    char *cat = (char *)malloc(total + 1);
    if (!cat) return;
    size_t pos = 0;
    for (int32_t i = 0; i < cnt; i++) {
        size_t sl = (len && len[i] >= 0) ? (size_t)len[i] : (str[i] ? strlen(str[i]) : 0);
        if (str[i] && sl > 0) { memcpy(cat + pos, str[i], sl); pos += sl; }
        cat[pos++] = 0;
    }
    /* Save plain concatenated copy (with newlines between strings) for reflection */
    char *plain = (char *)malloc(pos + 1);
    if (plain) {
        for (size_t i = 0; i < pos; i++) plain[i] = cat[i] ? cat[i] : '\n';
        plain[pos] = 0;
        gl_lock();
        ShaderEnt *s = find_shader_locked(sh, 1);
        if (s) {
            if (s->src) free(s->src);
            s->src = plain;
            s->len = pos;
        } else {
            free(plain);
        }
        gl_unlock();
    }
    uint32_t x[1] = {sh};
    emit_op(OP_SHADER_SRC, 1, x, 0, NULL, cat, (uint32_t)pos, 0);
    free(cat);
}

void glCompileShader(uint32_t sh) { emit_x1(OP_COMPILE_SHADER, sh); }

void glAttachShader(uint32_t p, uint32_t s) {
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 1);
    if (pe && pe->nshaders < 8) pe->shaders[pe->nshaders++] = s;
    gl_unlock();
    emit_x2(OP_ATTACH_SHADER, p, s);
}

void glDetachShader(uint32_t p, uint32_t s) {
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 0);
    if (pe) {
        int out = 0;
        for (int i = 0; i < pe->nshaders; i++) if (pe->shaders[i] != s) pe->shaders[out++] = pe->shaders[i];
        pe->nshaders = out;
    }
    gl_unlock();
    emit_x2(OP_DETACH_SHADER, p, s);
}

void glBindAttribLocation(uint32_t p, uint32_t idx, const char *name) {
    if (!name) return;
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 1);
    if (pe && pe->nbound < 16) {
        size_t nl = strlen(name);
        if (nl >= MAX_NAME) nl = MAX_NAME - 1;
        memcpy(pe->bound_names[pe->nbound], name, nl);
        pe->bound_names[pe->nbound][nl] = 0;
        pe->bound_locs[pe->nbound] = (int32_t)idx;
        pe->nbound++;
    }
    gl_unlock();
    uint32_t x[2] = {p, idx};
    emit_op(OP_BIND_ATTRIB_LOC, 2, x, 0, NULL, name, (uint32_t)(strlen(name) + 1), 0);
}

void glLinkProgram(uint32_t p) {
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 1);
    if (pe) {
        pe->nunis = 0;
        pe->nattrs = 0;
        for (int i = 0; i < pe->nshaders; i++) {
            ShaderEnt *se = find_shader_locked(pe->shaders[i], 0);
            if (se && se->src) {
                parse_glsl_decls(se->src, se->len, "uniform", pe->unis, &pe->nunis);
                if (se->type == 0x8B31 /* VERTEX_SHADER */ || se->type == 0) {
                    parse_glsl_decls(se->src, se->len, "attribute", pe->attrs, &pe->nattrs);
                    parse_glsl_decls(se->src, se->len, "in", pe->attrs, &pe->nattrs);
                }
            }
        }
    }
    gl_unlock();
    emit_x1(OP_LINK_PROG, p);
}

void glDeleteShader(uint32_t s) {
    gl_lock();
    ShaderEnt *se = find_shader_locked(s, 0);
    if (se) {
        if (se->src) { free(se->src); se->src = NULL; }
        se->len = 0;
        se->id = 0; /* slot reusable; minted ids start at 16 so 0 never collides */
    }
    gl_unlock();
    emit_x1(OP_DEL_SHADER, s);
}
void glDeleteProgram(uint32_t p) {
    if (st_prog == p) st_prog = 0xffffffffu;
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 0);
    if (pe) pe->id = 0; /* ProgEnt holds no heap pointers; slot reusable */
    gl_unlock();
    emit_x1(OP_DEL_PROG, p);
}
void glUseProgram(uint32_t p) {
    if (st_prog == p) return;
    st_prog = p;
    emit_x1(OP_USE_PROG, p);
}

void glGetShaderiv(uint32_t sh, uint32_t pname, int32_t *params) {
    if (!params) return;
    if (pname == 0x8B81) *params = 1;      /* GL_COMPILE_STATUS */
    else if (pname == 0x8B84) *params = 0; /* GL_INFO_LOG_LENGTH */
    else if (pname == 0x8B4F) {
        gl_lock();
        ShaderEnt *s = find_shader_locked(sh, 0);
        *params = s ? (int32_t)s->type : 0x8B31;
        gl_unlock();
    } else if (pname == 0x8B88) {
        gl_lock();
        ShaderEnt *s = find_shader_locked(sh, 0);
        *params = (s && s->src) ? (int32_t)(s->len + 1) : 0;
        gl_unlock();
    } else *params = 1;
}

void glGetProgramiv(uint32_t p, uint32_t pname, int32_t *params) {
    if (!params) return;
    if (pname == 0x8B82) { *params = 1; return; }      /* LINK_STATUS */
    if (pname == 0x8B84) { *params = 0; return; }      /* INFO_LOG_LENGTH */
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 0);
    int32_t v = 0;
    if (pname == 0x8B86) { /* ACTIVE_UNIFORMS */
        v = pe ? pe->nunis : 0;
    } else if (pname == 0x8B89) { /* ACTIVE_ATTRIBUTES */
        v = pe ? pe->nattrs : 0;
    } else if (pname == 0x8B87) { /* ACTIVE_UNIFORM_MAX_LENGTH */
        v = 1;
        if (pe) for (int i = 0; i < pe->nunis; i++) { int32_t l = (int32_t)strlen(pe->unis[i].name) + 1; if (l > v) v = l; }
    } else if (pname == 0x8B8A) { /* ACTIVE_ATTRIBUTE_MAX_LENGTH */
        v = 1;
        if (pe) for (int i = 0; i < pe->nattrs; i++) { int32_t l = (int32_t)strlen(pe->attrs[i].name) + 1; if (l > v) v = l; }
    } else if (pname == 0x8B85) { /* ATTACHED_SHADERS */
        v = pe ? pe->nshaders : 2;
    } else if (pname == 0x8B83) { /* VALIDATE_STATUS */
        v = 1;
    } else {
        v = 0;
    }
    gl_unlock();
    *params = v;
}

void glGetActiveUniform(uint32_t p, uint32_t idx, int32_t bs, int32_t *len, int32_t *sz, uint32_t *ty, char *nm) {
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 0);
    if (pe && (int)idx < pe->nunis) {
        DeclEnt *e = &pe->unis[idx];
        size_t nl = strlen(e->name);
        if (len) *len = (int32_t)nl;
        if (sz) *sz = e->arrsize;
        if (ty) *ty = e->gltype;
        if (nm && bs > 0) {
            size_t w = ((size_t)(bs - 1) < nl) ? (size_t)(bs - 1) : nl;
            memcpy(nm, e->name, w);
            nm[w] = 0;
        }
    } else {
        if (len) *len = 0;
        if (sz) *sz = 0;
        if (ty) *ty = 0;
        if (nm && bs > 0) nm[0] = 0;
    }
    gl_unlock();
}

void glGetActiveAttrib(uint32_t p, uint32_t idx, int32_t bs, int32_t *len, int32_t *sz, uint32_t *ty, char *nm) {
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 0);
    if (pe && (int)idx < pe->nattrs) {
        DeclEnt *e = &pe->attrs[idx];
        size_t nl = strlen(e->name);
        if (len) *len = (int32_t)nl;
        if (sz) *sz = e->arrsize;
        if (ty) *ty = e->gltype;
        if (nm && bs > 0) {
            size_t w = ((size_t)(bs - 1) < nl) ? (size_t)(bs - 1) : nl;
            memcpy(nm, e->name, w);
            nm[w] = 0;
        }
    } else {
        if (len) *len = 0;
        if (sz) *sz = 0;
        if (ty) *ty = 0;
        if (nm && bs > 0) nm[0] = 0;
    }
    gl_unlock();
}

void glGetShaderInfoLog(uint32_t sh, int32_t bufSize, int32_t *length, char *log) {
    (void)sh; (void)bufSize;
    if (length) *length = 0;
    if (log && bufSize > 0) log[0] = 0;
}

void glGetProgramInfoLog(uint32_t p, int32_t bufSize, int32_t *length, char *log) {
    (void)p; (void)bufSize;
    if (length) *length = 0;
    if (log && bufSize > 0) log[0] = 0;
}

int32_t glGetUniformLocation(uint32_t p, const char *name) {
    if (!name) return -1;
    uint32_t id = mint_id();
    uint32_t x[2] = {p, id};
    emit_op(OP_GET_UNI_LOC, 2, x, 0, NULL, name, (uint32_t)(strlen(name) + 1), 0);
    return (int32_t)id;
}

int32_t glGetAttribLocation(uint32_t p, const char *name) {
    if (!name) return -1;
    int32_t loc = -1;
    gl_lock();
    ProgEnt *pe = find_prog_locked(p, 0);
    if (pe) {
        for (int i = 0; i < pe->nbound; i++) {
            if (strcmp(pe->bound_names[i], name) == 0) { loc = pe->bound_locs[i]; break; }
        }
        if (loc < 0) {
            for (int i = 0; i < pe->nattrs; i++) {
                if (strcmp(pe->attrs[i].name, name) == 0) { loc = i; break; }
            }
        }
    }
    gl_unlock();
    if (loc < 0) loc = 0;
    return loc;
}

/* ---- Object Gen / Delete / Bind ---- */
static void emit_ids(uint8_t op, int32_t n, const uint32_t *ids) {
    if (n <= 0 || !ids) return;
    emit_op(op, 0, NULL, 0, NULL, ids, (uint32_t)(n * 4), 0);
}

void glGenBuffers(int32_t n, uint32_t *b) { gen_ids(n, b); emit_ids(OP_GEN_BUF, n, b); }
void glGenTextures(int32_t n, uint32_t *t) { gen_ids(n, t); emit_ids(OP_GEN_TEX, n, t); }
void glGenFramebuffers(int32_t n, uint32_t *f) { gen_ids(n, f); emit_ids(OP_GEN_FB, n, f); }
void glGenRenderbuffers(int32_t n, uint32_t *r) { gen_ids(n, r); emit_ids(OP_GEN_RB, n, r); }
void glGenVertexArrays(int32_t n, uint32_t *a) { gen_ids(n, a); emit_ids(OP_GEN_VAO, n, a); }
void glGenVertexArraysOES(int32_t n, uint32_t *a) { gen_ids(n, a); emit_ids(OP_GEN_VAO, n, a); }
void glGenQueries(int32_t n, uint32_t *q) { gen_ids(n, q); }
void glGenQueriesEXT(int32_t n, uint32_t *q) { gen_ids(n, q); }
void glGenSamplers(int32_t n, uint32_t *s) { gen_ids(n, s); }

void glDeleteBuffers(int32_t n, const uint32_t *b) {
    if (b) for (int32_t i = 0; i < n; i++) { if (st_ab == b[i]) st_ab = 0xffffffffu; if (st_eb == b[i]) st_eb = 0xffffffffu; }
    emit_ids(OP_DEL_BUF, n, b);
}
void glDeleteTextures(int32_t n, const uint32_t *t) {
    if (t) for (int32_t i = 0; i < n; i++) for (int u = 0; u < 16; u++) if (st_tex2d[u] == t[i]) st_tex2d[u] = 0xffffffffu;
    emit_ids(OP_DEL_TEX, n, t);
}
void glDeleteFramebuffers(int32_t n, const uint32_t *f) {
    if (f) for (int32_t i = 0; i < n; i++) if (st_fb == f[i]) st_fb = 0xffffffffu;
    emit_ids(OP_DEL_FB, n, f);
}
void glDeleteRenderbuffers(int32_t n, const uint32_t *r) { emit_ids(OP_DEL_RB, n, r); }
void glDeleteVertexArrays(int32_t n, const uint32_t *a) { st_eb = 0xffffffffu; emit_ids(OP_DEL_VAO, n, a); }
void glDeleteVertexArraysOES(int32_t n, const uint32_t *a) { st_eb = 0xffffffffu; emit_ids(OP_DEL_VAO, n, a); }

void glBindBuffer(uint32_t t, uint32_t b) {
    if (t == 0x8892) { if (st_ab == b) return; st_ab = b; }
    else if (t == 0x8893) { if (st_eb == b) return; st_eb = b; }
    emit_x2(OP_BIND_BUF, t, b);
}
void glBindTexture(uint32_t t, uint32_t tx) {
    if (t == 0x0DE1 && st_act_unit < 16) {
        if (st_tex2d[st_act_unit] == tx) return;
        st_tex2d[st_act_unit] = tx;
    }
    emit_x2(OP_BIND_TEX, t, tx);
}
void glBindFramebuffer(uint32_t t, uint32_t fb) {
    if (t == 0x8D40) { if (st_fb == fb) return; st_fb = fb; }
    emit_x2(OP_BIND_FB, t, fb);
}
void glBindRenderbuffer(uint32_t t, uint32_t rb) { emit_x2(OP_BIND_RB, t, rb); }
void glBindVertexArray(uint32_t a) { st_eb = 0xffffffffu; emit_x1(OP_BIND_VAO, a); }
void glBindVertexArrayOES(uint32_t a) { st_eb = 0xffffffffu; emit_x1(OP_BIND_VAO, a); }
void glActiveTexture(uint32_t t) {
    uint32_t u = t - 0x84C0;
    if (u < 16 && st_act_unit == u) return;
    if (u < 16) st_act_unit = u;
    emit_x1(OP_ACTIVE_TEX, t);
}

/* ---- Buffers ---- */
void glBufferData(uint32_t t, ssize_t sz, const void *d, uint32_t u) {
    uint32_t plen = (d && sz > 0) ? (uint32_t)sz : 0;
    uint32_t x[3] = {t, (uint32_t)sz, u};
    emit_op(OP_BUF_DATA, 3, x, 0, NULL, d, plen, 0);
}

void glBufferSubData(uint32_t t, ssize_t off, ssize_t sz, const void *d) {
    uint32_t plen = (d && sz > 0) ? (uint32_t)sz : 0;
    uint32_t x[2] = {t, (uint32_t)off};
    emit_op(OP_BUF_SUB_DATA, 2, x, 0, NULL, d, plen, 0);
}

void *glMapBufferRange(uint32_t target, ssize_t offset, ssize_t length, uint32_t access) {
    (void)access;
    uint8_t *scratch = get_map_scratch();
    if (!scratch) return NULL;
    MapState *ms = (target == 0x8893) ? &g_map_elem : &g_map_array;
    ms->active = 1; ms->target = target; ms->offset = offset;
    ms->length = (length > 0 && (size_t)length <= MAP_SCRATCH_SZ) ? length : 0;
    return scratch;
}
void *glMapBufferRangeEXT(uint32_t t, ssize_t o, ssize_t l, uint32_t a) { return glMapBufferRange(t, o, l, a); }
void *glMapBufferOES(uint32_t target, uint32_t access) {
    (void)access;
    uint8_t *scratch = get_map_scratch();
    if (!scratch) return NULL;
    MapState *ms = (target == 0x8893) ? &g_map_elem : &g_map_array;
    ms->active = 1; ms->target = target; ms->offset = 0; ms->length = 0;
    return scratch;
}
uint8_t glUnmapBuffer(uint32_t target) {
    MapState *ms = (target == 0x8893) ? &g_map_elem : &g_map_array;
    if (ms->active && ms->length > 0) {
        glBufferSubData(ms->target, ms->offset, ms->length, map_scratch);
    }
    ms->active = 0;
    return 1;
}
uint8_t glUnmapBufferOES(uint32_t target) { return glUnmapBuffer(target); }

/* ---- Vertex Attributes & Draws ---- */
void glEnableVertexAttribArray(uint32_t idx) { emit_x1(OP_ENABLE_VAA, idx); }
void glDisableVertexAttribArray(uint32_t idx) { emit_x1(OP_DISABLE_VAA, idx); }
void glVertexAttribPointer(uint32_t idx, int32_t sz, uint32_t ty, uint8_t norm, int32_t stride, const void *ptr) {
    emit_x6(OP_VERTEX_ATTRIB_PTR, idx, (uint32_t)sz, ty, norm, (uint32_t)stride, (uint32_t)(uintptr_t)ptr);
}

/* Coalesced bind-buffer + buffer-data + vertex-attrib-pointer upload for client-memory
 * arrays: one lock acquisition and one stream packet instead of three. Keeps the
 * array-binding cache coherent so a redundant BIND_BUF is still suppressed afterwards. */
void unapk_gles_upload_attrib(uint32_t vbo, uint32_t loc, int32_t size, uint32_t type, uint8_t norm, int32_t stride, ssize_t total, const void *data, uint32_t usage) {
    st_ab = vbo;
    uint32_t plen = (data && total > 0) ? (uint32_t)total : 0;
    uint32_t x[7] = {vbo, loc, (uint32_t)size, type, (uint32_t)norm, (uint32_t)stride, usage};
    emit_op(OP_UPLOAD_ATTRIB, 7, x, 0, NULL, data, plen, 0);
}

void glDrawElements(uint32_t m, int32_t c, uint32_t t, const void *idx) {
    __atomic_fetch_add(&stat_draws, 1, __ATOMIC_RELAXED);
    emit_x4(OP_DRAW_ELEMS, m, (uint32_t)c, t, (uint32_t)(uintptr_t)idx);
}
void glDrawArrays(uint32_t m, int32_t f, int32_t c) {
    __atomic_fetch_add(&stat_draws, 1, __ATOMIC_RELAXED);
    emit_x3(OP_DRAW_ARRAYS, m, (uint32_t)f, (uint32_t)c);
}
void glDrawElementsInstanced(uint32_t m, int32_t c, uint32_t t, const void *idx, int32_t ic) {
    __atomic_fetch_add(&stat_draws, 1, __ATOMIC_RELAXED);
    emit_x5(OP_DRAW_ELEMS_INST, m, (uint32_t)c, t, (uint32_t)(uintptr_t)idx, (uint32_t)ic);
}
void glDrawElementsInstancedEXT(uint32_t m, int32_t c, uint32_t t, const void *idx, int32_t ic) {
    glDrawElementsInstanced(m, c, t, idx, ic);
}
void glDrawElementsInstancedANGLE(uint32_t m, int32_t c, uint32_t t, const void *idx, int32_t ic) {
    glDrawElementsInstanced(m, c, t, idx, ic);
}
void glDrawArraysInstanced(uint32_t m, int32_t f, int32_t c, int32_t ic) {
    __atomic_fetch_add(&stat_draws, 1, __ATOMIC_RELAXED);
    emit_x4(OP_DRAW_ARRAYS_INST, m, (uint32_t)f, (uint32_t)c, (uint32_t)ic);
}
void glDrawArraysInstancedEXT(uint32_t m, int32_t f, int32_t c, int32_t ic) {
    glDrawArraysInstanced(m, f, c, ic);
}
void glDrawArraysInstancedANGLE(uint32_t m, int32_t f, int32_t c, int32_t ic) {
    glDrawArraysInstanced(m, f, c, ic);
}
void glVertexAttribDivisor(uint32_t idx, uint32_t div) { emit_x2(OP_VERTEX_ATTRIB_DIVISOR, idx, div); }
void glVertexAttribDivisorEXT(uint32_t idx, uint32_t div) { glVertexAttribDivisor(idx, div); }
void glVertexAttribDivisorANGLE(uint32_t idx, uint32_t div) { glVertexAttribDivisor(idx, div); }

/* ---- Textures ---- */
void glTexImage2D(uint32_t target, int32_t lvl, int32_t ifmt, int32_t w, int32_t h, int32_t b, uint32_t fmt, uint32_t ty, const void *p) {
    __atomic_fetch_add(&stat_tex, 1, __ATOMIC_RELAXED);
    size_t sz = p ? tex_bytes(w, h, fmt, ty) : 0;
    uint32_t x[8] = {target, (uint32_t)lvl, (uint32_t)ifmt, (uint32_t)w, (uint32_t)h, (uint32_t)b, fmt, ty};
    emit_op(OP_TEX_IMG_2D, 8, x, 0, NULL, p, (uint32_t)sz, 0);
}
void glTexSubImage2D(uint32_t target, int32_t lvl, int32_t xoff, int32_t yoff, int32_t w, int32_t h, uint32_t fmt, uint32_t ty, const void *p) {
    size_t sz = p ? tex_bytes(w, h, fmt, ty) : 0;
    uint32_t x[8] = {target, (uint32_t)lvl, (uint32_t)xoff, (uint32_t)yoff, (uint32_t)w, (uint32_t)h, fmt, ty};
    emit_op(OP_TEX_SUB_IMG_2D, 8, x, 0, NULL, p, (uint32_t)sz, 0);
}
void glCompressedTexImage2D(uint32_t target, int32_t lvl, uint32_t ifmt, int32_t w, int32_t h, int32_t b, int32_t sz, const void *p) {
    __atomic_fetch_add(&stat_tex, 1, __ATOMIC_RELAXED);
    uint32_t plen = (p && sz > 0) ? (uint32_t)sz : 0;
    uint32_t x[6] = {target, (uint32_t)lvl, ifmt, (uint32_t)w, (uint32_t)h, (uint32_t)b};
    emit_op(OP_COMP_TEX_IMG_2D, 6, x, 0, NULL, p, plen, 0);
}
void glCompressedTexSubImage2D(uint32_t target, int32_t lvl, int32_t xoff, int32_t yoff, int32_t w, int32_t h, uint32_t fmt, int32_t sz, const void *p) {
    uint32_t plen = (p && sz > 0) ? (uint32_t)sz : 0;
    uint32_t x[7] = {target, (uint32_t)lvl, (uint32_t)xoff, (uint32_t)yoff, (uint32_t)w, (uint32_t)h, fmt};
    emit_op(OP_COMP_TEX_SUB_IMG_2D, 7, x, 0, NULL, p, plen, 0);
}
void glTexParameteri(uint32_t t, uint32_t pn, int32_t p) { emit_x3(OP_TEX_PARAM_I, t, pn, (uint32_t)p); }
void glTexParameterf(uint32_t t, uint32_t pn, float p) {
    uint32_t x[2] = {t, pn}; float f[1] = {p};
    emit_op(OP_TEX_PARAM_F, 2, x, 1, f, NULL, 0, 0);
}
void glTexParameteriv(uint32_t t, uint32_t pn, const int32_t *p) { (void)t; (void)pn; (void)p; }
void glTexStorage2D(uint32_t t, int32_t lvls, uint32_t ifmt, int32_t w, int32_t h) {
    emit_x5(OP_TEX_STOR_2D, t, (uint32_t)lvls, ifmt, (uint32_t)w, (uint32_t)h);
}
void glTexStorage2DEXT(uint32_t t, int32_t lvls, uint32_t ifmt, int32_t w, int32_t h) {
    emit_x5(OP_TEX_STOR_2D, t, (uint32_t)lvls, ifmt, (uint32_t)w, (uint32_t)h);
}
void glTexStorage3D(uint32_t t, int32_t lvls, uint32_t ifmt, int32_t w, int32_t h, int32_t d) {
    emit_x6(OP_TEX_STOR_3D, t, (uint32_t)lvls, ifmt, (uint32_t)w, (uint32_t)h, (uint32_t)d);
}
void glTexStorage3DEXT(uint32_t t, int32_t lvls, uint32_t ifmt, int32_t w, int32_t h, int32_t d) {
    emit_x6(OP_TEX_STOR_3D, t, (uint32_t)lvls, ifmt, (uint32_t)w, (uint32_t)h, (uint32_t)d);
}
void glGenerateMipmap(uint32_t t) { emit_x1(OP_GEN_MIPMAP, t); }

/* ---- State / Clear / Viewport / Blend / Depth / Stencil / FBO ---- */
void glClear(uint32_t mask) { emit_x1(OP_CLEAR, mask); }
void glClearColor(float r, float g, float b, float a) {
    float f[4] = {r, g, b, a};
    emit_op(OP_CLEAR_COLOR, 0, NULL, 4, f, NULL, 0, 0);
}
void glClearDepthf(float d) {
    float f[1] = {d};
    emit_op(OP_CLEAR_DEPTH, 0, NULL, 1, f, NULL, 0, 0);
}
void glClearStencil(int32_t s) { emit_x1(OP_CLEAR_STENCIL, (uint32_t)s); }
void glViewport(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (st_vp[0] == x && st_vp[1] == y && st_vp[2] == w && st_vp[3] == h) return;
    st_vp[0] = x; st_vp[1] = y; st_vp[2] = w; st_vp[3] = h;
    emit_x4(OP_VIEWPORT, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
}
void glScissor(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (st_sc[0] == x && st_sc[1] == y && st_sc[2] == w && st_sc[3] == h) return;
    st_sc[0] = x; st_sc[1] = y; st_sc[2] = w; st_sc[3] = h;
    emit_x4(OP_SCISSOR, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
}
void glEnable(uint32_t cap) {
    int8_t *slot = cap_slot(cap);
    if (slot) { if (*slot == 1) return; *slot = 1; }
    emit_x1(OP_ENABLE, cap);
}
void glDisable(uint32_t cap) {
    int8_t *slot = cap_slot(cap);
    if (slot) { if (*slot == 0) return; *slot = 0; }
    emit_x1(OP_DISABLE, cap);
}
void glDepthMask(uint8_t flag) {
    int v = flag ? 1 : 0;
    if (st_dmask == v) return;
    st_dmask = v;
    emit_x1(OP_DEPTH_MASK, (uint32_t)v);
}
void glDepthFunc(uint32_t fn) {
    if (st_dfunc == (int)fn) return;
    st_dfunc = (int)fn;
    emit_x1(OP_DEPTH_FUNC, fn);
}
void glColorMask(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int m = (r ? 1 : 0) | (g ? 2 : 0) | (b ? 4 : 0) | (a ? 8 : 0);
    if (st_cmask == m) return;
    st_cmask = m;
    emit_x4(OP_COLOR_MASK, r ? 1u : 0u, g ? 1u : 0u, b ? 1u : 0u, a ? 1u : 0u);
}
void glBlendFunc(uint32_t s, uint32_t d) {
    if (st_bfn[0] == s && st_bfn[1] == d && st_bfn[2] == s && st_bfn[3] == d) return;
    st_bfn[0] = s; st_bfn[1] = d; st_bfn[2] = s; st_bfn[3] = d;
    emit_x2(OP_BLEND_FUNC, s, d);
}
void glBlendFuncSeparate(uint32_t sr, uint32_t dr, uint32_t sa, uint32_t da) {
    if (st_bfn[0] == sr && st_bfn[1] == dr && st_bfn[2] == sa && st_bfn[3] == da) return;
    st_bfn[0] = sr; st_bfn[1] = dr; st_bfn[2] = sa; st_bfn[3] = da;
    emit_x4(OP_BLEND_FUNC_SEP, sr, dr, sa, da);
}
void glBlendEquation(uint32_t m) {
    if (st_beq[0] == m && st_beq[1] == m) return;
    st_beq[0] = m; st_beq[1] = m;
    emit_x1(OP_BLEND_EQ, m);
}
void glBlendEquationSeparate(uint32_t mr, uint32_t ma) {
    if (st_beq[0] == mr && st_beq[1] == ma) return;
    st_beq[0] = mr; st_beq[1] = ma;
    emit_x2(OP_BLEND_EQ_SEP, mr, ma);
}
void glBlendColor(float r, float g, float b, float a) {
    float f[4] = {r, g, b, a};
    emit_op(OP_BLEND_COLOR, 0, NULL, 4, f, NULL, 0, 0);
}
void glStencilFunc(uint32_t fn, int32_t ref, uint32_t mask) { emit_x3(OP_STENCIL_FUNC, fn, (uint32_t)ref, mask); }
void glStencilFuncSeparate(uint32_t face, uint32_t fn, int32_t ref, uint32_t mask) { emit_x4(OP_STENCIL_FUNC_SEP, face, fn, (uint32_t)ref, mask); }
void glStencilOp(uint32_t sf, uint32_t df, uint32_t dp) { emit_x3(OP_STENCIL_OP, sf, df, dp); }
void glStencilOpSeparate(uint32_t face, uint32_t sf, uint32_t df, uint32_t dp) { emit_x4(OP_STENCIL_OP_SEP, face, sf, df, dp); }
void glStencilMask(uint32_t mask) { emit_x1(OP_STENCIL_MASK, mask); }
void glStencilMaskSeparate(uint32_t face, uint32_t mask) { emit_x2(OP_STENCIL_MASK_SEP, face, mask); }
void glCullFace(uint32_t m) {
    if (st_cull == (int)m) return;
    st_cull = (int)m;
    emit_x1(OP_CULL_FACE, m);
}
void glFrontFace(uint32_t m) {
    if (st_fface == (int)m) return;
    st_fface = (int)m;
    emit_x1(OP_FRONT_FACE, m);
}
void glLineWidth(float w) { float f[1] = {w}; emit_op(OP_LINE_WIDTH, 0, NULL, 1, f, NULL, 0, 0); }
void glPixelStorei(uint32_t pn, int32_t p) {
    if (pn == 0x0CF5) g_unpack_align = p;
    emit_x2(OP_PIXEL_STORE_I, pn, (uint32_t)p);
}
void glPolygonOffset(float f0, float u) { float f[2] = {f0, u}; emit_op(OP_POLY_OFFSET, 0, NULL, 2, f, NULL, 0, 0); }
void glSampleCoverage(float v, uint8_t inv) { uint32_t x[1] = {inv}; float f[1] = {v}; emit_op(OP_SAMPLE_COV, 1, x, 1, f, NULL, 0, 0); }
void glHint(uint32_t t, uint32_t m) { emit_x2(OP_HINT, t, m); }
void glFramebufferTexture2D(uint32_t t, uint32_t a, uint32_t tt, uint32_t tx, int32_t lvl) {
    emit_x5(OP_FB_TEX_2D, t, a, tt, tx, (uint32_t)lvl);
}
void glRenderbufferStorage(uint32_t t, uint32_t ifmt, int32_t w, int32_t h) {
    emit_x4(OP_RB_STOR, t, ifmt, (uint32_t)w, (uint32_t)h);
}
void glRenderbufferStorageMultisample(uint32_t t, int32_t s, uint32_t ifmt, int32_t w, int32_t h) {
    emit_x5(OP_RB_STOR_MS, t, (uint32_t)s, ifmt, (uint32_t)w, (uint32_t)h);
}
void glRenderbufferStorageMultisampleEXT(uint32_t t, int32_t s, uint32_t ifmt, int32_t w, int32_t h) {
    emit_x5(OP_RB_STOR_MS, t, (uint32_t)s, ifmt, (uint32_t)w, (uint32_t)h);
}
void glFramebufferRenderbuffer(uint32_t t, uint32_t a, uint32_t rbt, uint32_t rb) {
    emit_x4(OP_FB_RB, t, a, rbt, rb);
}
/* Avoid synchronous GPU pipeline stalls and mid-frame vsock flushes on mobile */
void glFinish(void) {}
void glFlush(void) {}

/* ---- Uniforms ---- */
void glUniform1i(int32_t loc, int32_t v0) { emit_x2(OP_UNI_1I, (uint32_t)loc, (uint32_t)v0); }
void glUniform2i(int32_t loc, int32_t v0, int32_t v1) { emit_x3(OP_UNI_2I, (uint32_t)loc, (uint32_t)v0, (uint32_t)v1); }
void glUniform3i(int32_t loc, int32_t v0, int32_t v1, int32_t v2) { emit_x4(OP_UNI_3I, (uint32_t)loc, (uint32_t)v0, (uint32_t)v1, (uint32_t)v2); }
void glUniform4i(int32_t loc, int32_t v0, int32_t v1, int32_t v2, int32_t v3) { emit_x5(OP_UNI_4I, (uint32_t)loc, (uint32_t)v0, (uint32_t)v1, (uint32_t)v2, (uint32_t)v3); }

void glUniform1f(int32_t loc, float v0) {
    uint32_t x[1] = {(uint32_t)loc}; float f[1] = {v0};
    emit_op(OP_UNI_1F, 1, x, 1, f, NULL, 0, 0);
}
void glUniform2f(int32_t loc, float v0, float v1) {
    uint32_t x[1] = {(uint32_t)loc}; float f[2] = {v0, v1};
    emit_op(OP_UNI_2F, 1, x, 2, f, NULL, 0, 0);
}
void glUniform3f(int32_t loc, float v0, float v1, float v2) {
    uint32_t x[1] = {(uint32_t)loc}; float f[3] = {v0, v1, v2};
    emit_op(OP_UNI_3F, 1, x, 3, f, NULL, 0, 0);
}
void glUniform4f(int32_t loc, float v0, float v1, float v2, float v3) {
    uint32_t x[1] = {(uint32_t)loc}; float f[4] = {v0, v1, v2, v3};
    emit_op(OP_UNI_4F, 1, x, 4, f, NULL, 0, 0);
}

static void emit_univ(uint8_t op, int32_t loc, int32_t cnt, const void *v, int comps) {
    if (cnt <= 0 || !v) return;
    uint32_t x[1] = {(uint32_t)loc};
    emit_op(op, 1, x, 0, NULL, v, (uint32_t)(cnt * comps * 4), 0);
}
void glUniform1iv(int32_t l, int32_t c, const int32_t *v) { emit_univ(OP_UNI_1IV, l, c, v, 1); }
void glUniform2iv(int32_t l, int32_t c, const int32_t *v) { emit_univ(OP_UNI_2IV, l, c, v, 2); }
void glUniform3iv(int32_t l, int32_t c, const int32_t *v) { emit_univ(OP_UNI_3IV, l, c, v, 3); }
void glUniform4iv(int32_t l, int32_t c, const int32_t *v) { emit_univ(OP_UNI_4IV, l, c, v, 4); }
void glUniform1fv(int32_t l, int32_t c, const float *v) { emit_univ(OP_UNI_1FV, l, c, v, 1); }
void glUniform2fv(int32_t l, int32_t c, const float *v) { emit_univ(OP_UNI_2FV, l, c, v, 2); }
void glUniform3fv(int32_t l, int32_t c, const float *v) { emit_univ(OP_UNI_3FV, l, c, v, 3); }
void glUniform4fv(int32_t l, int32_t c, const float *v) { emit_univ(OP_UNI_4FV, l, c, v, 4); }

void glUniformMatrix2fv(int32_t l, int32_t c, uint8_t tr, const float *v) {
    if (c <= 0 || !v) return;
    uint32_t x[2] = {(uint32_t)l, tr};
    emit_op(OP_UNI_MAT2, 2, x, 0, NULL, v, (uint32_t)(c * 4 * 4), 0);
}
void glUniformMatrix3fv(int32_t l, int32_t c, uint8_t tr, const float *v) {
    if (c <= 0 || !v) return;
    uint32_t x[2] = {(uint32_t)l, tr};
    emit_op(OP_UNI_MAT3, 2, x, 0, NULL, v, (uint32_t)(c * 9 * 4), 0);
}
void glUniformMatrix4fv(int32_t l, int32_t c, uint8_t tr, const float *v) {
    if (c <= 0 || !v) return;
    uint32_t x[2] = {(uint32_t)l, tr};
    emit_op(OP_UNI_MAT4, 2, x, 0, NULL, v, (uint32_t)(c * 16 * 4), 0);
}

/* ---- Misc queries & stubs ---- */
void glGetShaderPrecisionFormat(uint32_t shadertype, uint32_t precisiontype, int32_t *range, int32_t *precision) {
    (void)shadertype; (void)precisiontype;
    if (range) { range[0] = 127; range[1] = 127; }
    if (precision) { *precision = 23; }
}
void glGetIntegeri_v(uint32_t target, uint32_t index, int32_t *data) { (void)target; (void)index; if (data) *data = 0; }
void glGetInternalformativ(uint32_t target, uint32_t ifmt, uint32_t pname, int32_t bufSize, int32_t *params) {
    (void)target; (void)ifmt; (void)pname;
    if (params && bufSize > 0) *params = 4;
}
void glGetFramebufferAttachmentParameteriv(uint32_t t, uint32_t a, uint32_t p, int32_t *params) {
    (void)t; (void)a; (void)p; if (params) *params = 0;
}
void glGetRenderbufferParameteriv(uint32_t t, uint32_t p, int32_t *params) {
    (void)t; (void)p; if (params) *params = 0;
}
void glGetTexParameteriv(uint32_t t, uint32_t p, int32_t *params) { (void)t; (void)p; if (params) *params = 0; }
void glGetTextureParameteriv(uint32_t t, uint32_t p, int32_t *params) { (void)t; (void)p; if (params) *params = 0; }
void glGetVertexAttribiv(uint32_t i, uint32_t p, int32_t *params) { (void)i; (void)p; if (params) *params = 0; }
void glGetUniformiv(uint32_t p, int32_t loc, int32_t *params) { (void)p; (void)loc; if (params) *params = 0; }
void glGetProgramInterfaceiv(uint32_t p, uint32_t pi, uint32_t pn, int32_t *params) { (void)p; (void)pi; (void)pn; if (params) *params = 0; }
void glGetProgramResourceiv(uint32_t p, uint32_t pi, uint32_t idx, int32_t pc, const uint32_t *ps, int32_t bs, int32_t *len, int32_t *params) {
    (void)p; (void)pi; (void)idx; (void)pc; (void)ps;
    if (len) *len = 0;
    if (params && bs > 0) *params = 0;
}
void glGetActiveUniformBlockiv(uint32_t p, uint32_t idx, uint32_t pn, int32_t *params) { (void)p; (void)idx; (void)pn; if (params) *params = 0; }
uint32_t glGetUniformBlockIndex(uint32_t p, const char *nm) { (void)p; (void)nm; return 0xffffffffu; }
void *glFenceSync(uint32_t cond, uint32_t flags) { (void)cond; (void)flags; return (void *)(uintptr_t)mint_id(); }
uint32_t glClientWaitSync(void *sync, uint32_t flags, uint64_t timeout) { (void)sync; (void)flags; (void)timeout; return 0x911A; }
uint8_t glIsEnabled(uint32_t cap) { (void)cap; return 0; }
uint8_t glIsVertexArray(uint32_t a) { (void)a; return 0; }
void glGetQueryObjectui64vEXT(uint32_t id, uint32_t pname, uint64_t *params) {
    (void)id; if (params) *params = (pname == 0x8867) ? 1 : 0;
}
void glGetQueryObjectui64vNV(uint32_t id, uint32_t pname, uint64_t *params) {
    (void)id; if (params) *params = (pname == 0x8867) ? 1 : 0;
}

void glBeginQuery(void) {}
void glBeginQueryEXT(void) {}
void glBeginTransformFeedback(void) {}
void glBindBufferBase(void) {}
void glBindImageTexture(void) {}
void glBindSampler(void) {}
void glBindTransformFeedback(void) {}
void glBlendBarrierKHR(void) {}
void glBlendBarrierNV(void) {}
void glBlitFramebuffer(int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1,
                       int32_t dx0, int32_t dy0, int32_t dx1, int32_t dy1,
                       uint32_t mask, uint32_t filter) {
    int32_t coords[8] = {sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1};
    uint32_t x[2] = {mask, filter};
    emit_op(OP_BLIT_FB, 2, x, 0, NULL, coords, sizeof(coords), 0);
}
void glBlitFramebufferNV(int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1,
                         int32_t dx0, int32_t dy0, int32_t dx1, int32_t dy1,
                         uint32_t mask, uint32_t filter) {
    glBlitFramebuffer(sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1, mask, filter);
}
void glCompressedTexSubImage3D(void) {}
void glCopyBufferSubData(void) {}
void glCopyImageSubData(void) {}
void glCopyImageSubDataEXT(void) {}
void glCopyImageSubDataOES(void) {}
void glCopyTexImage2D(uint32_t t, int32_t lvl, uint32_t ifmt, int32_t x, int32_t y, int32_t w, int32_t h, int32_t b) {
    uint32_t xs[8] = {t, (uint32_t)lvl, ifmt, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, (uint32_t)b};
    emit_op(OP_COPY_TEX_IMG_2D, 8, xs, 0, NULL, NULL, 0, 0);
}
void glCopyTexSubImage2D(uint32_t t, int32_t lvl, int32_t xo, int32_t yo, int32_t x, int32_t y, int32_t w, int32_t h) {
    uint32_t xs[8] = {t, (uint32_t)lvl, (uint32_t)xo, (uint32_t)yo, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h};
    emit_op(OP_COPY_TEX_SUB_IMG_2D, 8, xs, 0, NULL, NULL, 0, 0);
}
void glDebugMessageCallback(void) {}
void glDebugMessageCallbackKHR(void) {}
void glDebugMessageControl(void) {}
void glDebugMessageControlKHR(void) {}
void glDebugMessageInsert(void) {}
void glDebugMessageInsertKHR(void) {}
void glDeleteQueries(void) {}
void glDeleteQueriesEXT(void) {}
void glDeleteSamplers(void) {}
void glDeleteSync(void) {}
void glDeleteTransformFeedbacks(void) {}
void glDiscardFramebufferEXT(void) {}
void glDispatchCompute(void) {}
void glDispatchComputeIndirect(void) {}
void glDrawArraysIndirect(void) {}
void glDrawBuffers(int32_t n, const uint32_t *bufs) {
    if (n > 0 && bufs) emit_op(OP_DRAW_BUFS, 0, NULL, 0, NULL, bufs, (uint32_t)(n * 4), 0);
}
void glDrawBuffersEXT(int32_t n, const uint32_t *bufs) { glDrawBuffers(n, bufs); }
void glDrawBuffersNV(int32_t n, const uint32_t *bufs) { glDrawBuffers(n, bufs); }
void glDrawElementsBaseVertexEXT(void) {}
void glDrawElementsBaseVertexOES(void) {}
void glDrawElementsIndirect(void) {}
void glDrawElementsInstancedBaseVertexEXT(void) {}
void glDrawElementsInstancedBaseVertexOES(void) {}
void glEndQuery(void) {}
void glEndQueryEXT(void) {}
void glEndTransformFeedback(void) {}
void glFlushMappedBufferRange(void) {}
void glFlushMappedBufferRangeEXT(void) {}
void glFramebufferTexture(void) {}
void glFramebufferTexture2DMultisampleEXT(void) {}
void glFramebufferTexture2DMultisampleIMG(void) {}
void glFramebufferTexture3D(void) {}
void glFramebufferTextureLayer(void) {}
void glFramebufferTextureMultisampleMultiviewOVR(void) {}
void glFramebufferTextureMultiviewOVR(void) {}
void glGenTransformFeedbacks(void) {}
void glGetActiveUniformBlockName(void) {}
void glGetActiveUniformsiv(void) {}
void glGetObjectLabel(void) {}
void glGetObjectLabelEXT(void) {}
void glGetObjectLabelKHR(void) {}
void glGetProgramBinary(void) {}
void glGetProgramBinaryOES(void) {}
void glGetProgramResourceName(void) {}
void glGetShaderSource(void) {}
void glGetUniformIndices(void) {}
void glInvalidateFramebuffer(void) {}
void glLabelObjectEXT(void) {}
void glMemoryBarrier(void) {}
void glObjectLabel(void) {}
void glObjectLabelKHR(void) {}
void glPatchParameteri(void) {}
void glPatchParameteriEXT(void) {}
void glPatchParameteriOES(void) {}
void glPopDebugGroup(void) {}
void glPopDebugGroupKHR(void) {}
void glPopGroupMarkerEXT(void) {}
void glProgramBinary(void) {}
void glProgramBinaryOES(void) {}
void glProgramParameteri(void) {}
void glProgramUniform1fv(void) {}
void glProgramUniform1iv(void) {}
void glProgramUniform1uiv(void) {}
void glProgramUniform2fv(void) {}
void glProgramUniform2iv(void) {}
void glProgramUniform2uiv(void) {}
void glProgramUniform3fv(void) {}
void glProgramUniform3iv(void) {}
void glProgramUniform3uiv(void) {}
void glProgramUniform4fv(void) {}
void glProgramUniform4iv(void) {}
void glProgramUniform4uiv(void) {}
void glProgramUniformMatrix2fv(void) {}
void glProgramUniformMatrix2x3fv(void) {}
void glProgramUniformMatrix2x4fv(void) {}
void glProgramUniformMatrix3fv(void) {}
void glProgramUniformMatrix3x2fv(void) {}
void glProgramUniformMatrix3x4fv(void) {}
void glProgramUniformMatrix4fv(void) {}
void glProgramUniformMatrix4x2fv(void) {}
void glProgramUniformMatrix4x3fv(void) {}
void glPushDebugGroup(void) {}
void glPushDebugGroupKHR(void) {}
void glPushGroupMarkerEXT(void) {}
void glReadBuffer(uint32_t src) { emit_x1(OP_READ_BUF, src); }
void glReadBufferNV(uint32_t src) { emit_x1(OP_READ_BUF, src); }
void glReadPixels(void) {}
void glRenderbufferStorageMultisampleAPPLE(void) {}
void glRenderbufferStorageMultisampleIMG(void) {}
void glRenderbufferStorageMultisampleNV(void) {}
void glResolveMultisampleFramebufferAPPLE(void) {}
void glSamplerParameteri(void) {}
void glTexBuffer(void) {}
void glTexBufferEXT(void) {}
void glTexImage2DMultisample(void) {}
void glTexImage3D(void) {}
void glTexImage3DOES(void) {}
void glTexPageCommitmentARB(void) {}
void glTexPageCommitmentEXT(void) {}
void glTexStorage2DMultisample(void) {}
void glTexSubImage3D(void) {}
void glTexSubImage3DOES(void) {}
void glTextureView(void) {}
void glTextureViewEXT(void) {}
void glTextureViewOES(void) {}
void glTransformFeedbackVaryings(void) {}
void glUniform1uiv(void) {}
void glUniform2uiv(void) {}
void glUniform3uiv(void) {}
void glUniform4uiv(void) {}
void glUniformBlockBinding(void) {}
void glValidateProgram(void) {}
void glVertexAttrib4f(void) {}
void glVertexAttrib4fv(void) {}
void glVertexAttribIPointer(void) {}
