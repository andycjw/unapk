/* Generic Java/DEX native bridge for unapk (musl ARM64 JNI).
 * Bridges:
 *   1. android.opengl.GLES20 -> libGLESv2.so (vsock:5000 WebGL2 stream)
 *   2. unapk.NativeBridge PNG decode -> libpng (RGBA8888)
 *   3. unapk.NativeBridge SoundPool -> libvorbisfile + polyphonic PCM mixer -> vsock:5003
 *   4. unapk.NativeBridge Input/Control -> vsock:5002 (same wire protocol as unity_host/retro_host)
 */
#include <jni.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include <math.h>
#include <sys/socket.h>
#include <png.h>
#include <vorbis/vorbisfile.h>

/* ---- libGLESv2.so imports ---- */
extern void unapk_gles_emit_swap(void);
extern void glActiveTexture(uint32_t tex);
extern void glAttachShader(uint32_t prog, uint32_t sh);
extern void glBindAttribLocation(uint32_t prog, uint32_t idx, const char *name);
extern void glBindBuffer(uint32_t target, uint32_t buf);
extern void glBindFramebuffer(uint32_t target, uint32_t fb);
extern void glBindRenderbuffer(uint32_t target, uint32_t rb);
extern void glBindTexture(uint32_t target, uint32_t tex);
extern void glBlendColor(float r, float g, float b, float a);
extern void glBlendEquation(uint32_t mode);
extern void glBlendFunc(uint32_t sf, uint32_t df);
extern void glBlendFuncSeparate(uint32_t sr, uint32_t dr, uint32_t sa, uint32_t da);
extern void glBufferData(uint32_t target, intptr_t size, const void *data, uint32_t usage);
extern void glBufferSubData(uint32_t target, intptr_t offset, intptr_t size, const void *data);
extern uint32_t glCheckFramebufferStatus(uint32_t target);
extern void glClear(uint32_t mask);
extern void glClearColor(float r, float g, float b, float a);
extern void glClearDepthf(float d);
extern void glClearStencil(int32_t s);
extern void glColorMask(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
extern void glCompileShader(uint32_t sh);
extern uint32_t glCreateProgram(void);
extern uint32_t glCreateShader(uint32_t type);
extern void glCullFace(uint32_t mode);
extern void glDeleteBuffers(int32_t n, const uint32_t *bufs);
extern void glDeleteFramebuffers(int32_t n, const uint32_t *fbs);
extern void glDeleteProgram(uint32_t p);
extern void glDeleteRenderbuffers(int32_t n, const uint32_t *rbs);
extern void glDeleteShader(uint32_t sh);
extern void glDeleteTextures(int32_t n, const uint32_t *texs);
extern void glDepthFunc(uint32_t fn);
extern void glDepthMask(uint8_t flag);
extern void glDisable(uint32_t cap);
extern void glDisableVertexAttribArray(uint32_t idx);
extern void glDrawArrays(uint32_t mode, int32_t first, int32_t count);
extern void glDrawElements(uint32_t mode, int32_t count, uint32_t type, const void *indices);
extern void glEnable(uint32_t cap);
extern void glEnableVertexAttribArray(uint32_t idx);
extern void glFinish(void);
extern void glFlush(void);
extern void glFramebufferRenderbuffer(uint32_t target, uint32_t att, uint32_t rbt, uint32_t rb);
extern void glFramebufferTexture2D(uint32_t target, uint32_t att, uint32_t tt, uint32_t tex, int32_t lvl);
extern void glFrontFace(uint32_t mode);
extern void glGenBuffers(int32_t n, uint32_t *bufs);
extern void glGenFramebuffers(int32_t n, uint32_t *fbs);
extern void glGenRenderbuffers(int32_t n, uint32_t *rbs);
extern void glGenTextures(int32_t n, uint32_t *texs);
extern void glGenerateMipmap(uint32_t target);
extern void glGetActiveAttrib(uint32_t p, uint32_t idx, int32_t bs, int32_t *len, int32_t *sz, uint32_t *ty, char *nm);
extern void glGetActiveUniform(uint32_t p, uint32_t idx, int32_t bs, int32_t *len, int32_t *sz, uint32_t *ty, char *nm);
extern int32_t glGetAttribLocation(uint32_t p, const char *name);
extern uint32_t glGetError(void);
extern void glGetIntegerv(uint32_t pname, int32_t *params);
extern void glGetProgramInfoLog(uint32_t p, int32_t bs, int32_t *len, char *log);
extern void glGetProgramiv(uint32_t p, uint32_t pname, int32_t *params);
extern void glGetShaderInfoLog(uint32_t s, int32_t bs, int32_t *len, char *log);
extern void glGetShaderiv(uint32_t s, uint32_t pname, int32_t *params);
extern const uint8_t *glGetString(uint32_t name);
extern int32_t glGetUniformLocation(uint32_t p, const char *name);
extern void glLineWidth(float w);
extern void glLinkProgram(uint32_t p);
extern void glPixelStorei(uint32_t pname, int32_t param);
extern void glScissor(int32_t x, int32_t y, int32_t w, int32_t h);
extern void glShaderSource(uint32_t sh, int32_t cnt, const char **str, const int32_t *len);
extern void glTexImage2D(uint32_t target, int32_t lvl, int32_t ifmt, int32_t w, int32_t h, int32_t border, uint32_t fmt, uint32_t type, const void *pixels);
extern void glTexParameterf(uint32_t target, uint32_t pname, float param);
extern void glTexParameteri(uint32_t target, uint32_t pname, int32_t param);
extern void glTexSubImage2D(uint32_t target, int32_t lvl, int32_t xo, int32_t yo, int32_t w, int32_t h, uint32_t fmt, uint32_t type, const void *pixels);
extern void glUniform1f(int32_t loc, float v0);
extern void glUniform1i(int32_t loc, int32_t v0);
extern void glUniform2f(int32_t loc, float v0, float v1);
extern void glUniform3f(int32_t loc, float v0, float v1, float v2);
extern void glUniform4f(int32_t loc, float v0, float v1, float v2, float v3);
extern void glUniform4fv(int32_t loc, int32_t cnt, const float *v);
extern void glUniformMatrix4fv(int32_t loc, int32_t cnt, uint8_t transp, const float *v);
extern void glUseProgram(uint32_t p);
extern void glVertexAttribPointer(uint32_t idx, int32_t size, uint32_t type, uint8_t norm, int32_t stride, const void *ptr);
extern void glViewport(int32_t x, int32_t y, int32_t w, int32_t h);

/* ---- NIO Buffer extraction helper ---- */
static jclass g_cls_buf = NULL, g_cls_bb = NULL, g_cls_fb = NULL, g_cls_sb = NULL, g_cls_ib = NULL;
static jmethodID g_m_pos = NULL, g_m_hasArr = NULL, g_m_arr = NULL, g_m_arrOff = NULL;

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)reserved;
    JNIEnv *env = NULL;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) return JNI_ERR;
    jclass c;
    c = (*env)->FindClass(env, "java/nio/Buffer");      if (c) { g_cls_buf = (*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
    c = (*env)->FindClass(env, "java/nio/ByteBuffer");  if (c) { g_cls_bb  = (*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
    c = (*env)->FindClass(env, "java/nio/FloatBuffer"); if (c) { g_cls_fb  = (*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
    c = (*env)->FindClass(env, "java/nio/ShortBuffer"); if (c) { g_cls_sb  = (*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
    c = (*env)->FindClass(env, "java/nio/IntBuffer");   if (c) { g_cls_ib  = (*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
    if (g_cls_buf) {
        g_m_pos    = (*env)->GetMethodID(env, g_cls_buf, "position", "()I");
        g_m_hasArr = (*env)->GetMethodID(env, g_cls_buf, "hasArray", "()Z");
        g_m_arr    = (*env)->GetMethodID(env, g_cls_buf, "array", "()Ljava/lang/Object;");
        g_m_arrOff = (*env)->GetMethodID(env, g_cls_buf, "arrayOffset", "()I");
    }
    return JNI_VERSION_1_6;
}

typedef struct {
    const void *ptr;
    jarray arr;
    void *arr_elems;
    int kind; /* 1=byte, 2=short, 3=int, 4=float */
} BufLock;

static int lock_nio_buffer(JNIEnv *env, jobject buf, BufLock *out) {
    memset(out, 0, sizeof(*out));
    if (!buf || !g_cls_buf) return 1;
    int esz = 1, kind = 1;
    if ((*env)->IsInstanceOf(env, buf, g_cls_fb))      { esz = 4; kind = 4; }
    else if ((*env)->IsInstanceOf(env, buf, g_cls_ib)) { esz = 4; kind = 3; }
    else if ((*env)->IsInstanceOf(env, buf, g_cls_sb)) { esz = 2; kind = 2; }
    else if ((*env)->IsInstanceOf(env, buf, g_cls_bb)) { esz = 1; kind = 1; }

    jint pos = (*env)->CallIntMethod(env, buf, g_m_pos);
    void *dir = (*env)->GetDirectBufferAddress(env, buf);
    if (dir) {
        out->ptr = (const uint8_t *)dir + (size_t)pos * (size_t)esz;
        return 1;
    }
    if ((*env)->CallBooleanMethod(env, buf, g_m_hasArr)) {
        jarray arr = (jarray)(*env)->CallObjectMethod(env, buf, g_m_arr);
        jint aoff = (*env)->CallIntMethod(env, buf, g_m_arrOff);
        void *elems = NULL;
        if (kind == 1)      elems = (*env)->GetByteArrayElements(env, (jbyteArray)arr, NULL);
        else if (kind == 2) elems = (*env)->GetShortArrayElements(env, (jshortArray)arr, NULL);
        else if (kind == 3) elems = (*env)->GetIntArrayElements(env, (jintArray)arr, NULL);
        else if (kind == 4) elems = (*env)->GetFloatArrayElements(env, (jfloatArray)arr, NULL);
        if (elems) {
            out->arr = arr;
            out->arr_elems = elems;
            out->kind = kind;
            out->ptr = (const uint8_t *)elems + (size_t)(aoff + pos) * (size_t)esz;
            return 1;
        }
        if (arr) (*env)->DeleteLocalRef(env, arr);
    }
    return 0;
}

static void unlock_nio_buffer(JNIEnv *env, BufLock *b) {
    if (b->arr && b->arr_elems) {
        if (b->kind == 1)      (*env)->ReleaseByteArrayElements(env, (jbyteArray)b->arr, (jbyte *)b->arr_elems, JNI_ABORT);
        else if (b->kind == 2) (*env)->ReleaseShortArrayElements(env, (jshortArray)b->arr, (jshort *)b->arr_elems, JNI_ABORT);
        else if (b->kind == 3) (*env)->ReleaseIntArrayElements(env, (jintArray)b->arr, (jint *)b->arr_elems, JNI_ABORT);
        else if (b->kind == 4) (*env)->ReleaseFloatArrayElements(env, (jfloatArray)b->arr, (jfloat *)b->arr_elems, JNI_ABORT);
        (*env)->DeleteLocalRef(env, b->arr);
        b->arr = NULL;
        b->arr_elems = NULL;
    }
}

/* ======================== android.opengl.GLES20 JNI ======================== */
#define GL_FN(ret, name) JNIEXPORT ret JNICALL Java_android_opengl_GLES20_##name

GL_FN(void, glActiveTexture)(JNIEnv *e, jclass c, jint t) { (void)e;(void)c; glActiveTexture((uint32_t)t); }
GL_FN(void, glAttachShader)(JNIEnv *e, jclass c, jint p, jint s) { (void)e;(void)c; glAttachShader((uint32_t)p, (uint32_t)s); }
GL_FN(void, glBindAttribLocation)(JNIEnv *e, jclass c, jint p, jint idx, jstring nm) {
    (void)c;
    const char *s = nm ? (*e)->GetStringUTFChars(e, nm, NULL) : "";
    glBindAttribLocation((uint32_t)p, (uint32_t)idx, s);
    if (nm && s) (*e)->ReleaseStringUTFChars(e, nm, s);
}
GL_FN(void, glBindBuffer)(JNIEnv *e, jclass c, jint t, jint b) { (void)e;(void)c; glBindBuffer((uint32_t)t, (uint32_t)b); }
GL_FN(void, glBindFramebuffer)(JNIEnv *e, jclass c, jint t, jint f) { (void)e;(void)c; glBindFramebuffer((uint32_t)t, (uint32_t)f); }
GL_FN(void, glBindRenderbuffer)(JNIEnv *e, jclass c, jint t, jint r) { (void)e;(void)c; glBindRenderbuffer((uint32_t)t, (uint32_t)r); }
GL_FN(void, glBindTexture)(JNIEnv *e, jclass c, jint t, jint x) { (void)e;(void)c; glBindTexture((uint32_t)t, (uint32_t)x); }
GL_FN(void, glBlendColor)(JNIEnv *e, jclass c, jfloat r, jfloat g, jfloat b, jfloat a) { (void)e;(void)c; glBlendColor(r,g,b,a); }
GL_FN(void, glBlendEquation)(JNIEnv *e, jclass c, jint m) { (void)e;(void)c; glBlendEquation((uint32_t)m); }
GL_FN(void, glBlendFunc)(JNIEnv *e, jclass c, jint s, jint d) { (void)e;(void)c; glBlendFunc((uint32_t)s, (uint32_t)d); }
GL_FN(void, glBlendFuncSeparate)(JNIEnv *e, jclass c, jint sr, jint dr, jint sa, jint da) { (void)e;(void)c; glBlendFuncSeparate(sr,dr,sa,da); }
GL_FN(void, glBufferData)(JNIEnv *e, jclass c, jint t, jint sz, jobject data, jint usage) {
    (void)c;
    BufLock bl;
    lock_nio_buffer(e, data, &bl);
    glBufferData((uint32_t)t, (intptr_t)sz, bl.ptr, (uint32_t)usage);
    unlock_nio_buffer(e, &bl);
}
GL_FN(void, glBufferSubData)(JNIEnv *e, jclass c, jint t, jint off, jint sz, jobject data) {
    (void)c;
    BufLock bl;
    lock_nio_buffer(e, data, &bl);
    glBufferSubData((uint32_t)t, (intptr_t)off, (intptr_t)sz, bl.ptr);
    unlock_nio_buffer(e, &bl);
}
GL_FN(jint, glCheckFramebufferStatus)(JNIEnv *e, jclass c, jint t) { (void)e;(void)c; return (jint)glCheckFramebufferStatus((uint32_t)t); }
GL_FN(void, glClear)(JNIEnv *e, jclass c, jint m) { (void)e;(void)c; glClear((uint32_t)m); }
GL_FN(void, glClearColor)(JNIEnv *e, jclass c, jfloat r, jfloat g, jfloat b, jfloat a) { (void)e;(void)c; glClearColor(r,g,b,a); }
GL_FN(void, glClearDepthf)(JNIEnv *e, jclass c, jfloat d) { (void)e;(void)c; glClearDepthf(d); }
GL_FN(void, glClearStencil)(JNIEnv *e, jclass c, jint s) { (void)e;(void)c; glClearStencil(s); }
GL_FN(void, glColorMask)(JNIEnv *e, jclass c, jboolean r, jboolean g, jboolean b, jboolean a) { (void)e;(void)c; glColorMask(r?1:0,g?1:0,b?1:0,a?1:0); }
GL_FN(void, glCompileShader)(JNIEnv *e, jclass c, jint s) { (void)e;(void)c; glCompileShader((uint32_t)s); }
GL_FN(jint, glCreateProgram)(JNIEnv *e, jclass c) { (void)e;(void)c; return (jint)glCreateProgram(); }
GL_FN(jint, glCreateShader)(JNIEnv *e, jclass c, jint t) { (void)e;(void)c; return (jint)glCreateShader((uint32_t)t); }
GL_FN(void, glCullFace)(JNIEnv *e, jclass c, jint m) { (void)e;(void)c; glCullFace((uint32_t)m); }

static void gl_del_ids(JNIEnv *e, jint n, jintArray arr, jint off, void (*fn)(int32_t, const uint32_t *)) {
    if (!arr || n <= 0) return;
    jint *el = (*e)->GetIntArrayElements(e, arr, NULL);
    if (!el) return;
    fn(n, (const uint32_t *)(el + off));
    (*e)->ReleaseIntArrayElements(e, arr, el, JNI_ABORT);
}
static void gl_gen_ids(JNIEnv *e, jint n, jintArray arr, jint off, void (*fn)(int32_t, uint32_t *)) {
    if (!arr || n <= 0) return;
    jint *el = (*e)->GetIntArrayElements(e, arr, NULL);
    if (!el) return;
    fn(n, (uint32_t *)(el + off));
    (*e)->ReleaseIntArrayElements(e, arr, el, 0);
}

GL_FN(void, glDeleteBuffers)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_del_ids(e,n,a,o,glDeleteBuffers); }
GL_FN(void, glDeleteFramebuffers)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_del_ids(e,n,a,o,glDeleteFramebuffers); }
GL_FN(void, glDeleteProgram)(JNIEnv *e, jclass c, jint p) { (void)e;(void)c; glDeleteProgram((uint32_t)p); }
GL_FN(void, glDeleteRenderbuffers)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_del_ids(e,n,a,o,glDeleteRenderbuffers); }
GL_FN(void, glDeleteShader)(JNIEnv *e, jclass c, jint s) { (void)e;(void)c; glDeleteShader((uint32_t)s); }
GL_FN(void, glDeleteTextures)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_del_ids(e,n,a,o,glDeleteTextures); }
GL_FN(void, glDepthFunc)(JNIEnv *e, jclass c, jint f) { (void)e;(void)c; glDepthFunc((uint32_t)f); }
GL_FN(void, glDepthMask)(JNIEnv *e, jclass c, jboolean f) { (void)e;(void)c; glDepthMask(f?1:0); }
GL_FN(void, glDisable)(JNIEnv *e, jclass c, jint cap) { (void)e;(void)c; glDisable((uint32_t)cap); }
GL_FN(void, glDisableVertexAttribArray)(JNIEnv *e, jclass c, jint i) { (void)e;(void)c; glDisableVertexAttribArray((uint32_t)i); }
GL_FN(void, glDrawArrays)(JNIEnv *e, jclass c, jint m, jint f, jint cnt) { (void)e;(void)c; glDrawArrays((uint32_t)m, f, cnt); }
GL_FN(void, glDrawElements__IIII)(JNIEnv *e, jclass c, jint m, jint cnt, jint ty, jint off) {
    (void)e;(void)c; glDrawElements((uint32_t)m, cnt, (uint32_t)ty, (const void *)(uintptr_t)(uint32_t)off);
}
GL_FN(void, glDrawElements__IIILjava_nio_Buffer_2)(JNIEnv *e, jclass c, jint m, jint cnt, jint ty, jobject buf) {
    (void)c;
    BufLock bl; lock_nio_buffer(e, buf, &bl);
    glDrawElements((uint32_t)m, cnt, (uint32_t)ty, bl.ptr);
    unlock_nio_buffer(e, &bl);
}
GL_FN(void, glEnable)(JNIEnv *e, jclass c, jint cap) { (void)e;(void)c; glEnable((uint32_t)cap); }
GL_FN(void, glEnableVertexAttribArray)(JNIEnv *e, jclass c, jint i) { (void)e;(void)c; glEnableVertexAttribArray((uint32_t)i); }
GL_FN(void, glFinish)(JNIEnv *e, jclass c) { (void)e;(void)c; glFinish(); }
GL_FN(void, glFlush)(JNIEnv *e, jclass c) { (void)e;(void)c; glFlush(); }
GL_FN(void, glFramebufferRenderbuffer)(JNIEnv *e, jclass c, jint t, jint a, jint rt, jint r) { (void)e;(void)c; glFramebufferRenderbuffer(t,a,rt,r); }
GL_FN(void, glFramebufferTexture2D)(JNIEnv *e, jclass c, jint t, jint a, jint tt, jint tx, jint l) { (void)e;(void)c; glFramebufferTexture2D(t,a,tt,tx,l); }
GL_FN(void, glFrontFace)(JNIEnv *e, jclass c, jint m) { (void)e;(void)c; glFrontFace((uint32_t)m); }
GL_FN(void, glGenBuffers)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_gen_ids(e,n,a,o,glGenBuffers); }
GL_FN(void, glGenFramebuffers)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_gen_ids(e,n,a,o,glGenFramebuffers); }
GL_FN(void, glGenRenderbuffers)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_gen_ids(e,n,a,o,glGenRenderbuffers); }
GL_FN(void, glGenTextures)(JNIEnv *e, jclass c, jint n, jintArray a, jint o) { (void)c; gl_gen_ids(e,n,a,o,glGenTextures); }
GL_FN(void, glGenerateMipmap)(JNIEnv *e, jclass c, jint t) { (void)e;(void)c; glGenerateMipmap((uint32_t)t); }

GL_FN(void, glGetActiveAttrib)(
    JNIEnv *e, jclass c, jint prog, jint idx, jint bufsize,
    jintArray lenArr, jint lenOff, jintArray szArr, jint szOff,
    jintArray tyArr, jint tyOff, jbyteArray nmArr, jint nmOff) {
    (void)c;
    int32_t l = 0, s = 0; uint32_t t = 0;
    char tmp[256];
    int32_t bs = bufsize > (int32_t)sizeof(tmp) ? (int32_t)sizeof(tmp) : bufsize;
    if (bs < 1) bs = 1;
    tmp[0] = 0;
    glGetActiveAttrib((uint32_t)prog, (uint32_t)idx, bs, &l, &s, &t, tmp);
    if (lenArr) (*e)->SetIntArrayRegion(e, lenArr, lenOff, 1, &l);
    if (szArr)  (*e)->SetIntArrayRegion(e, szArr, szOff, 1, &s);
    if (tyArr)  { jint ti = (jint)t; (*e)->SetIntArrayRegion(e, tyArr, tyOff, 1, &ti); }
    if (nmArr && bs > 0) {
        jsize alen = (*e)->GetArrayLength(e, nmArr) - nmOff;
        int copy = l + 1;
        if (copy > bs) copy = bs;
        if (copy > alen) copy = alen;
        if (copy > 0) (*e)->SetByteArrayRegion(e, nmArr, nmOff, copy, (const jbyte *)tmp);
    }
}

GL_FN(void, glGetActiveUniform)(
    JNIEnv *e, jclass c, jint prog, jint idx, jint bufsize,
    jintArray lenArr, jint lenOff, jintArray szArr, jint szOff,
    jintArray tyArr, jint tyOff, jbyteArray nmArr, jint nmOff) {
    (void)c;
    int32_t l = 0, s = 0; uint32_t t = 0;
    char tmp[256];
    int32_t bs = bufsize > (int32_t)sizeof(tmp) ? (int32_t)sizeof(tmp) : bufsize;
    if (bs < 1) bs = 1;
    tmp[0] = 0;
    glGetActiveUniform((uint32_t)prog, (uint32_t)idx, bs, &l, &s, &t, tmp);
    if (lenArr) (*e)->SetIntArrayRegion(e, lenArr, lenOff, 1, &l);
    if (szArr)  (*e)->SetIntArrayRegion(e, szArr, szOff, 1, &s);
    if (tyArr)  { jint ti = (jint)t; (*e)->SetIntArrayRegion(e, tyArr, tyOff, 1, &ti); }
    if (nmArr && bs > 0) {
        jsize alen = (*e)->GetArrayLength(e, nmArr) - nmOff;
        int copy = l + 1;
        if (copy > bs) copy = bs;
        if (copy > alen) copy = alen;
        if (copy > 0) (*e)->SetByteArrayRegion(e, nmArr, nmOff, copy, (const jbyte *)tmp);
    }
}

GL_FN(jint, glGetAttribLocation)(JNIEnv *e, jclass c, jint p, jstring nm) {
    (void)c;
    const char *s = nm ? (*e)->GetStringUTFChars(e, nm, NULL) : "";
    int32_t r = glGetAttribLocation((uint32_t)p, s);
    if (nm && s) (*e)->ReleaseStringUTFChars(e, nm, s);
    return (jint)r;
}
GL_FN(jint, glGetError)(JNIEnv *e, jclass c) { (void)e;(void)c; return (jint)glGetError(); }
GL_FN(void, glGetIntegerv)(JNIEnv *e, jclass c, jint pn, jintArray arr, jint off) {
    (void)c;
    if (!arr) return;
    int32_t tmp[4] = {0, 0, 0, 0};
    glGetIntegerv((uint32_t)pn, tmp);
    jsize rem = (*e)->GetArrayLength(e, arr) - off;
    int cnt = (pn == 0x0BA2 || pn == 0x0C10) ? 4 : (pn == 0x0D3A ? 2 : 1);
    if (cnt > rem) cnt = rem;
    if (cnt > 0) (*e)->SetIntArrayRegion(e, arr, off, cnt, tmp);
}
GL_FN(jstring, glGetProgramInfoLog)(JNIEnv *e, jclass c, jint p) {
    (void)c; char buf[512]; int32_t l = 0; buf[0] = 0;
    glGetProgramInfoLog((uint32_t)p, sizeof(buf), &l, buf);
    return (*e)->NewStringUTF(e, buf);
}
GL_FN(void, glGetProgramiv)(JNIEnv *e, jclass c, jint p, jint pn, jintArray arr, jint off) {
    (void)c;
    if (!arr) return;
    int32_t v = 0;
    glGetProgramiv((uint32_t)p, (uint32_t)pn, &v);
    (*e)->SetIntArrayRegion(e, arr, off, 1, &v);
}
GL_FN(jstring, glGetShaderInfoLog)(JNIEnv *e, jclass c, jint s) {
    (void)c; char buf[512]; int32_t l = 0; buf[0] = 0;
    glGetShaderInfoLog((uint32_t)s, sizeof(buf), &l, buf);
    return (*e)->NewStringUTF(e, buf);
}
GL_FN(void, glGetShaderiv)(JNIEnv *e, jclass c, jint s, jint pn, jintArray arr, jint off) {
    (void)c;
    if (!arr) return;
    int32_t v = 0;
    glGetShaderiv((uint32_t)s, (uint32_t)pn, &v);
    (*e)->SetIntArrayRegion(e, arr, off, 1, &v);
}
GL_FN(jstring, glGetString)(JNIEnv *e, jclass c, jint name) {
    (void)c;
    const char *s = (const char *)glGetString((uint32_t)name);
    return (*e)->NewStringUTF(e, s ? s : "");
}
GL_FN(jint, glGetUniformLocation)(JNIEnv *e, jclass c, jint p, jstring nm) {
    (void)c;
    const char *s = nm ? (*e)->GetStringUTFChars(e, nm, NULL) : "";
    int32_t r = glGetUniformLocation((uint32_t)p, s);
    if (nm && s) (*e)->ReleaseStringUTFChars(e, nm, s);
    return (jint)r;
}
GL_FN(void, glLineWidth)(JNIEnv *e, jclass c, jfloat w) { (void)e;(void)c; glLineWidth(w); }
GL_FN(void, glLinkProgram)(JNIEnv *e, jclass c, jint p) { (void)e;(void)c; glLinkProgram((uint32_t)p); }
GL_FN(void, glPixelStorei)(JNIEnv *e, jclass c, jint pn, jint p) { (void)e;(void)c; glPixelStorei((uint32_t)pn, p); }
GL_FN(void, glScissor)(JNIEnv *e, jclass c, jint x, jint y, jint w, jint h) { (void)e;(void)c; glScissor(x,y,w,h); }
GL_FN(void, glShaderSource)(JNIEnv *e, jclass c, jint sh, jstring src) {
    (void)c;
    const char *s = src ? (*e)->GetStringUTFChars(e, src, NULL) : "";
    int32_t len = (int32_t)strlen(s);
    glShaderSource((uint32_t)sh, 1, &s, &len);
    if (src && s) (*e)->ReleaseStringUTFChars(e, src, s);
}
GL_FN(void, glTexImage2D)(JNIEnv *e, jclass c, jint t, jint lvl, jint ifmt, jint w, jint h, jint b, jint fmt, jint ty, jobject px) {
    (void)c;
    BufLock bl; lock_nio_buffer(e, px, &bl);
    glTexImage2D((uint32_t)t, lvl, ifmt, w, h, b, (uint32_t)fmt, (uint32_t)ty, bl.ptr);
    unlock_nio_buffer(e, &bl);
}
GL_FN(void, glTexParameterf)(JNIEnv *e, jclass c, jint t, jint pn, jfloat p) { (void)e;(void)c; glTexParameterf((uint32_t)t, (uint32_t)pn, p); }
GL_FN(void, glTexParameteri)(JNIEnv *e, jclass c, jint t, jint pn, jint p) { (void)e;(void)c; glTexParameteri((uint32_t)t, (uint32_t)pn, p); }
GL_FN(void, glTexSubImage2D)(JNIEnv *e, jclass c, jint t, jint lvl, jint xo, jint yo, jint w, jint h, jint fmt, jint ty, jobject px) {
    (void)c;
    BufLock bl; lock_nio_buffer(e, px, &bl);
    glTexSubImage2D((uint32_t)t, lvl, xo, yo, w, h, (uint32_t)fmt, (uint32_t)ty, bl.ptr);
    unlock_nio_buffer(e, &bl);
}
GL_FN(void, glUniform1f)(JNIEnv *e, jclass c, jint l, jfloat v) { (void)e;(void)c; glUniform1f(l, v); }
GL_FN(void, glUniform1i)(JNIEnv *e, jclass c, jint l, jint v) { (void)e;(void)c; glUniform1i(l, v); }
GL_FN(void, glUniform2f)(JNIEnv *e, jclass c, jint l, jfloat a, jfloat b) { (void)e;(void)c; glUniform2f(l,a,b); }
GL_FN(void, glUniform3f)(JNIEnv *e, jclass c, jint l, jfloat a, jfloat b, jfloat d) { (void)e;(void)c; glUniform3f(l,a,b,d); }
GL_FN(void, glUniform4f)(JNIEnv *e, jclass c, jint l, jfloat a, jfloat b, jfloat d, jfloat f) { (void)e;(void)c; glUniform4f(l,a,b,d,f); }
GL_FN(void, glUniform4fv)(JNIEnv *e, jclass c, jint l, jint cnt, jfloatArray arr, jint off) {
    (void)c;
    if (!arr) return;
    jfloat *el = (*e)->GetFloatArrayElements(e, arr, NULL);
    if (!el) return;
    glUniform4fv(l, cnt, el + off);
    (*e)->ReleaseFloatArrayElements(e, arr, el, JNI_ABORT);
}
GL_FN(void, glUniformMatrix4fv)(JNIEnv *e, jclass c, jint l, jint cnt, jboolean tr, jfloatArray arr, jint off) {
    (void)c;
    if (!arr) return;
    jfloat *el = (*e)->GetFloatArrayElements(e, arr, NULL);
    if (!el) return;
    glUniformMatrix4fv(l, cnt, tr ? 1 : 0, el + off);
    (*e)->ReleaseFloatArrayElements(e, arr, el, JNI_ABORT);
}
GL_FN(void, glUseProgram)(JNIEnv *e, jclass c, jint p) { (void)e;(void)c; glUseProgram((uint32_t)p); }
GL_FN(void, glVertexAttribPointer__IIIZII)(JNIEnv *e, jclass c, jint i, jint s, jint t, jboolean n, jint st, jint off) {
    (void)e;(void)c;
    glVertexAttribPointer((uint32_t)i, s, (uint32_t)t, n ? 1 : 0, st, (const void *)(uintptr_t)(uint32_t)off);
}
GL_FN(void, glVertexAttribPointer__IIIZILjava_nio_Buffer_2)(JNIEnv *e, jclass c, jint i, jint s, jint t, jboolean n, jint st, jobject buf) {
    (void)c;
    BufLock bl; lock_nio_buffer(e, buf, &bl);
    glVertexAttribPointer((uint32_t)i, s, (uint32_t)t, n ? 1 : 0, st, bl.ptr);
    unlock_nio_buffer(e, &bl);
}
GL_FN(void, glViewport)(JNIEnv *e, jclass c, jint x, jint y, jint w, jint h) { (void)e;(void)c; glViewport(x,y,w,h); }

/* ======================== GLUtils fast raw upload ======================== */
JNIEXPORT void JNICALL
Java_unapk_NativeBridge_glTexSubImage2DBytes(JNIEnv *e, jclass c,
    jint target, jint level, jint xo, jint yo, jint w, jint h,
    jint fmt, jint type, jbyteArray rgba) {
    (void)c;
    if (!rgba) return;
    jbyte *el = (*e)->GetByteArrayElements(e, rgba, NULL);
    if (!el) return;
    glTexSubImage2D((uint32_t)target, level, xo, yo, w, h, (uint32_t)fmt, (uint32_t)type, el);
    (*e)->ReleaseByteArrayElements(e, rgba, el, JNI_ABORT);
}

JNIEXPORT void JNICALL
Java_unapk_NativeBridge_swapBuffers(JNIEnv *e, jclass c) {
    (void)e;(void)c;
    unapk_gles_emit_swap();
}

/* ======================== PNG Decoding (libpng) ======================== */
typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
} MemReader;

static void png_mem_read(png_structp png_ptr, png_bytep out, png_size_t cnt) {
    MemReader *mr = (MemReader *)png_get_io_ptr(png_ptr);
    if (mr->pos + cnt > mr->len) {
        png_error(png_ptr, "EOF");
        return;
    }
    memcpy(out, mr->data + mr->pos, cnt);
    mr->pos += cnt;
}

JNIEXPORT jbyteArray JNICALL
Java_unapk_NativeBridge_decodePng(JNIEnv *e, jclass c, jbyteArray pngBytes, jintArray outWH, jboolean boundsOnly) {
    (void)c;
    if (!pngBytes) return NULL;
    jsize len = (*e)->GetArrayLength(e, pngBytes);
    jbyte *raw = (*e)->GetByteArrayElements(e, pngBytes, NULL);
    if (!raw) return NULL;

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    uint8_t *volatile pixels = NULL;
    png_bytep *volatile rows = NULL;
    jbyteArray res = NULL;

    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (rows) free((void *)rows);
        if (pixels) free((void *)pixels);
        if (png) png_destroy_read_struct(&png, info ? &info : NULL, NULL);
        (*e)->ReleaseByteArrayElements(e, pngBytes, raw, JNI_ABORT);
        return NULL;
    }

    MemReader mr = { (const uint8_t *)raw, (size_t)len, 0 };
    png_set_read_fn(png, &mr, png_mem_read);
    png_read_info(png, info);

    png_uint_32 w = png_get_image_width(png, info);
    png_uint_32 h = png_get_image_height(png, info);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) {
        png_destroy_read_struct(&png, &info, NULL);
        (*e)->ReleaseByteArrayElements(e, pngBytes, raw, JNI_ABORT);
        return NULL;
    }
    if (outWH) {
        jint wh[2] = { (jint)w, (jint)h };
        (*e)->SetIntArrayRegion(e, outWH, 0, 2, wh);
    }
    if (!boundsOnly) {
        int ct = png_get_color_type(png, info);
        int bd = png_get_bit_depth(png, info);
        if (bd == 16) png_set_strip_16(png);
        if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
        if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
        if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
        if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA)
            png_set_gray_to_rgb(png);
        png_read_update_info(png, info);

        size_t stride = (size_t)w * 4;
        pixels = (uint8_t *)malloc(stride * h);
        rows = (png_bytep *)malloc(sizeof(png_bytep) * h);
        if (pixels && rows) {
            for (png_uint_32 y = 0; y < h; y++) rows[y] = (png_bytep)(pixels + y * stride);
            png_read_image(png, (png_bytepp)rows);
            res = (*e)->NewByteArray(e, (jsize)(stride * h));
            if (res) (*e)->SetByteArrayRegion(e, res, 0, (jsize)(stride * h), (const jbyte *)pixels);
        }
    }

    if (rows) free((void *)rows);
    if (pixels) free((void *)pixels);
    png_destroy_read_struct(&png, &info, NULL);
    (*e)->ReleaseByteArrayElements(e, pngBytes, raw, JNI_ABORT);
    return res;
}

/* ======================== vsock:5002 Live Input & Control ======================== */
#define AF_VSOCK_U 40
#define VMADDR_CID_HOST_U 2
#define INPUT_VSOCK_PORT 5002
#define AUDIO_VSOCK_PORT 5003

struct sockaddr_vm_u {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

typedef struct {
    int32_t kind;
    float x, y;
    int32_t pid;
} InEvt;

#define IN_CAP 256
static InEvt g_in_q[IN_CAP];
static int g_in_head = 0, g_in_tail = 0;
static pthread_mutex_t g_in_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_tx_mtx = PTHREAD_MUTEX_INITIALIZER;
static int g_in_fd = -1;
static volatile int g_in_started = 0;

static int read_exact(int fd, void *buf, size_t n) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, p + got, n - got);
        if (r <= 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int write_exact(int fd, const void *buf, size_t n) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < n) {
        ssize_t w = write(fd, p + sent, n - sent);
        if (w <= 0) return -1;
        sent += (size_t)w;
    }
    return 0;
}

static void *input_thread_fn(void *arg) {
    int fd = (int)(intptr_t)arg;
    for (;;) {
        uint8_t hdr[11];
        if (read_exact(fd, hdr, sizeof(hdr)) != 0) break;
        InEvt ev;
        ev.kind = (int32_t)hdr[0];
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
        pthread_mutex_lock(&g_in_mtx);
        int next = (g_in_tail + 1) % IN_CAP;
        if (next != g_in_head) { g_in_q[g_in_tail] = ev; g_in_tail = next; }
        pthread_mutex_unlock(&g_in_mtx);
    }
    pthread_mutex_lock(&g_tx_mtx);
    g_in_fd = -1;
    close(fd);
    pthread_mutex_unlock(&g_tx_mtx);
    return NULL;
}

JNIEXPORT void JNICALL
Java_unapk_NativeBridge_startInput(JNIEnv *e, jclass c) {
    (void)e;(void)c;
    if (g_in_started) return;
    g_in_started = 1;
    int fd = socket(AF_VSOCK_U, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_vm_u svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK_U;
    svm.svm_cid = VMADDR_CID_HOST_U;
    svm.svm_port = INPUT_VSOCK_PORT;
    if (connect(fd, (struct sockaddr *)&svm, sizeof(svm)) != 0) {
        close(fd);
        return;
    }
    pthread_mutex_lock(&g_tx_mtx);
    g_in_fd = fd;
    pthread_mutex_unlock(&g_tx_mtx);
    fprintf(stderr, "[dex-input] connected vsock:5002\n");
    pthread_t tid;
    pthread_create(&tid, NULL, input_thread_fn, (void *)(intptr_t)fd);
    pthread_detach(tid);
}

JNIEXPORT jboolean JNICALL
Java_unapk_NativeBridge_pollInput(JNIEnv *e, jclass c, jintArray outInt, jfloatArray outFloat) {
    (void)c;
    InEvt ev;
    int has = 0;
    pthread_mutex_lock(&g_in_mtx);
    if (g_in_head != g_in_tail) {
        ev = g_in_q[g_in_head];
        g_in_head = (g_in_head + 1) % IN_CAP;
        has = 1;
    }
    pthread_mutex_unlock(&g_in_mtx);
    if (!has) return JNI_FALSE;
    if (outInt) {
        jint iv[2] = { ev.kind, ev.pid };
        (*e)->SetIntArrayRegion(e, outInt, 0, 2, iv);
    }
    if (outFloat) {
        jfloat fv[2] = { ev.x, ev.y };
        (*e)->SetFloatArrayRegion(e, outFloat, 0, 2, fv);
    }
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_unapk_NativeBridge_sendJson(JNIEnv *e, jclass c, jstring msg) {
    (void)c;
    if (!msg || g_in_fd < 0) return;
    const char *s = (*e)->GetStringUTFChars(e, msg, NULL);
    if (!s) return;
    size_t len = strlen(s);
    if (len > 0 && len < 4000) {
        uint8_t pkt[4096];
        memcpy(pkt, s, len);
        pkt[len] = '\n';
        pthread_mutex_lock(&g_tx_mtx);
        if (g_in_fd >= 0) write_exact(g_in_fd, pkt, len + 1);
        pthread_mutex_unlock(&g_tx_mtx);
    }
    (*e)->ReleaseStringUTFChars(e, msg, s);
}

/* ======================== SoundPool OGG + Polyphonic Mixer (vsock:5003) ======================== */
#define MIX_RATE 44100
#define MIX_CHUNK_FRAMES 1024 /* ~23.2 ms per chunk */
#define MAX_SOUNDS 64
#define MAX_VOICES 16

typedef struct {
    int in_use;
    int16_t *pcm; /* interleaved stereo 44100 Hz */
    int frames;
} SoundClip;

typedef struct {
    int active;
    int stream_id;
    int sound_id;
    double pos;
    double rate;
    float vol_l, vol_r;
    int loop; /* 0 = once, -1 = forever, >0 = repeat count */
} Voice;

static SoundClip g_sounds[MAX_SOUNDS];
static Voice g_voices[MAX_VOICES];
static int g_next_stream = 1;
static pthread_mutex_t g_snd_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_snd_cond = PTHREAD_COND_INITIALIZER;
static int g_mixer_started = 0;

static size_t ogg_mem_read(void *ptr, size_t size, size_t nmemb, void *ds) {
    MemReader *mr = (MemReader *)ds;
    size_t req = size * nmemb;
    size_t avail = (mr->pos < mr->len) ? (mr->len - mr->pos) : 0;
    if (req > avail) req = avail;
    if (req > 0) { memcpy(ptr, mr->data + mr->pos, req); mr->pos += req; }
    return size ? (req / size) : 0;
}
static int ogg_mem_seek(void *ds, ogg_int64_t off, int whence) {
    MemReader *mr = (MemReader *)ds;
    int64_t np = (int64_t)mr->pos;
    if (whence == SEEK_SET) np = off;
    else if (whence == SEEK_CUR) np += off;
    else if (whence == SEEK_END) np = (int64_t)mr->len + off;
    if (np < 0 || (size_t)np > mr->len) return -1;
    mr->pos = (size_t)np;
    return 0;
}
static long ogg_mem_tell(void *ds) { return (long)((MemReader *)ds)->pos; }

static void *mixer_thread_fn(void *arg) {
    (void)arg;
    const char *en = getenv("UNAPK_AUDIO_VSOCK");
    if (!en || en[0] != '1') return NULL;
    int fd = socket(AF_VSOCK_U, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    struct sockaddr_vm_u svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK_U;
    svm.svm_cid = VMADDR_CID_HOST_U;
    svm.svm_port = AUDIO_VSOCK_PORT;
    if (connect(fd, (struct sockaddr *)&svm, sizeof(svm)) != 0) {
        close(fd);
        return NULL;
    }
    fprintf(stderr, "[dex-audio] connected vsock:5003 (%dHz stereo)\n", MIX_RATE);

    uint8_t pkt[12 + MIX_CHUNK_FRAMES * 4];
    int16_t *out_pcm = (int16_t *)(pkt + 12);
    uint32_t rate32 = MIX_RATE;
    uint16_t ch16 = 2, bits16 = 16;
    uint32_t pay32 = MIX_CHUNK_FRAMES * 4;
    memcpy(pkt + 0, &rate32, 4);
    memcpy(pkt + 4, &ch16, 2);
    memcpy(pkt + 6, &bits16, 2);
    memcpy(pkt + 8, &pay32, 4);

    const uint64_t chunk_ns = (1000000000ULL * MIX_CHUNK_FRAMES) / MIX_RATE;
    uint64_t next_ns = 0;

    for (;;) {
        pthread_mutex_lock(&g_snd_mtx);
        int any = 0;
        for (int i = 0; i < MAX_VOICES; i++) if (g_voices[i].active) { any = 1; break; }
        while (!any) {
            next_ns = 0;
            pthread_cond_wait(&g_snd_cond, &g_snd_mtx);
            for (int i = 0; i < MAX_VOICES; i++) if (g_voices[i].active) { any = 1; break; }
        }
        int32_t acc[MIX_CHUNK_FRAMES * 2];
        memset(acc, 0, sizeof(acc));
        for (int v = 0; v < MAX_VOICES; v++) {
            Voice *vc = &g_voices[v];
            if (!vc->active) continue;
            if (vc->sound_id <= 0 || vc->sound_id >= MAX_SOUNDS || !g_sounds[vc->sound_id].in_use || g_sounds[vc->sound_id].frames <= 0) {
                vc->active = 0;
                continue;
            }
            SoundClip *sc = &g_sounds[vc->sound_id];
            for (int f = 0; f < MIX_CHUNK_FRAMES; f++) {
                int idx = (int)vc->pos;
                if (idx >= sc->frames) {
                    if (vc->loop < 0) { vc->pos = 0.0; idx = 0; }
                    else if (vc->loop > 0) { vc->loop--; vc->pos = 0.0; idx = 0; }
                    else { vc->active = 0; break; }
                }
                acc[f * 2 + 0] += (int32_t)((float)sc->pcm[idx * 2 + 0] * vc->vol_l);
                acc[f * 2 + 1] += (int32_t)((float)sc->pcm[idx * 2 + 1] * vc->vol_r);
                vc->pos += vc->rate;
            }
        }
        pthread_mutex_unlock(&g_snd_mtx);

        for (int i = 0; i < MIX_CHUNK_FRAMES * 2; i++) {
            int32_t s = acc[i];
            if (s > 32767) s = 32767;
            else if (s < -32768) s = -32768;
            out_pcm[i] = (int16_t)s;
        }
        if (write_exact(fd, pkt, 12 + pay32) != 0) break;

        struct timespec now_ts;
        clock_gettime(CLOCK_MONOTONIC, &now_ts);
        uint64_t now_ns = (uint64_t)now_ts.tv_sec * 1000000000ULL + (uint64_t)now_ts.tv_nsec;
        if (next_ns == 0 || now_ns > next_ns + chunk_ns * 2) next_ns = now_ns + chunk_ns;
        else next_ns += chunk_ns;
        if (next_ns > now_ns) {
            struct timespec req = { (time_t)(next_ns / 1000000000ULL), (long)(next_ns % 1000000000ULL) };
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &req, NULL);
        }
    }
    close(fd);
    return NULL;
}

static void ensure_mixer_started(void) {
    if (g_mixer_started) return;
    g_mixer_started = 1;
    pthread_t tid;
    pthread_create(&tid, NULL, mixer_thread_fn, NULL);
    pthread_detach(tid);
}

JNIEXPORT jint JNICALL
Java_unapk_NativeBridge_soundLoadOgg(JNIEnv *e, jclass c, jbyteArray oggBytes) {
    (void)c;
    if (!oggBytes) return 0;
    jsize len = (*e)->GetArrayLength(e, oggBytes);
    jbyte *raw = (*e)->GetByteArrayElements(e, oggBytes, NULL);
    if (!raw) return 0;

    MemReader mr = { (const uint8_t *)raw, (size_t)len, 0 };
    ov_callbacks cbs = { ogg_mem_read, ogg_mem_seek, NULL, ogg_mem_tell };
    OggVorbis_File vf;
    if (ov_open_callbacks(&mr, &vf, NULL, 0, cbs) != 0) {
        (*e)->ReleaseByteArrayElements(e, oggBytes, raw, JNI_ABORT);
        return 0;
    }
    vorbis_info *vi = ov_info(&vf, -1);
    int src_ch = (vi && vi->channels > 0) ? vi->channels : 1;
    long src_rate = (vi && vi->rate > 0) ? vi->rate : MIX_RATE;
    ogg_int64_t total = ov_pcm_total(&vf, -1);
    if (total <= 0) total = src_rate * 2;

    size_t cap = (size_t)total * (size_t)src_ch + 4096;
    int16_t *tmp = (int16_t *)malloc(cap * sizeof(int16_t));
    size_t got_samples = 0;
    if (tmp) {
        int sect = 0;
        char buf[4096];
        for (;;) {
            long r = ov_read(&vf, buf, sizeof(buf), 0, 2, 1, &sect);
            if (r <= 0) break;
            size_t ns = (size_t)r / 2;
            if (got_samples + ns > cap) {
                cap = (got_samples + ns) * 2;
                int16_t *nt = (int16_t *)realloc(tmp, cap * sizeof(int16_t));
                if (!nt) break;
                tmp = nt;
            }
            memcpy(tmp + got_samples, buf, ns * 2);
            got_samples += ns;
        }
    }
    ov_clear(&vf);
    (*e)->ReleaseByteArrayElements(e, oggBytes, raw, JNI_ABORT);
    if (!tmp || got_samples == 0) { free(tmp); return 0; }

    int src_frames = (int)(got_samples / (size_t)src_ch);
    if (src_frames < 1) { free(tmp); return 0; }
    int dst_frames = (int)((int64_t)src_frames * MIX_RATE / src_rate);
    if (dst_frames < 1) dst_frames = 1;
    int16_t *stereo = (int16_t *)malloc((size_t)dst_frames * 2 * sizeof(int16_t));
    if (!stereo) { free(tmp); return 0; }
    for (int i = 0; i < dst_frames; i++) {
        double sf = (double)i * (double)src_rate / (double)MIX_RATE;
        int si = (int)sf;
        double frac = sf - (double)si;
        if (si >= src_frames - 1) { si = src_frames - 1; frac = 0.0; }
        int si1 = (si + 1 < src_frames) ? (si + 1) : si;
        int16_t l0 = tmp[si * src_ch], l1 = tmp[si1 * src_ch];
        int16_t r0 = (src_ch >= 2) ? tmp[si * src_ch + 1] : l0;
        int16_t r1 = (src_ch >= 2) ? tmp[si1 * src_ch + 1] : l1;
        stereo[i * 2 + 0] = (int16_t)(l0 + (l1 - l0) * frac);
        stereo[i * 2 + 1] = (int16_t)(r0 + (r1 - r0) * frac);
    }
    free(tmp);

    pthread_mutex_lock(&g_snd_mtx);
    int id = 0;
    for (int i = 1; i < MAX_SOUNDS; i++) {
        if (!g_sounds[i].in_use) {
            g_sounds[i].in_use = 1;
            g_sounds[i].pcm = stereo;
            g_sounds[i].frames = dst_frames;
            id = i;
            break;
        }
    }
    ensure_mixer_started();
    pthread_mutex_unlock(&g_snd_mtx);
    if (!id) free(stereo);
    return (jint)id;
}

JNIEXPORT jint JNICALL
Java_unapk_NativeBridge_soundPlay(JNIEnv *e, jclass c, jint soundId, jfloat vl, jfloat vr, jint loop, jfloat rate) {
    (void)e;(void)c;
    if (soundId <= 0 || soundId >= MAX_SOUNDS) return 0;
    pthread_mutex_lock(&g_snd_mtx);
    if (!g_sounds[soundId].in_use) { pthread_mutex_unlock(&g_snd_mtx); return 0; }
    int slot = -1;
    for (int i = 0; i < MAX_VOICES; i++) if (!g_voices[i].active) { slot = i; break; }
    if (slot < 0) {
        slot = 0;
        for (int i = 1; i < MAX_VOICES; i++) if (g_voices[i].pos > g_voices[slot].pos) slot = i;
    }
    int sid = g_next_stream++;
    g_voices[slot].active = 1;
    g_voices[slot].stream_id = sid;
    g_voices[slot].sound_id = soundId;
    g_voices[slot].pos = 0.0;
    g_voices[slot].rate = (rate > 0.1f && rate < 4.0f) ? (double)rate : 1.0;
    g_voices[slot].vol_l = vl;
    g_voices[slot].vol_r = vr;
    g_voices[slot].loop = loop;
    pthread_cond_signal(&g_snd_cond);
    pthread_mutex_unlock(&g_snd_mtx);
    return (jint)sid;
}

JNIEXPORT void JNICALL
Java_unapk_NativeBridge_soundStop(JNIEnv *e, jclass c, jint streamId) {
    (void)e;(void)c;
    pthread_mutex_lock(&g_snd_mtx);
    for (int i = 0; i < MAX_VOICES; i++) {
        if (g_voices[i].active && g_voices[i].stream_id == streamId) g_voices[i].active = 0;
    }
    pthread_mutex_unlock(&g_snd_mtx);
}

JNIEXPORT jboolean JNICALL
Java_unapk_NativeBridge_soundUnload(JNIEnv *e, jclass c, jint soundId) {
    (void)e;(void)c;
    if (soundId <= 0 || soundId >= MAX_SOUNDS) return JNI_FALSE;
    pthread_mutex_lock(&g_snd_mtx);
    for (int i = 0; i < MAX_VOICES; i++) {
        if (g_voices[i].sound_id == soundId) g_voices[i].active = 0;
    }
    if (g_sounds[soundId].in_use) {
        free(g_sounds[soundId].pcm);
        g_sounds[soundId].pcm = NULL;
        g_sounds[soundId].frames = 0;
        g_sounds[soundId].in_use = 0;
    }
    pthread_mutex_unlock(&g_snd_mtx);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_unapk_NativeBridge_soundRelease(JNIEnv *e, jclass c) {
    (void)e;(void)c;
    pthread_mutex_lock(&g_snd_mtx);
    for (int i = 0; i < MAX_VOICES; i++) g_voices[i].active = 0;
    for (int i = 1; i < MAX_SOUNDS; i++) {
        if (g_sounds[i].in_use) {
            free(g_sounds[i].pcm);
            g_sounds[i].pcm = NULL;
            g_sounds[i].frames = 0;
            g_sounds[i].in_use = 0;
        }
    }
    pthread_mutex_unlock(&g_snd_mtx);
}
