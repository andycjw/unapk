package android.opengl;

public class Matrix {
    public static void setIdentityM(float[] sm, int smOffset) {
        for (int i = 0; i < 16; i++) sm[smOffset + i] = 0.0f;
        sm[smOffset + 0] = 1.0f;
        sm[smOffset + 5] = 1.0f;
        sm[smOffset + 10] = 1.0f;
        sm[smOffset + 15] = 1.0f;
    }

    public static void multiplyMM(float[] result, int resultOffset,
                                  float[] lhs, int lhsOffset,
                                  float[] rhs, int rhsOffset) {
        float[] tmp = new float[16];
        for (int i = 0; i < 4; i++) {
            float r0 = rhs[rhsOffset + i * 4 + 0];
            float r1 = rhs[rhsOffset + i * 4 + 1];
            float r2 = rhs[rhsOffset + i * 4 + 2];
            float r3 = rhs[rhsOffset + i * 4 + 3];
            for (int j = 0; j < 4; j++) {
                tmp[i * 4 + j] = lhs[lhsOffset + 0 + j] * r0
                               + lhs[lhsOffset + 4 + j] * r1
                               + lhs[lhsOffset + 8 + j] * r2
                               + lhs[lhsOffset + 12 + j] * r3;
            }
        }
        System.arraycopy(tmp, 0, result, resultOffset, 16);
    }

    public static void orthoM(float[] m, int mOffset,
                              float left, float right, float bottom, float top,
                              float near, float far) {
        float r_width  = 1.0f / (right - left);
        float r_height = 1.0f / (top - bottom);
        float r_depth  = 1.0f / (far - near);
        float x =  2.0f * r_width;
        float y =  2.0f * r_height;
        float z = -2.0f * r_depth;
        float tx = -(right + left) * r_width;
        float ty = -(top + bottom) * r_height;
        float tz = -(far + near) * r_depth;
        m[mOffset + 0] = x;   m[mOffset + 4] = 0;   m[mOffset + 8]  = 0;   m[mOffset + 12] = tx;
        m[mOffset + 1] = 0;   m[mOffset + 5] = y;   m[mOffset + 9]  = 0;   m[mOffset + 13] = ty;
        m[mOffset + 2] = 0;   m[mOffset + 6] = 0;   m[mOffset + 10] = z;   m[mOffset + 14] = tz;
        m[mOffset + 3] = 0;   m[mOffset + 7] = 0;   m[mOffset + 11] = 0;   m[mOffset + 15] = 1.0f;
    }

    public static void translateM(float[] m, int mOffset, float x, float y, float z) {
        for (int i = 0; i < 4; i++) {
            int mi = mOffset + i;
            m[12 + mi] += m[mi] * x + m[4 + mi] * y + m[8 + mi] * z;
        }
    }

    public static void scaleM(float[] m, int mOffset, float x, float y, float z) {
        for (int i = 0; i < 4; i++) {
            int mi = mOffset + i;
            m[mi]     *= x;
            m[4 + mi] *= y;
            m[8 + mi] *= z;
        }
    }

    public static void setRotateM(float[] rm, int rmOffset, float a, float x, float y, float z) {
        rm[rmOffset + 3] = 0;
        rm[rmOffset + 7] = 0;
        rm[rmOffset + 11] = 0;
        rm[rmOffset + 12] = 0;
        rm[rmOffset + 13] = 0;
        rm[rmOffset + 14] = 0;
        rm[rmOffset + 15] = 1;
        a *= (float) (Math.PI / 180.0);
        float s = (float) Math.sin(a);
        float c = (float) Math.cos(a);
        if (1.0f == x && 0.0f == y && 0.0f == z) {
            rm[rmOffset + 5] = c;   rm[rmOffset + 10] = c;
            rm[rmOffset + 6] = s;   rm[rmOffset + 9] = -s;
            rm[rmOffset + 1] = 0;   rm[rmOffset + 2] = 0;
            rm[rmOffset + 4] = 0;   rm[rmOffset + 8] = 0;
            rm[rmOffset + 0] = 1;
        } else if (0.0f == x && 1.0f == y && 0.0f == z) {
            rm[rmOffset + 0] = c;   rm[rmOffset + 10] = c;
            rm[rmOffset + 8] = s;   rm[rmOffset + 2] = -s;
            rm[rmOffset + 1] = 0;   rm[rmOffset + 4] = 0;
            rm[rmOffset + 6] = 0;   rm[rmOffset + 9] = 0;
            rm[rmOffset + 5] = 1;
        } else if (0.0f == x && 0.0f == y && 1.0f == z) {
            rm[rmOffset + 0] = c;   rm[rmOffset + 5] = c;
            rm[rmOffset + 1] = s;   rm[rmOffset + 4] = -s;
            rm[rmOffset + 2] = 0;   rm[rmOffset + 6] = 0;
            rm[rmOffset + 8] = 0;   rm[rmOffset + 9] = 0;
            rm[rmOffset + 10] = 1;
        } else {
            float len = (float) Math.sqrt(x * x + y * y + z * z);
            if (len != 0.0f && len != 1.0f) {
                float rl = 1.0f / len;
                x *= rl; y *= rl; z *= rl;
            }
            float nc = 1.0f - c;
            float xy = x * y, yz = y * z, zx = z * x;
            float xs = x * s, ys = y * s, zs = z * s;
            rm[rmOffset + 0]  = x * x * nc + c;
            rm[rmOffset + 4]  = xy * nc - zs;
            rm[rmOffset + 8]  = zx * nc + ys;
            rm[rmOffset + 1]  = xy * nc + zs;
            rm[rmOffset + 5]  = y * y * nc + c;
            rm[rmOffset + 9]  = yz * nc - xs;
            rm[rmOffset + 2]  = zx * nc - ys;
            rm[rmOffset + 6]  = yz * nc + xs;
            rm[rmOffset + 10] = z * z * nc + c;
        }
    }
}
