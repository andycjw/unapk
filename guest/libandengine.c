/* Open-source AndEngine JNI native library (arm64-v8a / musl) for unapk.
 * Implements the 5 JNI entry points of libandengine.so:
 *   - BufferUtils: jniAllocateDirect, jniFreeDirect, jniPut
 *   - GLES20Fix:   glVertexAttribPointer, glDrawElements
 */
#include <jni.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern void glVertexAttribPointer(uint32_t idx, int32_t size, uint32_t type,
                                  uint8_t normalized, int32_t stride, const void *ptr);
extern void glDrawElements(uint32_t mode, int32_t count, uint32_t type, const void *indices);

JNIEXPORT jobject JNICALL
Java_org_andengine_opengl_util_BufferUtils_jniAllocateDirect(JNIEnv *env, jclass cls, jint capacity) {
    (void)cls;
    if (capacity <= 0) capacity = 1;
    void *buf = malloc((size_t)capacity);
    if (!buf) return NULL;
    memset(buf, 0, (size_t)capacity);
    return (*env)->NewDirectByteBuffer(env, buf, (jlong)capacity);
}

JNIEXPORT void JNICALL
Java_org_andengine_opengl_util_BufferUtils_jniFreeDirect(JNIEnv *env, jclass cls, jobject buf) {
    (void)cls;
    if (!buf) return;
    void *ptr = (*env)->GetDirectBufferAddress(env, buf);
    if (ptr) free(ptr);
}

JNIEXPORT void JNICALL
Java_org_andengine_opengl_util_BufferUtils_jniPut(JNIEnv *env, jclass cls,
                                                   jobject dst, jfloatArray src,
                                                   jint len, jint offset) {
    (void)cls;
    if (!dst || !src || len <= 0) return;
    float *d = (float *)(*env)->GetDirectBufferAddress(env, dst);
    if (!d) return;
    jfloat *s = (*env)->GetFloatArrayElements(env, src, NULL);
    if (!s) return;
    memcpy(d, s + offset, (size_t)len * sizeof(float));
    (*env)->ReleaseFloatArrayElements(env, src, s, JNI_ABORT);
}

JNIEXPORT void JNICALL
Java_org_andengine_opengl_GLES20Fix_glVertexAttribPointer(JNIEnv *env, jclass cls,
                                                          jint idx, jint size, jint type,
                                                          jboolean norm, jint stride, jint offset) {
    (void)env; (void)cls;
    glVertexAttribPointer((uint32_t)idx, (int32_t)size, (uint32_t)type,
                          norm ? 1 : 0, (int32_t)stride, (const void *)(uintptr_t)(uint32_t)offset);
}

JNIEXPORT void JNICALL
Java_org_andengine_opengl_GLES20Fix_glDrawElements(JNIEnv *env, jclass cls,
                                                   jint mode, jint count, jint type, jint offset) {
    (void)env; (void)cls;
    glDrawElements((uint32_t)mode, (int32_t)count, (uint32_t)type,
                   (const void *)(uintptr_t)(uint32_t)offset);
}
