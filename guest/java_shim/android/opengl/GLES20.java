package android.opengl;

import java.nio.Buffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import unapk.NativeBridge;

public class GLES20 {
    static { NativeBridge.ensureLoaded(); }

    public static final int GL_ACTIVE_ATTRIBUTES = 0x8B89;
    public static final int GL_ACTIVE_ATTRIBUTE_MAX_LENGTH = 0x8B8A;
    public static final int GL_ACTIVE_UNIFORMS = 0x8B86;
    public static final int GL_ACTIVE_UNIFORM_MAX_LENGTH = 0x8B87;
    public static final int GL_ARRAY_BUFFER = 0x8892;
    public static final int GL_BLEND = 0x0BE2;
    public static final int GL_CLAMP_TO_EDGE = 0x812F;
    public static final int GL_COLOR_BUFFER_BIT = 0x4000;
    public static final int GL_COMPILE_STATUS = 0x8B81;
    public static final int GL_CULL_FACE = 0x0B44;
    public static final int GL_DEPTH_BUFFER_BIT = 0x0100;
    public static final int GL_DEPTH_TEST = 0x0B71;
    public static final int GL_DITHER = 0x0BD0;
    public static final int GL_DYNAMIC_DRAW = 0x88E8;
    public static final int GL_ELEMENT_ARRAY_BUFFER = 0x8893;
    public static final int GL_EXTENSIONS = 0x1F03;
    public static final int GL_FALSE = 0;
    public static final int GL_FLOAT = 0x1406;
    public static final int GL_FRAGMENT_SHADER = 0x8B30;
    public static final int GL_LINEAR = 0x2601;
    public static final int GL_LINK_STATUS = 0x8B82;
    public static final int GL_MAX_TEXTURE_IMAGE_UNITS = 0x8872;
    public static final int GL_MAX_TEXTURE_SIZE = 0x0D33;
    public static final int GL_MAX_VERTEX_ATTRIBS = 0x8869;
    public static final int GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS = 0x8B4C;
    public static final int GL_NEAREST = 0x2600;
    public static final int GL_NO_ERROR = 0;
    public static final int GL_ONE = 1;
    public static final int GL_ONE_MINUS_SRC_ALPHA = 0x0303;
    public static final int GL_RENDERER = 0x1F01;
    public static final int GL_REPEAT = 0x2901;
    public static final int GL_RGB = 0x1907;
    public static final int GL_RGBA = 0x1908;
    public static final int GL_SCISSOR_TEST = 0x0C11;
    public static final int GL_SRC_ALPHA = 0x0302;
    public static final int GL_STATIC_DRAW = 0x88E4;
    public static final int GL_TEXTURE0 = 0x84C0;
    public static final int GL_TEXTURE_2D = 0x0DE1;
    public static final int GL_TEXTURE_MAG_FILTER = 0x2800;
    public static final int GL_TEXTURE_MIN_FILTER = 0x2801;
    public static final int GL_TEXTURE_WRAP_S = 0x2802;
    public static final int GL_TEXTURE_WRAP_T = 0x2803;
    public static final int GL_TRIANGLES = 0x0004;
    public static final int GL_TRIANGLE_FAN = 0x0006;
    public static final int GL_TRIANGLE_STRIP = 0x0005;
    public static final int GL_TRUE = 1;
    public static final int GL_UNPACK_ALIGNMENT = 0x0CF5;
    public static final int GL_UNSIGNED_BYTE = 0x1401;
    public static final int GL_UNSIGNED_SHORT = 0x1403;
    public static final int GL_UNSIGNED_SHORT_4_4_4_4 = 0x8033;
    public static final int GL_UNSIGNED_SHORT_5_5_5_1 = 0x8034;
    public static final int GL_UNSIGNED_SHORT_5_6_5 = 0x8363;
    public static final int GL_VENDOR = 0x1F00;
    public static final int GL_VERSION = 0x1F02;
    public static final int GL_VERTEX_SHADER = 0x8B31;
    public static final int GL_ZERO = 0;

    public static native void glActiveTexture(int texture);
    public static native void glAttachShader(int program, int shader);
    public static native void glBindAttribLocation(int program, int index, String name);
    public static native void glBindBuffer(int target, int buffer);
    public static native void glBindFramebuffer(int target, int framebuffer);
    public static native void glBindRenderbuffer(int target, int renderbuffer);
    public static native void glBindTexture(int target, int texture);
    public static native void glBlendColor(float red, float green, float blue, float alpha);
    public static native void glBlendEquation(int mode);
    public static native void glBlendFunc(int sfactor, int dfactor);
    public static native void glBlendFuncSeparate(int srcRGB, int dstRGB, int srcAlpha, int dstAlpha);
    public static native void glBufferData(int target, int size, Buffer data, int usage);
    public static native void glBufferSubData(int target, int offset, int size, Buffer data);
    public static native int glCheckFramebufferStatus(int target);
    public static native void glClear(int mask);
    public static native void glClearColor(float red, float green, float blue, float alpha);
    public static native void glClearDepthf(float depth);
    public static native void glClearStencil(int s);
    public static native void glColorMask(boolean red, boolean green, boolean blue, boolean alpha);
    public static native void glCompileShader(int shader);
    public static native int glCreateProgram();
    public static native int glCreateShader(int type);
    public static native void glCullFace(int mode);
    public static native void glDeleteBuffers(int n, int[] buffers, int offset);
    public static native void glDeleteFramebuffers(int n, int[] framebuffers, int offset);
    public static native void glDeleteProgram(int program);
    public static native void glDeleteRenderbuffers(int n, int[] renderbuffers, int offset);
    public static native void glDeleteShader(int shader);
    public static native void glDeleteTextures(int n, int[] textures, int offset);
    public static native void glDepthFunc(int func);
    public static native void glDepthMask(boolean flag);
    public static native void glDisable(int cap);
    public static native void glDisableVertexAttribArray(int index);
    public static native void glDrawArrays(int mode, int first, int count);
    public static native void glDrawElements(int mode, int count, int type, int offset);
    public static native void glDrawElements(int mode, int count, int type, Buffer indices);
    public static native void glEnable(int cap);
    public static native void glEnableVertexAttribArray(int index);
    public static native void glFinish();
    public static native void glFlush();
    public static native void glFramebufferRenderbuffer(int target, int attachment, int rbtarget, int rb);
    public static native void glFramebufferTexture2D(int target, int attachment, int textarget, int texture, int level);
    public static native void glFrontFace(int mode);
    public static native void glGenBuffers(int n, int[] buffers, int offset);
    public static native void glGenFramebuffers(int n, int[] framebuffers, int offset);
    public static native void glGenRenderbuffers(int n, int[] renderbuffers, int offset);
    public static native void glGenTextures(int n, int[] textures, int offset);
    public static native void glGenerateMipmap(int target);
    public static native void glGetActiveAttrib(int program, int index, int bufsize,
                                                int[] length, int lengthOffset,
                                                int[] size, int sizeOffset,
                                                int[] type, int typeOffset,
                                                byte[] name, int nameOffset);
    public static native void glGetActiveUniform(int program, int index, int bufsize,
                                                 int[] length, int lengthOffset,
                                                 int[] size, int sizeOffset,
                                                 int[] type, int typeOffset,
                                                 byte[] name, int nameOffset);
    public static native int glGetAttribLocation(int program, String name);
    public static native int glGetError();
    public static native void glGetIntegerv(int pname, int[] params, int offset);
    public static native String glGetProgramInfoLog(int program);
    public static native void glGetProgramiv(int program, int pname, int[] params, int offset);
    public static native String glGetShaderInfoLog(int shader);
    public static native void glGetShaderiv(int shader, int pname, int[] params, int offset);
    public static native String glGetString(int name);
    public static native int glGetUniformLocation(int program, String name);
    public static native void glLineWidth(float width);
    public static native void glLinkProgram(int program);
    public static native void glPixelStorei(int pname, int param);
    public static native void glScissor(int x, int y, int width, int height);
    public static native void glShaderSource(int shader, String string);
    public static native void glTexImage2D(int target, int level, int internalformat,
                                           int width, int height, int border,
                                           int format, int type, Buffer pixels);
    public static native void glTexParameterf(int target, int pname, float param);
    public static native void glTexParameteri(int target, int pname, int param);
    public static native void glTexSubImage2D(int target, int level, int xoffset, int yoffset,
                                              int width, int height, int format, int type, Buffer pixels);
    public static native void glUniform1f(int location, float x);
    public static native void glUniform1i(int location, int x);
    public static native void glUniform2f(int location, float x, float y);
    public static native void glUniform3f(int location, float x, float y, float z);
    public static native void glUniform4f(int location, float x, float y, float z, float w);
    public static native void glUniform4fv(int location, int count, float[] v, int offset);
    public static native void glUniformMatrix4fv(int location, int count, boolean transpose, float[] value, int offset);
    public static native void glUseProgram(int program);
    public static native void glVertexAttribPointer(int indx, int size, int type, boolean normalized, int stride, int offset);
    public static native void glVertexAttribPointer(int indx, int size, int type, boolean normalized, int stride, Buffer ptr);
    public static native void glViewport(int x, int y, int width, int height);

    /* Convenience Buffer overloads (non-native so JNI keeps short symbol names above) */
    public static void glGenBuffers(int n, IntBuffer buffers) {
        int[] tmp = new int[n]; glGenBuffers(n, tmp, 0); buffers.put(tmp);
    }
    public static void glGenTextures(int n, IntBuffer textures) {
        int[] tmp = new int[n]; glGenTextures(n, tmp, 0); textures.put(tmp);
    }
    public static void glGetIntegerv(int pname, IntBuffer params) {
        int[] tmp = new int[4]; glGetIntegerv(pname, tmp, 0); params.put(tmp[0]);
    }
    public static void glUniformMatrix4fv(int location, int count, boolean transpose, FloatBuffer value) {
        float[] tmp = new float[count * 16];
        int p = value.position(); value.get(tmp); value.position(p);
        glUniformMatrix4fv(location, count, transpose, tmp, 0);
    }
}
