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
typedef unsigned long long uint64_t;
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
static void (*p_glUniform4f)(int32_t, float, float, float, float);
static void (*p_glUniformMatrix4fv)(int32_t, int32_t, uint8_t, const float *);
static void (*p_glGenBuffers)(int32_t, uint32_t *);
static void (*p_glDeleteBuffers)(int32_t, const uint32_t *);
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
static void (*p_glCompressedTexImage2D)(uint32_t, int32_t, uint32_t, int32_t, int32_t, int32_t, int32_t, const void *);
static void (*p_glTexParameteri)(uint32_t, uint32_t, int32_t);
static void (*p_glTexParameterf)(uint32_t, uint32_t, float);
static void (*p_glGenFramebuffers)(int32_t, uint32_t *);
static void (*p_glDeleteFramebuffers)(int32_t, const uint32_t *);
static void (*p_glBindFramebuffer)(uint32_t, uint32_t);
static void (*p_glFramebufferTexture2D)(uint32_t, uint32_t, uint32_t, uint32_t, int32_t);
static void (*p_glFramebufferRenderbuffer)(uint32_t, uint32_t, uint32_t, uint32_t);
static uint32_t (*p_glCheckFramebufferStatus)(uint32_t);
static void (*p_glGenRenderbuffers)(int32_t, uint32_t *);
static void (*p_glDeleteRenderbuffers)(int32_t, const uint32_t *);
static void (*p_glBindRenderbuffer)(uint32_t, uint32_t);
static void (*p_glRenderbufferStorage)(uint32_t, uint32_t, int32_t, int32_t);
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
static void (*p_glFrontFace)(uint32_t);
static void (*p_glLineWidth)(float);
static void (*p_glFinish)(void);
static void (*p_unapk_gles_upload_attrib)(uint32_t, uint32_t, int32_t, uint32_t, uint8_t, int32_t, ssize_t, const void *, uint32_t);

/* Fixed-function shader & VBOs */
#define MAX_TEX_UNITS 4
static uint32_t g_prog = 0;
static int32_t g_u_mvp = -1, g_u_texmat = -1, g_u_texmat1 = -1;
static int32_t g_u_use_tex = -1, g_u_use_tex1 = -1, g_u_use_col = -1;
static int32_t g_u_tex = -1, g_u_tex1 = -1, g_u_color = -1;
static uint32_t g_vbo_pos = 0, g_vbo_uv = 0, g_vbo_uv1 = 0, g_vbo_col = 0, g_ibo = 0;
static uint32_t g_user_ab = 0, g_user_eb = 0;

/* Matrix stacks (column-major 4x4) */
typedef struct { float m[16]; } Mat4;
static Mat4 g_mv_stack[32];
static Mat4 g_proj_stack[16];
static Mat4 g_tex_stack[MAX_TEX_UNITS][8];
static int g_mv_top = 0, g_proj_top = 0, g_tex_top[MAX_TEX_UNITS] = {0, 0, 0, 0};
static uint32_t g_mat_mode = GL_MODELVIEW;
static int g_mat_inited = 0;
static int g_act_tex = 0;
static int g_client_act_tex = 0;

/* Client state */
typedef struct {
    int enabled;
    int32_t size;
    uint32_t type;
    int32_t stride;
    const void *ptr;
    uint32_t vbo;
} ClientArr;

static ClientArr g_va_pos = {0, 2, GL_FLOAT, 0, NULL, 0};
static ClientArr g_va_uv[MAX_TEX_UNITS] = {
    {0, 2, GL_FLOAT, 0, NULL, 0},
    {0, 2, GL_FLOAT, 0, NULL, 0},
    {0, 2, GL_FLOAT, 0, NULL, 0},
    {0, 2, GL_FLOAT, 0, NULL, 0},
};
static ClientArr g_va_col = {0, 4, GL_UNSIGNED_BYTE, 0, NULL, 0};
static int g_tex2d_enabled[MAX_TEX_UNITS] = {0, 0, 0, 0};
static float g_cur_color[4] = {1.0f, 1.0f, 1.0f, 1.0f};

/* Cached GLES2 state to eliminate redundant per-draw IPC calls */
static int g_mvp_dirty = 1;
static int g_texmat_dirty[2] = {1, 1};
static int g_color_dirty = 1;
static int g_sent_use_tex = -1, g_sent_use_tex1 = -1, g_sent_use_col = -1;
static int g_attrib_on[4] = {-1, -1, -1, -1};
static int g_sent_act_tex = 0;
static uint32_t g_bound_ab = 0;

static void mark_mat_dirty(void) {
    if (g_mat_mode == GL_TEXTURE) {
        if (g_act_tex < 2) g_texmat_dirty[g_act_tex] = 1;
    } else {
        g_mvp_dirty = 1;
    }
}

static void sync_act_tex(void) {
    if (g_sent_act_tex != g_act_tex) {
        g_sent_act_tex = g_act_tex;
        p_glActiveTexture(0x84C0u + (uint32_t)g_act_tex);
    }
}

static void bind_ab(uint32_t buf) {
    if (g_bound_ab != buf) {
        g_bound_ab = buf;
        p_glBindBuffer(GL_ARRAY_BUFFER, buf);
    }
}

static void set_attrib(uint32_t loc, int on) {
    if (g_attrib_on[loc] != on) {
        g_attrib_on[loc] = on;
        if (on) p_glEnableVertexAttribArray(loc);
        else p_glDisableVertexAttribArray(loc);
    }
}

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
    for (int i = 0; i < MAX_TEX_UNITS; i++) mat_ident(&g_tex_stack[i][0]);
}

static Mat4 *cur_mat(void) {
    ensure_mats();
    if (g_mat_mode == GL_PROJECTION) return &g_proj_stack[g_proj_top];
    if (g_mat_mode == GL_TEXTURE) return &g_tex_stack[g_act_tex][g_tex_top[g_act_tex]];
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
    LOAD(glUniform1i); LOAD(glUniform4f); LOAD(glUniformMatrix4fv);
    LOAD(glGenBuffers); LOAD(glDeleteBuffers); LOAD(glBindBuffer); LOAD(glBufferData);
    LOAD(glEnableVertexAttribArray); LOAD(glDisableVertexAttribArray);
    LOAD(glVertexAttribPointer); LOAD(glDrawElements); LOAD(glDrawArrays);
    LOAD(glGenTextures); LOAD(glDeleteTextures); LOAD(glBindTexture);
    LOAD(glActiveTexture); LOAD(glTexImage2D); LOAD(glTexSubImage2D);
    LOAD(glCompressedTexImage2D); LOAD(glTexParameteri); LOAD(glTexParameterf);
    LOAD(glGenFramebuffers); LOAD(glDeleteFramebuffers); LOAD(glBindFramebuffer);
    LOAD(glFramebufferTexture2D); LOAD(glFramebufferRenderbuffer); LOAD(glCheckFramebufferStatus);
    LOAD(glGenRenderbuffers); LOAD(glDeleteRenderbuffers); LOAD(glBindRenderbuffer); LOAD(glRenderbufferStorage);
    LOAD(glClear); LOAD(glClearColor); LOAD(glBlendFunc);
    LOAD(glEnable); LOAD(glDisable); LOAD(glViewport); LOAD(glScissor);
    LOAD(glGetIntegerv); LOAD(glReadPixels); LOAD(glPixelStorei);
    LOAD(glColorMask); LOAD(glDepthMask); LOAD(glDepthFunc);
    LOAD(glFrontFace); LOAD(glLineWidth); LOAD(glFinish);
    LOAD(unapk_gles_upload_attrib); /* optional fast path: NULL on older libGLESv2 */
#undef LOAD

    static const char *VS =
        "precision highp float;\n"
        "attribute vec4 a_pos;\n"
        "attribute vec2 a_uv;\n"
        "attribute vec4 a_col;\n"
        "attribute vec2 a_uv1;\n"
        "uniform mat4 u_mvp;\n"
        "uniform mat4 u_texmat;\n"
        "uniform mat4 u_texmat1;\n"
        "varying vec2 v_uv;\n"
        "varying vec2 v_uv1;\n"
        "varying vec4 v_col;\n"
        "void main() {\n"
        "  gl_Position = u_mvp * a_pos;\n"
        "  v_uv = (u_texmat * vec4(a_uv, 0.0, 1.0)).xy;\n"
        "  v_uv1 = (u_texmat1 * vec4(a_uv1, 0.0, 1.0)).xy;\n"
        "  v_col = a_col;\n"
        "}\n";
    static const char *FS =
        "precision mediump float;\n"
        "uniform sampler2D u_tex;\n"
        "uniform sampler2D u_tex1;\n"
        "uniform int u_use_tex;\n"
        "uniform int u_use_tex1;\n"
        "uniform int u_use_col;\n"
        "uniform vec4 u_color;\n"
        "varying vec2 v_uv;\n"
        "varying vec2 v_uv1;\n"
        "varying vec4 v_col;\n"
        "void main() {\n"
        "  vec4 c = (u_use_col != 0) ? v_col : u_color;\n"
        "  if (u_use_tex != 0) c *= texture2D(u_tex, v_uv);\n"
        "  if (u_use_tex1 != 0) c *= texture2D(u_tex1, v_uv1);\n"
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
    p_glBindAttribLocation(g_prog, 3, "a_uv1");
    p_glLinkProgram(g_prog);
    g_u_mvp      = p_glGetUniformLocation(g_prog, "u_mvp");
    g_u_texmat   = p_glGetUniformLocation(g_prog, "u_texmat");
    g_u_texmat1  = p_glGetUniformLocation(g_prog, "u_texmat1");
    g_u_use_tex  = p_glGetUniformLocation(g_prog, "u_use_tex");
    g_u_use_tex1 = p_glGetUniformLocation(g_prog, "u_use_tex1");
    g_u_use_col  = p_glGetUniformLocation(g_prog, "u_use_col");
    g_u_tex      = p_glGetUniformLocation(g_prog, "u_tex");
    g_u_tex1     = p_glGetUniformLocation(g_prog, "u_tex1");
    g_u_color    = p_glGetUniformLocation(g_prog, "u_color");

    uint32_t bufs[5] = {0, 0, 0, 0, 0};
    p_glGenBuffers(5, bufs);
    g_vbo_pos = bufs[0]; g_vbo_uv = bufs[1]; g_vbo_col = bufs[2]; g_ibo = bufs[3]; g_vbo_uv1 = bufs[4];
    p_glUseProgram(g_prog);
    p_glUniform1i(g_u_tex, 0);
    p_glUniform1i(g_u_tex1, 1);
    dprintf(2, "[gles1] initialized GLES 1.1 -> GLES2 shim prog=%u vbos=%u,%u,%u,%u,%u\n",
            g_prog, g_vbo_pos, g_vbo_uv, g_vbo_col, g_ibo, g_vbo_uv1);
}

/* ---- Matrix operations ---- */
void glMatrixMode(uint32_t mode) { ensure_mats(); g_mat_mode = mode; }
void glLoadIdentity(void) { mat_ident(cur_mat()); mark_mat_dirty(); }
void glLoadMatrixf(const float *m) { if (m) { memcpy(cur_mat()->m, m, 16 * sizeof(float)); mark_mat_dirty(); } }
void glMultMatrixf(const float *m) {
    if (!m) return;
    Mat4 rhs;
    memcpy(rhs.m, m, 16 * sizeof(float));
    Mat4 *c = cur_mat();
    mat_mul(c, c, &rhs);
    mark_mat_dirty();
}
void glPushMatrix(void) {
    ensure_mats();
    if (g_mat_mode == GL_PROJECTION) {
        if (g_proj_top + 1 < 16) { g_proj_stack[g_proj_top + 1] = g_proj_stack[g_proj_top]; g_proj_top++; }
    } else if (g_mat_mode == GL_TEXTURE) {
        int t = g_tex_top[g_act_tex];
        if (t + 1 < 8) { g_tex_stack[g_act_tex][t + 1] = g_tex_stack[g_act_tex][t]; g_tex_top[g_act_tex] = t + 1; }
    } else {
        if (g_mv_top + 1 < 32) { g_mv_stack[g_mv_top + 1] = g_mv_stack[g_mv_top]; g_mv_top++; }
    }
}
void glPopMatrix(void) {
    ensure_mats();
    if (g_mat_mode == GL_PROJECTION) { if (g_proj_top > 0) g_proj_top--; }
    else if (g_mat_mode == GL_TEXTURE) { if (g_tex_top[g_act_tex] > 0) g_tex_top[g_act_tex]--; }
    else { if (g_mv_top > 0) g_mv_top--; }
    mark_mat_dirty();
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
    mark_mat_dirty();
}
void glTranslatef(float x, float y, float z) {
    Mat4 t;
    mat_ident(&t);
    t.m[12] = x; t.m[13] = y; t.m[14] = z;
    Mat4 *c = cur_mat();
    mat_mul(c, c, &t);
    mark_mat_dirty();
}
void glScalef(float x, float y, float z) {
    Mat4 s;
    mat_ident(&s);
    s.m[0] = x; s.m[5] = y; s.m[10] = z;
    Mat4 *c = cur_mat();
    mat_mul(c, c, &s);
    mark_mat_dirty();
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
    mark_mat_dirty();
}

/* ---- Client vertex array state ---- */
void glEnableClientState(uint32_t arr) {
    if (arr == GL_VERTEX_ARRAY) g_va_pos.enabled = 1;
    else if (arr == GL_TEXTURE_COORD_ARRAY) g_va_uv[g_client_act_tex].enabled = 1;
    else if (arr == GL_COLOR_ARRAY) g_va_col.enabled = 1;
}
void glDisableClientState(uint32_t arr) {
    if (arr == GL_VERTEX_ARRAY) g_va_pos.enabled = 0;
    else if (arr == GL_TEXTURE_COORD_ARRAY) g_va_uv[g_client_act_tex].enabled = 0;
    else if (arr == GL_COLOR_ARRAY) g_va_col.enabled = 0;
}
void glVertexPointer(int32_t size, uint32_t type, int32_t stride, const void *ptr) {
    g_va_pos.size = size; g_va_pos.type = type; g_va_pos.stride = stride; g_va_pos.ptr = ptr; g_va_pos.vbo = g_user_ab;
}
void glTexCoordPointer(int32_t size, uint32_t type, int32_t stride, const void *ptr) {
    ClientArr *u = &g_va_uv[g_client_act_tex];
    u->size = size; u->type = type; u->stride = stride; u->ptr = ptr; u->vbo = g_user_ab;
}
void glColorPointer(int32_t size, uint32_t type, int32_t stride, const void *ptr) {
    g_va_col.size = size; g_va_col.type = type; g_va_col.stride = stride; g_va_col.ptr = ptr; g_va_col.vbo = g_user_ab;
}
void glNormalPointer(uint32_t type, int32_t stride, const void *ptr) {
    (void)type; (void)stride; (void)ptr;
}
void glColor4f(float r, float g, float b, float a) {
    if (g_cur_color[0] != r || g_cur_color[1] != g || g_cur_color[2] != b || g_cur_color[3] != a) {
        g_cur_color[0] = r; g_cur_color[1] = g; g_cur_color[2] = b; g_cur_color[3] = a;
        g_color_dirty = 1;
    }
}
void glColor4ub(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    glColor4f(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}
void glLightfv(uint32_t light, uint32_t pname, const float *params) { (void)light; (void)pname; (void)params; }
void glMaterialfv(uint32_t face, uint32_t pname, const float *params) { (void)face; (void)pname; (void)params; }
void glClientActiveTexture(uint32_t tex) {
    int u = (int)(tex - 0x84C0u);
    if (u >= 0 && u < MAX_TEX_UNITS) g_client_act_tex = u;
}
void glTexEnvi(uint32_t target, uint32_t pname, int32_t param) { (void)target; (void)pname; (void)param; }

void glGenBuffers(int32_t n, uint32_t *b) { ensure_gles2(); p_glGenBuffers(n, b); }
void glDeleteBuffers(int32_t n, const uint32_t *b) { ensure_gles2(); p_glDeleteBuffers(n, b); }
void glBindBuffer(uint32_t target, uint32_t buf) {
    ensure_gles2();
    if (target == GL_ARRAY_BUFFER) { g_user_ab = buf; bind_ab(buf); return; }
    if (target == GL_ELEMENT_ARRAY_BUFFER) g_user_eb = buf;
    p_glBindBuffer(target, buf);
}
void glBufferData(uint32_t target, ssize_t size, const void *data, uint32_t usage) {
    ensure_gles2();
    if (target == GL_ARRAY_BUFFER) bind_ab(g_user_ab);
    p_glBufferData(target, size, data, usage);
}

static size_t gl_type_bytes(uint32_t type) {
    switch (type) {
        case GL_BYTE: case GL_UNSIGNED_BYTE: return 1;
        case GL_SHORT: case GL_UNSIGNED_SHORT: return 2;
        case GL_FLOAT: default: return 4;
    }
}

static void upload_client_arr(uint32_t vbo, uint32_t loc, const ClientArr *a, uint32_t first, uint32_t nverts, uint8_t norm) {
    if (a->vbo != 0) {
        bind_ab(a->vbo);
        set_attrib(loc, 1);
        p_glVertexAttribPointer(loc, a->size, a->type, norm, a->stride, a->ptr);
        return;
    }
    size_t elem = (size_t)a->size * gl_type_bytes(a->type);
    size_t stride = (a->stride > 0) ? (size_t)a->stride : elem;
    size_t total = (size_t)nverts * elem;
    const uint8_t *base = (const uint8_t *)a->ptr + (size_t)first * stride;
    const void *src = base;
    if (stride != elem) {
        if (total > g_pack_cap) {
            size_t nc = (total < 65536) ? 65536 : total * 2;
            uint8_t *nb = (uint8_t *)realloc(g_pack_buf, nc);
            if (!nb) return;
            g_pack_buf = nb; g_pack_cap = nc;
        }
        uint8_t *out = g_pack_buf;
        for (uint32_t i = 0; i < nverts; i++) {
            memcpy(out + i * elem, base + i * stride, elem);
        }
        src = g_pack_buf;
    }
    if (p_unapk_gles_upload_attrib) {
        /* One emulated crossing instead of three — critical under qemu-arm double
         * translation (armeabi-v7a): bind+upload+pointer as a single stream packet. */
        p_unapk_gles_upload_attrib(vbo, loc, a->size, a->type, norm, 0, (ssize_t)total, src, GL_STREAM_DRAW);
        g_bound_ab = vbo;
        set_attrib(loc, 1);
        return;
    }
    bind_ab(vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (ssize_t)total, src, GL_STREAM_DRAW);
    set_attrib(loc, 1);
    p_glVertexAttribPointer(loc, a->size, a->type, norm, 0, NULL);
}

static void setup_ffp_draw(uint32_t first, uint32_t nverts) {
    if (g_mvp_dirty) {
        Mat4 mvp;
        mat_mul(&mvp, &g_proj_stack[g_proj_top], &g_mv_stack[g_mv_top]);
        p_glUniformMatrix4fv(g_u_mvp, 1, 0, mvp.m);
        g_mvp_dirty = 0;
    }
    if (g_texmat_dirty[0]) {
        p_glUniformMatrix4fv(g_u_texmat, 1, 0, g_tex_stack[0][g_tex_top[0]].m);
        g_texmat_dirty[0] = 0;
    }
    if (g_texmat_dirty[1]) {
        p_glUniformMatrix4fv(g_u_texmat1, 1, 0, g_tex_stack[1][g_tex_top[1]].m);
        g_texmat_dirty[1] = 0;
    }
    int use_tex = (g_tex2d_enabled[0] && g_va_uv[0].enabled && (g_va_uv[0].vbo != 0 || g_va_uv[0].ptr != NULL)) ? 1 : 0;
    int use_tex1 = (g_tex2d_enabled[1] && g_va_uv[1].enabled && (g_va_uv[1].vbo != 0 || g_va_uv[1].ptr != NULL)) ? 1 : 0;
    int use_col = (g_va_col.enabled && (g_va_col.vbo != 0 || g_va_col.ptr != NULL)) ? 1 : 0;
    if (g_sent_use_tex != use_tex) { g_sent_use_tex = use_tex; p_glUniform1i(g_u_use_tex, use_tex); }
    if (g_sent_use_tex1 != use_tex1) { g_sent_use_tex1 = use_tex1; p_glUniform1i(g_u_use_tex1, use_tex1); }
    if (g_sent_use_col != use_col) { g_sent_use_col = use_col; p_glUniform1i(g_u_use_col, use_col); }
    if (!use_col && g_color_dirty) {
        p_glUniform4f(g_u_color, g_cur_color[0], g_cur_color[1], g_cur_color[2], g_cur_color[3]);
        g_color_dirty = 0;
    }

    upload_client_arr(g_vbo_pos, 0, &g_va_pos, first, nverts, 0);
    if (use_tex) upload_client_arr(g_vbo_uv, 1, &g_va_uv[0], first, nverts, 0);
    else set_attrib(1, 0);
    if (use_col) upload_client_arr(g_vbo_col, 2, &g_va_col, first, nverts, (g_va_col.type == GL_UNSIGNED_BYTE) ? 1 : 0);
    else set_attrib(2, 0);
    if (use_tex1) upload_client_arr(g_vbo_uv1, 3, &g_va_uv[1], first, nverts, 0);
    else set_attrib(3, 0);
}

void glDrawElements(uint32_t mode, int32_t count, uint32_t type, const void *indices) {
    ensure_gles2();
    if (!g_prog || count <= 0 || !g_va_pos.enabled || (g_va_pos.vbo == 0 && !g_va_pos.ptr)) return;
    if (g_user_eb != 0) {
        setup_ffp_draw(0, 0);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_user_eb);
        p_glDrawElements(mode, count, type, indices);
        return;
    }
    if (!indices) return;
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
    setup_ffp_draw(0, max_idx + 1);
    p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ibo);
    p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (ssize_t)idx_bytes, indices, GL_STREAM_DRAW);
    p_glDrawElements(mode, count, type, NULL);
    p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_user_eb);
}

void glDrawArrays(uint32_t mode, int32_t first, int32_t count) {
    ensure_gles2();
    if (!g_prog || count <= 0 || first < 0 || !g_va_pos.enabled || (g_va_pos.vbo == 0 && !g_va_pos.ptr)) return;
    int any_vbo = (g_va_pos.vbo != 0) ||
                  (g_va_uv[0].enabled && g_va_uv[0].vbo != 0) ||
                  (g_va_uv[1].enabled && g_va_uv[1].vbo != 0) ||
                  (g_va_col.enabled && g_va_col.vbo != 0);
    if (first > 0 && !any_vbo) {
        setup_ffp_draw((uint32_t)first, (uint32_t)count);
        p_glDrawArrays(mode, 0, count);
    } else {
        setup_ffp_draw(0, (uint32_t)(first + count));
        p_glDrawArrays(mode, first, count);
    }
}

/* ---- State & Texture & FBO passthroughs ---- */
void glEnable(uint32_t cap) {
    ensure_gles2();
    if (cap == GL_TEXTURE_2D) { g_tex2d_enabled[g_act_tex] = 1; return; }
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
    if (cap == GL_TEXTURE_2D) { g_tex2d_enabled[g_act_tex] = 0; return; }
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
void glBindTexture(uint32_t target, uint32_t tex) { ensure_gles2(); sync_act_tex(); p_glBindTexture(target, tex); }
void glActiveTexture(uint32_t unit) {
    ensure_gles2();
    int u = (int)(unit - 0x84C0u);
    if (u >= 0 && u < MAX_TEX_UNITS) g_act_tex = u;
}
void glTexImage2D(uint32_t target, int32_t lvl, int32_t ifmt, int32_t w, int32_t h, int32_t b, uint32_t fmt, uint32_t ty, const void *p) {
    ensure_gles2();
    sync_act_tex();
    p_glTexImage2D(target, lvl, ifmt, w, h, b, fmt, ty, p);
}
void glTexSubImage2D(uint32_t target, int32_t lvl, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t fmt, uint32_t ty, const void *p) {
    ensure_gles2();
    sync_act_tex();
    p_glTexSubImage2D(target, lvl, x, y, w, h, fmt, ty, p);
}
void glCompressedTexImage2D(uint32_t t, int32_t l, uint32_t ifmt, int32_t w, int32_t h, int32_t b, int32_t sz, const void *d) {
    ensure_gles2();
    sync_act_tex();
    if (p_glCompressedTexImage2D) p_glCompressedTexImage2D(t, l, ifmt, w, h, b, sz, d);
}
void glTexParameteri(uint32_t target, uint32_t pn, int32_t p) { ensure_gles2(); sync_act_tex(); p_glTexParameteri(target, pn, p); }
void glTexParameterf(uint32_t target, uint32_t pn, float p) { ensure_gles2(); sync_act_tex(); p_glTexParameterf(target, pn, p); }
void glGenFramebuffersOES(int32_t n, uint32_t *f) { ensure_gles2(); p_glGenFramebuffers(n, f); }
void glDeleteFramebuffersOES(int32_t n, const uint32_t *f) { ensure_gles2(); p_glDeleteFramebuffers(n, f); }
void glBindFramebufferOES(uint32_t target, uint32_t fb) { ensure_gles2(); p_glBindFramebuffer(target, fb); }
void glFramebufferTexture2DOES(uint32_t target, uint32_t att, uint32_t tt, uint32_t tex, int32_t lvl) {
    ensure_gles2();
    p_glFramebufferTexture2D(target, att, tt, tex, lvl);
}
void glFramebufferRenderbufferOES(uint32_t target, uint32_t att, uint32_t rbt, uint32_t rb) {
    ensure_gles2();
    p_glFramebufferRenderbuffer(target, att, rbt, rb);
}
uint32_t glCheckFramebufferStatusOES(uint32_t target) {
    ensure_gles2();
    return p_glCheckFramebufferStatus ? p_glCheckFramebufferStatus(target) : 0x8CD5;
}
void glGenRenderbuffersOES(int32_t n, uint32_t *r) { ensure_gles2(); p_glGenRenderbuffers(n, r); }
void glDeleteRenderbuffersOES(int32_t n, const uint32_t *r) { ensure_gles2(); p_glDeleteRenderbuffers(n, r); }
void glBindRenderbufferOES(uint32_t target, uint32_t rb) { ensure_gles2(); p_glBindRenderbuffer(target, rb); }
void glRenderbufferStorageOES(uint32_t target, uint32_t ifmt, int32_t w, int32_t h) {
    ensure_gles2();
    p_glRenderbufferStorage(target, ifmt, w, h);
}
void glClear(uint32_t mask) { ensure_gles2(); p_glClear(mask); }
void glClearColor(float r, float g, float b, float a) { ensure_gles2(); p_glClearColor(r, g, b, a); }
void glBlendFunc(uint32_t s, uint32_t d) { ensure_gles2(); p_glBlendFunc(s, d); }
void glViewport(int32_t x, int32_t y, int32_t w, int32_t h) { ensure_gles2(); p_glViewport(x, y, w, h); }
void glScissor(int32_t x, int32_t y, int32_t w, int32_t h) { ensure_gles2(); p_glScissor(x, y, w, h); }
void glGetIntegerv(uint32_t pn, int32_t *p) {
    ensure_gles2();
    if (p && pn == 0x86A2) { *p = 1; return; } /* GL_NUM_COMPRESSED_TEXTURE_FORMATS */
    if (p && pn == 0x86A3) { *p = 0x8D64; return; } /* GL_COMPRESSED_TEXTURE_FORMATS: GL_ETC1_RGB8_OES */
    p_glGetIntegerv(pn, p);
}
const uint8_t *glGetString(uint32_t name) {
    switch (name) {
        case 0x1F00: return (const uint8_t *)"unapk";
        case 0x1F01: return (const uint8_t *)"unapk WebGL2 GLES1";
        case 0x1F02: return (const uint8_t *)"OpenGL ES-CM 1.1";
        case 0x1F03: return (const uint8_t *)"GL_OES_framebuffer_object GL_OES_vertex_buffer_object GL_OES_texture_npot GL_OES_compressed_ETC1_RGB8_texture";
        default:     return (const uint8_t *)"";
    }
}
void glReadPixels(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t f, uint32_t t, void *p) {
    ensure_gles2();
    p_glReadPixels(x, y, w, h, f, t, p);
}
void glPixelStorei(uint32_t pn, int32_t p) { ensure_gles2(); p_glPixelStorei(pn, p); }
void glColorMask(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { ensure_gles2(); p_glColorMask(r, g, b, a); }
void glDepthMask(uint8_t flag) { ensure_gles2(); p_glDepthMask(flag); }
void glDepthFunc(uint32_t fn) { ensure_gles2(); p_glDepthFunc(fn); }
void glFrontFace(uint32_t mode) { ensure_gles2(); if (p_glFrontFace) p_glFrontFace(mode); }
void glLineWidth(float w) { ensure_gles2(); if (p_glLineWidth) p_glLineWidth(w); }
void glFinish(void) { ensure_gles2(); if (p_glFinish) p_glFinish(); }
uint32_t glGetError(void) { return 0; }
