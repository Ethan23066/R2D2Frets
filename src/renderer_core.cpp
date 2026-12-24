#include "renderer.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <print>

namespace {
constexpr const char* VERT_SRC = R"(#version 140
in vec3 aPos;
uniform mat4 uMVP;
void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* FRAG_SRC = R"(#version 140
out vec4 FragColor;
uniform vec4 uColor;
void main() {
    FragColor = uColor;
}
)";

constexpr float CUBE_VERTS[] = {
    -0.5f,-0.5f, 0.5f,  0.5f,-0.5f, 0.5f,  0.5f, 0.5f, 0.5f,
    -0.5f,-0.5f, 0.5f,  0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f,
    -0.5f,-0.5f,-0.5f, -0.5f, 0.5f,-0.5f,  0.5f, 0.5f,-0.5f,
    -0.5f,-0.5f,-0.5f,  0.5f, 0.5f,-0.5f,  0.5f,-0.5f,-0.5f,
    -0.5f,-0.5f,-0.5f, -0.5f,-0.5f, 0.5f, -0.5f, 0.5f, 0.5f,
    -0.5f,-0.5f,-0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f,-0.5f,
     0.5f,-0.5f,-0.5f,  0.5f, 0.5f,-0.5f,  0.5f, 0.5f, 0.5f,
     0.5f,-0.5f,-0.5f,  0.5f, 0.5f, 0.5f,  0.5f,-0.5f, 0.5f,
    -0.5f, 0.5f,-0.5f, -0.5f, 0.5f, 0.5f,  0.5f, 0.5f, 0.5f,
    -0.5f, 0.5f,-0.5f,  0.5f, 0.5f, 0.5f,  0.5f, 0.5f,-0.5f,
    -0.5f,-0.5f,-0.5f,  0.5f,-0.5f,-0.5f,  0.5f,-0.5f, 0.5f,
    -0.5f,-0.5f,-0.5f,  0.5f,-0.5f, 0.5f, -0.5f,-0.5f, 0.5f
};

GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::println(stderr, "Erreur shader : {}", log);
    }
    return s;
}
} // namespace

bool Renderer::init() {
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

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(CUBE_VERTS), CUBE_VERTS, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return true;
}

void Renderer::shutdown() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (prog_) glDeleteProgram(prog_);
    vbo_ = vao_ = prog_ = 0;
}

void Renderer::draw_box_3d(const Mat4& vp, float x, float y, float z, float sx, float sy, float sz, const std::array<float, 4>& col) {
    Mat4 model = mat4_mul(mat4_translate(x, y, z), mat4_scale(sx, sy, sz));
    Mat4 mvp = mat4_mul(vp, model);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp.data());
    glUniform4f(uColor_, col[0], col[1], col[2], col[3]);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

void Renderer::draw_rect_2d(const Mat4& ortho, float x, float y, float w, float h, const std::array<float, 4>& col) {
    Mat4 model = mat4_mul(mat4_translate(x + w * 0.5f, y + h * 0.5f, 0.0f), mat4_scale(w, h, 1.0f));
    Mat4 mvp = mat4_mul(ortho, model);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp.data());
    glUniform4f(uColor_, col[0], col[1], col[2], col[3]);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::draw_line_2d(const Mat4& ortho, float x0, float y0, float x1, float y1, float thickness, const std::array<float, 4>& col) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = std::hypot(dx, dy);
    if (len <= 0.0001f) return;
    float ang = std::atan2(dy, dx);
    float mx = (x0 + x1) * 0.5f;
    float my = (y0 + y1) * 0.5f;
    Mat4 model = mat4_mul(mat4_translate(mx, my, 0.0f), mat4_mul(mat4_rotate_z(ang), mat4_scale(len, thickness, 1.0f)));
    Mat4 mvp = mat4_mul(ortho, model);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp.data());
    glUniform4f(uColor_, col[0], col[1], col[2], col[3]);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::draw_digit(const Mat4& ortho, int digit, float x, float y, float w, float h, const std::array<float, 4>& col) {
    static constexpr uint8_t MASKS[10] = {
        0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
    };
    if (digit < 0 || digit > 9) return;

    uint8_t m = MASKS[digit];
    float t = std::max(2.0f, w * 0.18f);
    float hh = h * 0.5f;
    if (m & 0x01) draw_rect_2d(ortho, x,         y + h - t, w, t, col);
    if (m & 0x02) draw_rect_2d(ortho, x + w - t, y + hh,    t, hh, col);
    if (m & 0x04) draw_rect_2d(ortho, x + w - t, y,         t, hh, col);
    if (m & 0x08) draw_rect_2d(ortho, x,         y,         w, t, col);
    if (m & 0x10) draw_rect_2d(ortho, x,         y,         t, hh, col);
    if (m & 0x20) draw_rect_2d(ortho, x,         y + hh,    t, hh, col);
    if (m & 0x40) draw_rect_2d(ortho, x,         y + hh - t * 0.5f, w, t, col);
}

void Renderer::draw_number(const Mat4& ortho, int value, float right_x, float y, float dw, float dh, const std::array<float, 4>& col) {
    if (value < 0) value = 0;
    float cx = right_x - dw;
    do {
        draw_digit(ortho, value % 10, cx, y, dw, dh, col);
        cx -= dw * 1.35f;
        value /= 10;
    } while (value > 0);
}

void Renderer::draw_text_2d(const Mat4& ortho, const std::string& text, float x, float y, float char_w, float char_h, const std::array<float, 4>& col) {
    float cx = x;
    float t = std::max(2.0f, char_w * 0.17f);
    for (unsigned char raw : text) {
        char c = static_cast<char>(std::toupper(raw));
        if (c == ' ') { cx += char_w * 1.15f; continue; }

        float x0 = cx, x1 = cx + char_w, xm = cx + char_w * 0.5f;
        float y0 = y,  y1 = y + char_h, ym = y + char_h * 0.5f;
        auto seg = [&](float ax, float ay, float bx, float by) {
            draw_line_2d(ortho, ax, ay, bx, by, t, col);
        };

        if (c >= '0' && c <= '9') {
            draw_digit(ortho, c - '0', x0, y0, char_w, char_h, col);
        } else {
            switch (c) {
                case 'A': seg(x0,y0,xm,y1); seg(xm,y1,x1,y0); seg(x0+char_w*0.2f,ym,x1-char_w*0.2f,ym); break;
                case 'B': seg(x0,y0,x0,y1); seg(x0,y1,x1*0.98f,y1); seg(x1,y1,x1,ym); seg(x0,ym,x1,ym); seg(x1,ym,x1,y0); seg(x0,y0,x1,y0); break;
                case 'C': seg(x1,y1,x0,y1); seg(x0,y1,x0,y0); seg(x0,y0,x1,y0); break;
                case 'D': seg(x0,y0,x0,y1); seg(x0,y1,x1-char_w*0.2f,y1); seg(x1-char_w*0.2f,y1,x1,ym); seg(x1,ym,x1-char_w*0.2f,y0); seg(x0,y0,x1-char_w*0.2f,y0); break;
                case 'E': seg(x1,y1,x0,y1); seg(x0,y1,x0,y0); seg(x0,y0,x1,y0); seg(x0,ym,x1*0.98f,ym); break;
                case 'F': seg(x1,y1,x0,y1); seg(x0,y1,x0,y0); seg(x0,ym,x1*0.98f,ym); break;
                case 'G': seg(x1,y1,x0,y1); seg(x0,y1,x0,y0); seg(x0,y0,x1,y0); seg(x1,y0,x1,ym); seg(xm,ym,x1,ym); break;
                case 'H': seg(x0,y0,x0,y1); seg(x1,y0,x1,y1); seg(x0,ym,x1,ym); break;
                case 'I': seg(xm,y0,xm,y1); seg(x0,y1,x1,y1); seg(x0,y0,x1,y0); break;
                case 'J': seg(x1,y1,x1,y0); seg(x1,y0,x0,y0); seg(x0,y0,x0,ym*0.8f); break;
                case 'K': seg(x0,y0,x0,y1); seg(x1,y1,x0,ym); seg(x0,ym,x1,y0); break;
                case 'L': seg(x0,y1,x0,y0); seg(x0,y0,x1,y0); break;
                case 'M': seg(x0,y0,x0,y1); seg(x0,y1,xm,ym); seg(xm,ym,x1,y1); seg(x1,y1,x1,y0); break;
                case 'N': seg(x0,y0,x0,y1); seg(x0,y1,x1,y0); seg(x1,y0,x1,y1); break;
                case 'O': seg(x0,y0,x0,y1); seg(x0,y1,x1,y1); seg(x1,y1,x1,y0); seg(x1,y0,x0,y0); break;
                case 'P': seg(x0,y0,x0,y1); seg(x0,y1,x1,y1); seg(x1,y1,x1,ym); seg(x1,ym,x0,ym); break;
                case 'Q': seg(x0,y0,x0,y1); seg(x0,y1,x1,y1); seg(x1,y1,x1,y0); seg(x1,y0,x0,y0); seg(xm,ym,x1,y0); break;
                case 'R': seg(x0,y0,x0,y1); seg(x0,y1,x1,y1); seg(x1,y1,x1,ym); seg(x1,ym,x0,ym); seg(xm,ym,x1,y0); break;
                case 'S': seg(x1,y1,x0,y1); seg(x0,y1,x0,ym); seg(x0,ym,x1,ym); seg(x1,ym,x1,y0); seg(x1,y0,x0,y0); break;
                case 'T': seg(x0,y1,x1,y1); seg(xm,y1,xm,y0); break;
                case 'U': seg(x0,y1,x0,y0); seg(x0,y0,x1,y0); seg(x1,y0,x1,y1); break;
                case 'V': seg(x0,y1,xm,y0); seg(xm,y0,x1,y1); break;
                case 'W': seg(x0,y1,x0,y0); seg(x0,y0,xm,ym); seg(xm,ym,x1,y0); seg(x1,y0,x1,y1); break;
                case 'X': seg(x0,y1,x1,y0); seg(x0,y0,x1,y1); break;
                case 'Y': seg(x0,y1,xm,ym); seg(x1,y1,xm,ym); seg(xm,ym,xm,y0); break;
                case 'Z': seg(x0,y1,x1,y1); seg(x1,y1,x0,y0); seg(x0,y0,x1,y0); break;
                case '-': case '_': seg(x0,ym,x1,ym); break;
                case '/': seg(x0,y0,x1,y1); break;
                case ':': draw_rect_2d(ortho, xm-t*0.5f, y0+char_h*0.25f, t, t, col); draw_rect_2d(ortho, xm-t*0.5f, y0+char_h*0.7f, t, t, col); break;
                case '.': draw_rect_2d(ortho, xm-t*0.5f, y0, t, t, col); break;
                case '%': seg(x0,y0,x1,y1); draw_rect_2d(ortho, x0, y1-t, t, t, col); draw_rect_2d(ortho, x1-t, y0, t, t, col); break;
                case '(': seg(x1,y1,xm,ym); seg(xm,ym,x1,y0); break;
                case ')': seg(x0,y1,xm,ym); seg(xm,ym,x0,y0); break;
                default: break;
            }
        }
        cx += char_w * 1.32f;
    }
}
