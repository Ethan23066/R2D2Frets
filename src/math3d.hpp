#pragma once
#include <array>
#include <cmath>

using Mat4 = std::array<float, 16>;

inline Mat4 mat4_identity() {
    return {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
}

inline Mat4 mat4_mul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                r[c * 4 + row] += a[k * 4 + row] * b[c * 4 + k];
    return r;
}

inline Mat4 mat4_translate(float x, float y, float z) {
    Mat4 m = mat4_identity();
    m[12] = x; m[13] = y; m[14] = z;
    return m;
}

inline Mat4 mat4_scale(float x, float y, float z) {
    Mat4 m{};
    m[0] = x; m[5] = y; m[10] = z; m[15] = 1.0f;
    return m;
}

inline Mat4 mat4_rotate_x(float rad) {
    Mat4 m = mat4_identity();
    float c = std::cos(rad), s = std::sin(rad);
    m[5] = c;  m[6] = s;
    m[9] = -s; m[10] = c;
    return m;
}

inline Mat4 mat4_rotate_z(float rad) {
    float c = std::cos(rad), s = std::sin(rad);
    return {{ c, s, 0, 0,  -s, c, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1 }};
}

inline Mat4 mat4_perspective(float fov_rad, float aspect, float znear, float zfar) {
    float f = 1.0f / std::tan(fov_rad * 0.5f);
    Mat4 m{};
    m[0]  = f / aspect;
    m[5]  = f;
    m[10] = (zfar + znear) / (znear - zfar);
    m[11] = -1.0f;
    m[14] = (2.0f * zfar * znear) / (znear - zfar);
    return m;
}

inline Mat4 mat4_ortho(float l, float r, float b, float t) {
    Mat4 m = mat4_identity();
    m[0]  = 2.0f / (r - l);
    m[5]  = 2.0f / (t - b);
    m[10] = -1.0f;
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    return m;
}
