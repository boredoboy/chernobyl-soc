#pragma once
#include <cmath>
#include <cstring>

struct Vec2 { float x = 0, y = 0; };
struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
    Vec3 operator+(const Vec3& b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vec3 operator-(const Vec3& b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vec3 operator*(float s) const { return {x*s, y*s, z*s}; }
    Vec3& operator+=(const Vec3& b) { x+=b.x; y+=b.y; z+=b.z; return *this; }
};

inline float dot3(const Vec3& a, const Vec3& b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec3 cross3(const Vec3& a, const Vec3& b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
inline float len3(const Vec3& a) { return std::sqrt(dot3(a,a)); }
inline Vec3 norm3(const Vec3& a) {
    float l = len3(a);
    return (l > 1e-6f) ? Vec3{a.x/l, a.y/l, a.z/l} : Vec3{0,1,0};
}

struct Mat4 {
    float m[16];
    static Mat4 identity() {
        Mat4 r; std::memset(r.m, 0, sizeof(r.m));
        r.m[0]=r.m[5]=r.m[10]=r.m[15]=1.0f;
        return r;
    }
    static Mat4 mul(const Mat4& a, const Mat4& b) {
        Mat4 r;
        for (int c=0;c<4;++c)
            for (int row=0;row<4;++row)
                r.m[c*4+row] = a.m[0*4+row]*b.m[c*4+0] + a.m[1*4+row]*b.m[c*4+1]
                             + a.m[2*4+row]*b.m[c*4+2] + a.m[3*4+row]*b.m[c*4+3];
        return r;
    }
    static Mat4 perspective(float fovRad, float aspect, float zn, float zf) {
        float f = 1.0f / std::tan(fovRad * 0.5f);
        Mat4 r; std::memset(r.m, 0, sizeof(r.m));
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = (zf + zn) / (zn - zf);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * zf * zn) / (zn - zf);
        return r;
    }
    static Mat4 ortho(float l, float rt, float b, float t, float zn, float zf) {
        Mat4 r = identity();
        r.m[0] = 2.0f/(rt-l); r.m[5] = 2.0f/(t-b); r.m[10] = -2.0f/(zf-zn);
        r.m[12] = -(rt+l)/(rt-l); r.m[13] = -(t+b)/(t-b); r.m[14] = -(zf+zn)/(zf-zn);
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f = norm3(center - eye);
        Vec3 s = norm3(cross3(f, up));
        Vec3 u = cross3(s, f);
        Mat4 r = identity();
        r.m[0]=s.x; r.m[4]=s.y; r.m[8]=s.z;
        r.m[1]=u.x; r.m[5]=u.y; r.m[9]=u.z;
        r.m[2]=-f.x; r.m[6]=-f.y; r.m[10]=-f.z;
        r.m[12]=-dot3(s,eye); r.m[13]=-dot3(u,eye); r.m[14]=dot3(f,eye);
        return r;
    }
    static Mat4 translate(float x, float y, float z) {
        Mat4 r = identity(); r.m[12]=x; r.m[13]=y; r.m[14]=z; return r;
    }
    static Mat4 rotateY(float a) {
        Mat4 r = identity(); float c=std::cos(a), s=std::sin(a);
        r.m[0]=c; r.m[8]=s; r.m[2]=-s; r.m[10]=c; return r;
    }
    static Mat4 stripTranslation(const Mat4& v) {
        Mat4 r = v; r.m[12]=r.m[13]=r.m[14]=0.0f; return r;
    }
};