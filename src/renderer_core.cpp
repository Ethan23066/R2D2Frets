#include "renderer.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
const char* VERT_SRC = R"GLSL(
#version 140
in vec3 aPos;
uniform mat4 uMVP;
void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)GLSL";

const char* FRAG_SRC = R"GLSL(
#version 140
out vec4 FragColor;
uniform vec4 uColor;
void main() {
    FragColor = uColor;
}
)GLSL";

GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

Mat4 mat4_rotate_z(float rad) {
    Mat4 m = mat4_identity();
    float c = std::cos(rad), s = std::sin(rad);
    m[0] = c; m[1] = s; m[4] = -s; m[5] = c;
    return m;
}
} // namespace

bool Renderer::init() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    GLuint vs = compile_shader(GL_VERTEX_SHADER, VERT_SRC);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, FRAG_SRC);
    prog_ = glCreateProgram();
    glAttachShader(prog_, vs);
    glAttachShader(prog_, fs);
    glBindAttribLocation(prog_, 0, "aPos");
    glLinkProgram(prog_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    uMVP_   = glGetUniformLocation(prog_, "uMVP");
    uColor_ = glGetUniformLocation(prog_, "uColor");

    const float cube_verts[] = {
        // 0..5 : Face dessus (+Y)
        -0.5f, 0.5f,-0.5f,  -0.5f, 0.5f, 0.5f,   0.5f, 0.5f, 0.5f,
        -0.5f, 0.5f,-0.5f,   0.5f, 0.5f, 0.5f,   0.5f, 0.5f,-0.5f,
        // 6..11 : Face avant (+Z, utilisée pour les rectangles 2D XY)
        -0.5f,-0.5f, 0.5f,   0.5f,-0.5f, 0.5f,   0.5f, 0.5f, 0.5f,
        -0.5f,-0.5f, 0.5f,   0.5f, 0.5f, 0.5f,  -0.5f, 0.5f, 0.5f,
        // 12..17 : Côté gauche (-X)
        -0.5f,-0.5f,-0.5f,  -0.5f,-0.5f, 0.5f,  -0.5f, 0.5f, 0.5f,
        -0.5f,-0.5f,-0.5f,  -0.5f, 0.5f, 0.5f,  -0.5f, 0.5f,-0.5f,
        // 18..23 : Côté droit (+X)
         0.5f,-0.5f, 0.5f,   0.5f,-0.5f,-0.5f,   0.5f, 0.5f,-0.5f,
         0.5f,-0.5f, 0.5f,   0.5f, 0.5f,-0.5f,   0.5f, 0.5f, 0.5f
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cube_verts), cube_verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    return true;
}

void Renderer::shutdown() {
    if (prog_) glDeleteProgram(prog_);
    if (vbo_)  glDeleteBuffers(1, &vbo_);
    if (vao_)  glDeleteVertexArrays(1, &vao_);
}

void Renderer::draw_box_3d(const Mat4& vp, float x, float y, float z, float sx, float sy, float sz, const std::array<float, 4>& col) {
    Mat4 model = mat4_mul(mat4_translate(x, y, z), mat4_scale(sx, sy, sz));
    Mat4 mvp = mat4_mul(vp, model);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp.data());
    glUniform4fv(uColor_, 1, col.data());
    glDrawArrays(GL_TRIANGLES, 0, 24);
}

void Renderer::draw_rect_2d(const Mat4& ortho, float x, float y, float w, float h, const std::array<float, 4>& col) {
    Mat4 model = mat4_mul(mat4_translate(x + w * 0.5f, y + h * 0.5f, 0.0f), mat4_scale(w, h, 1.0f));
    Mat4 mvp = mat4_mul(ortho, model);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp.data());
    glUniform4fv(uColor_, 1, col.data());
    glDrawArrays(GL_TRIANGLES, 6, 6);
}

void Renderer::draw_line_2d(const Mat4& ortho, float x0, float y0, float x1, float y1, float thickness, const std::array<float, 4>& col) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;

    float angle = std::atan2(dy, dx);
    float cx = (x0 + x1) * 0.5f;
    float cy = (y0 + y1) * 0.5f;

    Mat4 model = mat4_mul(mat4_translate(cx, cy, 0.0f), mat4_mul(mat4_rotate_z(angle), mat4_scale(len, thickness, 1.0f)));
    Mat4 mvp = mat4_mul(ortho, model);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp.data());
    glUniform4fv(uColor_, 1, col.data());
    glDrawArrays(GL_TRIANGLES, 6, 6);
}

void Renderer::draw_digit(const Mat4& ortho, int digit, float x, float y, float w, float h, const std::array<float, 4>& col) {
    constexpr std::array<uint8_t, 10> MASKS = {
        0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
        0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111
    };
    if (digit < 0 || digit > 9) return;
    uint8_t mask = MASKS[digit];
    float t = std::max(2.0f, w * 0.18f);
    float hh = h * 0.5f;

    if (mask & (1 << 0)) draw_rect_2d(ortho, x, y + h - t, w, t, col);
    if (mask & (1 << 1)) draw_rect_2d(ortho, x + w - t, y + hh, t, hh, col);
    if (mask & (1 << 2)) draw_rect_2d(ortho, x + w - t, y, t, hh, col);
    if (mask & (1 << 3)) draw_rect_2d(ortho, x, y, w, t, col);
    if (mask & (1 << 4)) draw_rect_2d(ortho, x, y, t, hh, col);
    if (mask & (1 << 5)) draw_rect_2d(ortho, x, y + hh, t, hh, col);
    if (mask & (1 << 6)) draw_rect_2d(ortho, x, y + hh - t * 0.5f, w, t, col);
}

void Renderer::draw_number(const Mat4& ortho, int value, float right_x, float y, float dw, float dh, const std::array<float, 4>& col) {
    std::string s = std::to_string(std::max(0, value));
    float cx = right_x;
    for (auto it = s.rbegin(); it != s.rend(); ++it) {
        cx -= dw;
        draw_digit(ortho, *it - '0', cx, y, dw, dh, col);
        cx -= dw * 0.35f;
    }
}
