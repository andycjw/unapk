/* Generic OpenGL ES 1.1 fixed-function shim layered on top of libGLESv2.so.
 * Loads libGLESv2.so via dlopen(RTLD_LOCAL) to avoid symbol collisions with
 * apps that link libGLESv1_CM.so (e.g. Retro Engine / Sonic CD). */
#include <stddef.h>
typedef unsigned char uint8_t;
typedef signed char int8_t;
typedef unsigned short uint16_t;
typedef short int16_t;
typedef unsigned int uint32_t;
typedef int int32_t;
typedef unsigned long uint64_t;
typedef long ssize_t;

extern void *dlopen(const char *filename, int flag);
extern void *dlsym(void *handle, const char *symbol);
extern void *malloc(size_t sz);
extern void *realloc(void *p, size_t sz);
extern void free(void *p);
extern void *memcpy(void *d, const void *s, size_t n);
extern void *memset(void *s, int c, size_t n);
extern int dprintf(int fd, const char *fmt, ...);
extern float sinf(float x);
extern float cosf(float x);
extern float sqrtf(float x);

#define RTLD_NOW 2

/* GL constants */
#define GL_BYTE 0x1400
#define GL_UNSIGNED_BYTE 0x1401
#define GL_SHORT 0x1402
#define GL_UNSIGNED_SHORT 0x1403
#define GL_FLOAT 0x1406
#define GL_TEXTURE_2D 0x0DE1
#define GL_BLEND 0x0BE2
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_SCISSOR_TEST 0x0C11
#define GL_STENCIL_TEST 0x0B90
#define GL_DITHER 0x0BD0
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_SAMPLE_ALPHA_TO_COVERAGE 0x809E
#define GL_SAMPLE_COVERAGE 0x80A0

#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_TEXTURE 0x1702

#define GL_VERTEX_ARRAY 0x8074
#define GL_NORMAL_ARRAY 0x8075
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078

#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30

/* Underlying libGLESv2.so function pointers */
static int g_gles2_ready = 0;
static uint32_t (*p_glCreateShader)(uint32_t);
static void (*p_glShaderSource)(uint32_t, int32_t, const char **, const int32_t *);
static void (*p_glCompileShader)(uint32_t);
static uint32_t (*p_glCreateProgram)(void);
static void (*p_glAttachShader)(uint32_t, uint32_t);
static void (*p_glBindAttribLocation)(uint32_t, uint32_t, const char *);
static void (*p_glLinkProgram)(uint32_t);
static void (*p_glUseProgram)(uint32_t);
static int32_t (*p_glGetUniformLocation)(uint32_t, const char *);
static void (*p_glUniform1i)(int32_t, int32_t);
static void (*p_glUniformMatrix4fv)(int32_t, int32_t, uint8_t, const float *);
static void (*p_glGenBuffers)(int32_t, uint32_t *);
static void (*p_glBindBuffer)(uint32_t, uint32_t);
static void (*p_glBufferData)(uint32_t, ssize_t, const void *, uint32_t);
static void (*p_glEnableVertexAttribArray)(uint32_t);
static void (*p_glDisableVertexAttribArray)(uint32_t);
static void (*p_glVertexAttribPointer)(uint32_t, int32_t, uint32_t, uint8_t, int32_t, const void *);
static void (*p_glDrawElements)(uint32_t, int32_t, uint32_t, const void *);
static void (*p_glDrawArrays)(uint32_t, int32_t, int32_t);
static void (*p_glGenTextures)(int32_t, uint32_t *);
static void (*p_glDeleteTextures)(int32_t, const uint32_t *);
static void (*p_glBindTexture)(uint32_t, uint32_t);
static void (*p_glActiveTexture)(uint32_t);
static void (*p_glTexImage2D)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *);
static void (*p_glTexSubImage2D)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *);
static void (*p_glTexParameteri)(uint32_t, uint32_t, int32_t);
static void (*p_glTexParameterf)(uint32_t, uint32_t, float);
static void (*p_glGenFramebuffers)(int32_t, uint32_t *);
static void (*p_glBindFramebuffer)(uint32_t, uint32_t);
static void (*p_glFramebufferTexture2D)(uint32_t, uint32_t, uint32_t, uint32_t, int32_t);
static void (*p_glClear)(uint32_t);
static void (*p_glClearColor)(float, float, float, float);
static void (*p_glBlendFunc)(uint32_t, uint32_t);
static void (*p_glEnable)(uint32_t);
static void (*p_glDisable)(uint32_t);
static void (*p_glViewport)(int32_t, int32_t, int32_t, int32_t);
static void (*p_glScissor)(int32_t, int32_t, int32_t, int32_t);
static void (*p_glGetIntegerv)(uint32_t, int32_t *);
static void (*p_glReadPixels)(int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, void *);
static void (*p_glPixelStorei)(uint32_t, int32_t);
static void (*p_glColorMask)(uint8_t, uint8_t, uint8_t, uint8_t);
static void (*p_glDepthMask)(uint8_t);
static void (*p_glDepthFunc)(uint32_t);

/* Fixed-function shader & VBOs */
static uint32_t g_prog = 0;
static int32_t g_u_mvp = -1, g_u_texmat = -1, g_u_use_tex = -1, g_u_use_col = -1, g_u_tex = -1, g_u_color = -1;
static uint32_t g_vbo_pos = 0, g_vbo_uv = 0, g_vbo_col = 0, g_ibo = 0;

/* Matrix stacks (column-major 4x4) */
typedef struct { float m[16]; } Mat4;
static Mat4 g_mv_stack[32];
static Mat4 g_proj_stack[16];
static Mat4 g_tex_stack[8];
static int g_mv_top = 0, g_proj_top = 0, g_tex_top = 0;
static uint32_t g_mat_mode = GL_MODELVIEW;
static int g_mat_inited = 0;

/* Client state */
typedef struct {
    int enabled;
    int32_t size;
    uint32_t type;
    int32_t stride;
    const void *ptr;
} ClientArr;

static ClientArr g_va_pos = {0, 2, GL_FLOAT, 0, NULL};
static ClientArr g_va_uv  = {0, 2, GL_FLOAT, 0, NULL};
static ClientArr g_va_col = {0, 4, GL_UNSIGNED_BYTE, 0, NULL};
static int g_tex2d_enabled = 0;
static float g_cur_color[4] = {1.0f, 1.0f, 1.0f, 1.0f};

/* Scratch buffers for tight VBO packing */
static uint8_t *g_pack_buf = NULL;
static size_t g_pack_cap = 0;

static void mat_ident(Mat4 *r) {
    memset(r->m, 0, sizeof(r->m));
    r->m[0] = r->m[5] = r->m[10] = r->m[15] = 1.0f;
}

static void mat_mul(Mat4 *out, const Mat4 *a, const Mat4 *b) {
    Mat4 r;
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            r.m[col * 4 + row] =
                a->m[0 * 4 + row] * b->m[col * 4 + 0] +
                a->m[1 * 4 + row] * b->m[col * 4 + 1] +
                a->m[2 * 4 + row] * b->m[col * 4 + 2] +
                a->m[3 * 4 + row] * b->m[col * 4 + 3];
        }
    }
    *out = r;
}

static void ensure_mats(void) {
    if (g_mat_inited) return;
    g_mat_inited = 1;
    mat_ident(&g_mv_stack[0]);
    mat_ident(&g_proj_stack[0]);
    mat_ident(&g_tex_stack[0]);
}

static Mat4 *cur_mat(void) {
    ensure_mats();
    if (g_mat_mode == GL_PROJECTION) return &g_proj_stack[g_proj_top];
    if (g_mat_mode == GL_TEXTURE) return &g_tex_stack[g_tex_top];
    return &g_mv_stack[g_mv_top];
}

static void ensure_gles2(void) {
    if (g_gles2_ready) return;
    g_gles2_ready = 1;
    ensure_mats();
    void *h = dlopen("libGLESv2.so", RTLD_NOW);
    if (!h) {
        dprintf(2, "[gles1] FATAL: failed to dlopen libGLESv2.so\n");
        return;
    }
#define LOAD(sym) p_##sym = dlsym(h, #sym)
    LOAD(glCreateShader); LOAD(glShaderSource); LOAD(glCompileShader);
    LOAD(glCreateProgram); LOAD(glAttachShader); LOAD(glBindAttribLocation);
    LOAD(glLinkProgram); LOAD(glUseProgram); LOAD(glGetUniformLocation);
    LOAD(glUniform1i); LOAD(glUniformMatrix4fv);
    LOAD(glGenBuffers); LOAD(glBindBuffer); LOAD(glBufferData);
    LOAD(glEnableVertexAttribArray); LOAD(glDisableVertexAttribArray);
    LOAD(glVertexAttribPointer); LOAD(glDrawElements); LOAD(glDrawArrays);
    LOAD(glGenTextures); LOAD(glDeleteTextures); LOAD(glBindTexture);
    LOAD(glActiveTexture); LOAD(glTexImage2D); LOAD(glTexSubImage2D);
    LOAD(glTexParameteri); LOAD(glTexParameterf);
    LOAD(glGenFramebuffers); LOAD(glBindFramebuffer); LOAD(glFramebufferTexture2D);
    LOAD(glClear); LOAD(glClearColor); LOAD(glBlendFunc);
    LOAD(glEnable); LOAD(glDisable); LOAD(glViewport); LOAD(glScissor);
    LOAD(glGetIntegerv); LOAD(glReadPixels); LOAD(glPixelStorei);
    LOAD(glColorMask); LOAD(glDepthMask); LOAD(glDepthFunc);
#undef LOAD

    static const char *VS =
        "precision highp float;\n"
        "attribute vec4 a_pos;\n"
        "attribute vec2 a_uv;\n"
        "attribute vec4 a_col;\n"
        "uniform mat4 u_mvp;\n"
        "uniform mat4 u_texmat;\n"
        "varying vec2 v_uv;\n"
        "varying vec4 v_col;\n"
        "void main() {\n"
        "  gl_Position = u_mvp * a_pos;\n"
        "  v_uv = (u_texmat * vec4(a_uv, 0.0, 1.0)).xy;\n"
        "  v_col = a_col;\n"
        "}\n";
    static const char *FS =
        "precision mediump float;\n"
        "uniform sampler2D u_tex;\n"
        "uniform int u_use_tex;\n"
        "uniform int u_use_col;\n"
        "varying vec2 v_uv;\n"
        "varying vec4 v_col;\n"
        "void main() {\n"
        "  vec4 c = (u_use_col != 0) ? v_col : vec4(1.0);\n"
        "  if (u_use_tex != 0) c *= texture2D(u_tex, v_uv);\n"
        "  gl_FragColor = c;\n"
        "}\n";

    uint32_t vs = p_glCreateShader(GL_VERTEX_SHADER);
    p_glShaderSource(vs, 1, &VS, NULL);
    p_glCompileShader(vs);
    uint32_t fs = p_glCreateShader(GL_FRAGMENT_SHADER);
    p_glShaderSource(fs, 1, &FS, NULL);
    p_glCompileShader(fs);
    g_prog = p_glCreateProgram();
    p_glAttachShader(g_prog, vs);
    p_glAttachShader(g_prog, fs);
    p_glBindAttribLocation(g_prog, 0, "a_pos");
    p_glBindAttribLocation(g_prog, 1, "a_uv");
    p_glBindAttribLocation(g_prog, 2, "a_col");
    p_glLinkProgram(g_prog);
    g_u_mvp     = p_glGetUniformLocation(g_prog, "u_mvp");
    g_u_texmat  = p_glGetUniformLocation(g_prog, "u_texmat");
    g_u_use_tex = p_glGetUniformLocation(g_prog, "u_use_tex");
    g_u_use_col = p_glGetUniformLocation(g_prog, "u_use_col");
    g_u_tex     = p_glGetUniformLocation(g_prog, "u_tex");
    (void)g_u_color;

    uint32_t bufs[4] = {0, 0, 0, 0};
    p_glGenBuffers(4, bufs);
    g_vbo_pos = bufs[0]; g_vbo_uv = bufs[1]; g_vbo_col = bufs[2]; g_ibo = bufs[3];
    dprintf(2, "[gles1] initialized GLES 1.1 -> GLES2 shim prog=%u vbos=%u,%u,%u,%u\n",
            g_prog, g_vbo_pos, g_vbo_uv, g_vbo_col, g_ibo);
}

/* ---- Matrix operations ---- */
void glMatrixMode(uint32_t mode) { ensure_mats(); g_mat_mode = mode; }
void glLoadIdentity(void) { mat_ident(cur_mat()); }
void glLoadMatrixf(const float *m) { if (m) memcpy(cur_mat()->m, m, 16 * sizeof(float)); }
void glMultMatrixf(const float *m) {
    if (!m) return;
    Mat4 rhs;
    memcpy(rhs.m, m, 16 * sizeof(float));
    Mat4 *c = cur_mat();
    mat_mul(c, c, &rhs);
}
void glPushMatrix(void) {
    ensure_mats();
    if (g_mat_mode == GL_PROJECTION) {
        if (g_proj_top + 1 < 16) { g_proj_stack[g_proj_top + 1] = g_proj_stack[g_proj_top]; g_proj_top++; }
    } else if (g_mat_mode == GL_TEXTURE) {
        if (g_tex_top + 1 < 8) { g_tex_stack[g_tex_top + 1] = g_tex_stack[g_tex_top]; g_tex_top++; }
    } else {
        if (g_mv_top + 1 < 32) { g_mv_stack[g_mv_top + 1] = g_mv_stack[g_mv_top]; g_mv_top++; }
    }
}
void glPopMatrix(void) {
    ensure_mats();
    if (g_mat_mode == GL_PROJECTION) { if (g_proj_top > 0) g_proj_top--; }
    else if (g_mat_mode == GL_TEXTURE) { if (g_tex_top > 0) g_tex_top--; }
    else { if (g_mv_top > 0) g_mv_top--; }
}
void glOrthof(float l, float r, float b, float t, float n, float f) {
    Mat4 o;
    memset(o.m, 0, sizeof(o.m));
    float rl = r - l, tb = t - b, fn = f - n;
    if (rl == 0.0f) rl = 1.0f;
    if (tb == 0.0f) tb = 1.0f;
    if (fn == 0.0f) fn = 1.0f;
    o.m[0]  =  2.0f / rl;
    o.m[5]  =  2.0f / tb;
    o.m[10] = -2.0f / fn;
    o.m[12] = -(r + l) / rl;
    o.m[13] = -(t + b) / tb;
    o.m[14] = -(f + n) / fn;
    o.m[15] =  1.0f;
    Mat4 *c = cur_mat();
    mat_mul(c, c, &o);
}
void glTranslatef(float x, float y, float z) {
    Mat4 t;
    mat_ident(&t);
    t.m[12] = x; t.m[13] = y; t.m[14] = z;
    Mat4 *c = cur_mat();
    mat_mul(c, c, &t);
}
void glScalef(float x, float y, float z) {
    Mat4 s;
    mat_ident(&s);
    s.m[0] = x; s.m[5] = y; s.m[10] = z;
    Mat4 *c = cur_mat();
    mat_mul(c, c, &s);
}
void glRotatef(float angle, float x, float y, float z) {
    float len = sqrtf(x * x + y * y + z * z);
    if (len < 1e-6f) return;
    x /= len; y /= len; z /= len;
    float rad = angle * (3.14159265358979323846f / 180.0f);
    float s = sinf(rad), c = cosf(rad), ic = 1.0f - c;
    Mat4 r;
    mat_ident(&r);
    r.m[0]  = x * x * ic + c;     r.m[4]  = x * y * ic - z * s; r.m[8]  = x * z * ic + y * s;
    r.m[1]  = y * x * ic + z * s; r.m[5]  = y * y * ic + c;     r.m[9]  = y * z * ic - x * s;
    r.m[2]  = z * x * ic - y * s; r.m[6]  = z * y * ic + x * s; r.m[10] = z * z * ic + c;
    Mat4 *cm = cur_mat();
    mat_mul(cm, cm, &r);
}

/* ---- Client vertex array state ---- */
void glEnableClientState(uint32_t arr) {
    if (arr == GL_VERTEX_ARRAY) g_va_pos.enabled = 1;
    else if (arr == GL_TEXTURE_COORD_ARRAY) g_va_uv.enabled = 1;
    else if (arr == GL_COLOR_ARRAY) g_va_col.enabled = 1;
}
void glDisableClientState(uint32_t arr) {
    if (arr == GL_VERTEX_ARRAY) g_va_pos.enabled = 0;
    else if (arr == GL_TEXTURE_COORD_ARRAY) g_va_uv.enabled = 0;
    else if (arr == GL_COLOR_ARRAY) g_va_col.enabled = 0;
}
void glVertexPointer(int32_t size, uint32_t type, int32_t stride, const void *ptr) {
    g_va_pos.size = size; g_va_pos.type = type; g_va_pos.stride = stride; g_va_pos.ptr = ptr;
}
void glTexCoordPointer(int32_t size, uint32_t type, int32_t stride, const void *ptr) {
    g_va_uv.size = size; g_va_uv.type = type; g_va_uv.stride = stride; g_va_uv.ptr = ptr;
}
void glColorPointer(int32_t size, uint32_t type, int32_t stride, const void *ptr) {
    g_va_col.size = size; g_va_col.type = type; g_va_col.stride = stride; g_va_col.ptr = ptr;
}
void glNormalPointer(uint32_t type, int32_t stride, const void *ptr) {
    (void)type; (void)stride; (void)ptr;
}
void glColor4f(float r, float g, float b, float a) {
    g_cur_color[0] = r; g_cur_color[1] = g; g_cur_color[2] = b; g_cur_color[3] = a;
}
void glColor4ub(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    g_cur_color[0] = r / 255.0f; g_cur_color[1] = g / 255.0f; g_cur_color[2] = b / 255.0f; g_cur_color[3] = a / 255.0f;
}
void glLightfv(uint32_t light, uint32_t pname, const float *params) {
    (void)light; (void)pname; (void)params;
}

static size_t gl_type_bytes(uint32_t type) {
    switch (type) {
        case GL_BYTE: case GL_UNSIGNED_BYTE: return 1;
        case GL_SHORT: case GL_UNSIGNED_SHORT: return 2;
        case GL_FLOAT: default: return 4;
    }
}

static void upload_client_arr(uint32_t vbo, uint32_t loc, const ClientArr *a, uint32_t nverts, uint8_t norm) {
    size_t elem = (size_t)a->size * gl_type_bytes(a->type);
    size_t stride = (a->stride > 0) ? (size_t)a->stride : elem;
    size_t total = (size_t)nverts * elem;
    const void *src = a->ptr;
    if (stride != elem) {
        if (total > g_pack_cap) {
            size_t nc = (total < 65536) ? 65536 : total * 2;
            uint8_t *nb = (uint8_t *)realloc(g_pack_buf, nc);
            if (!nb) return;
            g_pack_buf = nb; g_pack_cap = nc;
        }
        const uint8_t *in = (const uint8_t *)a->ptr;
        uint8_t *out = g_pack_buf;
        for (uint32_t i = 0; i < nverts; i++) {
            memcpy(out + i * elem, in + i * stride, elem);
        }
        src = g_pack_buf;
    }
    p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (ssize_t)total, src, GL_STREAM_DRAW);
    p_glEnableVertexAttribArray(loc);
    p_glVertexAttribPointer(loc, a->size, a->type, norm, 0, NULL);
}

static void setup_ffp_draw(uint32_t nverts) {
    p_glUseProgram(g_prog);
    Mat4 mvp;
    mat_mul(&mvp, &g_proj_stack[g_proj_top], &g_mv_stack[g_mv_top]);
    p_glUniformMatrix4fv(g_u_mvp, 1, 0, mvp.m);
    p_glUniformMatrix4fv(g_u_texmat, 1, 0, g_tex_stack[g_tex_top].m);
    int use_tex = (g_tex2d_enabled && g_va_uv.enabled && g_va_uv.ptr != NULL) ? 1 : 0;
    int use_col = (g_va_col.enabled && g_va_col.ptr != NULL) ? 1 : 0;
    p_glUniform1i(g_u_use_tex, use_tex);
    p_glUniform1i(g_u_use_col, use_col);
    p_glUniform1i(g_u_tex, 0);

    upload_client_arr(g_vbo_pos, 0, &g_va_pos, nverts, 0);
    if (use_tex) upload_client_arr(g_vbo_uv, 1, &g_va_uv, nverts, 0);
    else p_glDisableVertexAttribArray(1);
    if (use_col) upload_client_arr(g_vbo_col, 2, &g_va_col, nverts, (g_va_col.type == GL_UNSIGNED_BYTE) ? 1 : 0);
    else p_glDisableVertexAttribArray(2);
}

void glDrawElements(uint32_t mode, int32_t count, uint32_t type, const void *indices) {
    ensure_gles2();
    if (!g_prog || count <= 0 || !indices || !g_va_pos.enabled || !g_va_pos.ptr) return;
    uint32_t max_idx = 0;
    size_t idx_bytes = 0;
    if (type == GL_UNSIGNED_SHORT) {
        const uint16_t *p = (const uint16_t *)indices;
        for (int32_t i = 0; i < count; i++) if (p[i] > max_idx) max_idx = p[i];
        idx_bytes = (size_t)count * 2;
    } else if (type == GL_UNSIGNED_BYTE) {
        const uint8_t *p = (const uint8_t *)indices;
        for (int32_t i = 0; i < count; i++) if (p[i] > max_idx) max_idx = p[i];
        idx_bytes = (size_t)count;
    } else {
        return;
    }
    setup_ffp_draw(max_idx + 1);
    p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ibo);
    p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (ssize_t)idx_bytes, indices, GL_STREAM_DRAW);
    p_glDrawElements(mode, count, type, NULL);
}

void glDrawArrays(uint32_t mode, int32_t first, int32_t count) {
    ensure_gles2();
    if (!g_prog || count <= 0 || first < 0 || !g_va_pos.enabled || !g_va_pos.ptr) return;
    setup_ffp_draw((uint32_t)(first + count));
    p_glDrawArrays(mode, first, count);
}

/* ---- State & Texture & FBO passthroughs ---- */
void glEnable(uint32_t cap) {
    ensure_gles2();
    if (cap == GL_TEXTURE_2D) { g_tex2d_enabled = 1; return; }
    switch (cap) {
        case GL_BLEND: case GL_CULL_FACE: case GL_DEPTH_TEST:
        case GL_SCISSOR_TEST: case GL_STENCIL_TEST: case GL_DITHER:
        case GL_POLYGON_OFFSET_FILL: case GL_SAMPLE_ALPHA_TO_COVERAGE:
        case GL_SAMPLE_COVERAGE:
            p_glEnable(cap);
            break;
        default: break; /* ignore GLES1-only caps (GL_LIGHTING, GL_ALPHA_TEST, etc.) */
    }
}
void glDisable(uint32_t cap) {
    ensure_gles2();
    if (cap == GL_TEXTURE_2D) { g_tex2d_enabled = 0; return; }
    switch (cap) {
        case GL_BLEND: case GL_CULL_FACE: case GL_DEPTH_TEST:
        case GL_SCISSOR_TEST: case GL_STENCIL_TEST: case GL_DITHER:
        case GL_POLYGON_OFFSET_FILL: case GL_SAMPLE_ALPHA_TO_COVERAGE:
        case GL_SAMPLE_COVERAGE:
            p_glDisable(cap);
            break;
        default: break;
    }
}
void glGenTextures(int32_t n, uint32_t *t) { ensure_gles2(); p_glGenTextures(n, t); }
void glDeleteTextures(int32_t n, const uint32_t *t) { ensure_gles2(); p_glDeleteTextures(n, t); }
void glBindTexture(uint32_t target, uint32_t tex) { ensure_gles2(); p_glBindTexture(target, tex); }
void glActiveTexture(uint32_t unit) { ensure_gles2(); p_glActiveTexture(unit); }
void glTexImage2D(uint32_t target, int32_t lvl, int32_t ifmt, int32_t w, int32_t h, int32_t b, uint32_t fmt, uint32_t ty, const void *p) {
    ensure_gles2();
    p_glTexImage2D(target, lvl, ifmt, w, h, b, fmt, ty, p);
}
void glTexSubImage2D(uint32_t target, int32_t lvl, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t fmt, uint32_t ty, const void *p) {
    ensure_gles2();
    p_glTexSubImage2D(target, lvl, x, y, w, h, fmt, ty, p);
}
void glTexParameteri(uint32_t target, uint32_t pn, int32_t p) { ensure_gles2(); p_glTexParameteri(target, pn, p); }
void glTexParameterf(uint32_t target, uint32_t pn, float p) { ensure_gles2(); p_glTexParameterf(target, pn, p); }
void glGenFramebuffersOES(int32_t n, uint32_t *f) { ensure_gles2(); p_glGenFramebuffers(n, f); }
void glBindFramebufferOES(uint32_t target, uint32_t fb) { ensure_gles2(); p_glBindFramebuffer(target, fb); }
void glFramebufferTexture2DOES(uint32_t target, uint32_t att, uint32_t tt, uint32_t tex, int32_t lvl) {
    ensure_gles2();
    p_glFramebufferTexture2D(target, att, tt, tex, lvl);
}
void glClear(uint32_t mask) { ensure_gles2(); p_glClear(mask); }
void glClearColor(float r, float g, float b, float a) { ensure_gles2(); p_glClearColor(r, g, b, a); }
void glBlendFunc(uint32_t s, uint32_t d) { ensure_gles2(); p_glBlendFunc(s, d); }
void glViewport(int32_t x, int32_t y, int32_t w, int32_t h) { ensure_gles2(); p_glViewport(x, y, w, h); }
void glScissor(int32_t x, int32_t y, int32_t w, int32_t h) { ensure_gles2(); p_glScissor(x, y, w, h); }
void glGetIntegerv(uint32_t pn, int32_t *p) { ensure_gles2(); p_glGetIntegerv(pn, p); }
void glReadPixels(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t f, uint32_t t, void *p) {
    ensure_gles2();
    p_glReadPixels(x, y, w, h, f, t, p);
}
void glPixelStorei(uint32_t pn, int32_t p) { ensure_gles2(); p_glPixelStorei(pn, p); }
void glColorMask(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { ensure_gles2(); p_glColorMask(r, g, b, a); }
void glDepthMask(uint8_t flag) { ensure_gles2(); p_glDepthMask(flag); }
void glDepthFunc(uint32_t fn) { ensure_gles2(); p_glDepthFunc(fn); }
uint32_t glGetError(void) { return 0; }
