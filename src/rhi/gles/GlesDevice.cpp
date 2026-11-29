#include "rhi/Rhi.h"

#include <GLES2/gl2.h>

#include <fstream>
#include <unistd.h>

namespace RHI {
namespace {

const char* kVertex = R"(
attribute vec2 a_pos;
attribute vec2 a_uv;
varying vec2 v_uv;
uniform vec2 u_size;
void main() {
    vec2 p = a_pos / u_size * 2.0 - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
    v_uv = a_uv;
}
)";

const char* kFragment = R"(
precision mediump float;
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform float u_time;
uniform float u_solid;
void main() {
    if (u_solid > 0.5) { gl_FragColor = vec4(1.0, 0.0, 1.0, 1.0); return; }
    vec4 c = texture2D(u_tex, v_uv);
    // The water sets are blue-dominant; animate only those texels so the
    // land in the same chunk stays still.
    float water = smoothstep(0.06, 0.30, c.b - max(c.r, c.g));
    vec2 ripple = vec2(
        sin(u_time * 1.7 + v_uv.y * 55.0),
        cos(u_time * 1.3 + v_uv.x * 47.0)) * 0.0018;
    vec3 moved = texture2D(u_tex, v_uv + ripple).rgb;
    float glint = 0.035 * sin(u_time * 2.2 + v_uv.x * 90.0 + v_uv.y * 70.0);
    vec3 water_rgb = mix(c.rgb, moved, 0.55) + vec3(glint);
    gl_FragColor = vec4(mix(c.rgb, water_rgb, water), c.a);
}
)";

GLuint Compile(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

bool Device::Init(SDL_Window* window) {
    if (ready_) return true;
    if (window == nullptr || SDL_GL_GetCurrentContext() == nullptr) return false;
    window_ = window;
    const GLuint vs = Compile(GL_VERTEX_SHADER, kVertex);
    const GLuint fs = Compile(GL_FRAGMENT_SHADER, kFragment);
    if (vs == 0 || fs == 0) {
        if (vs != 0) glDeleteShader(vs);
        if (fs != 0) glDeleteShader(fs);
        return false;
    }
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glBindAttribLocation(program_, 0, "a_pos");
    glBindAttribLocation(program_, 1, "a_uv");
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }
    glGenBuffers(1, &vbo_);
    ready_ = true;
    {
        std::ofstream log("/dev/null", std::ios::app);
        if (log) log << "RHI INIT ok version=" << glGetString(GL_VERSION)
                     << " renderer=" << glGetString(GL_RENDERER) << "\n";
    }
    return true;
}

void Device::Shutdown() {
    if (vbo_ != 0) glDeleteBuffers(1, &vbo_);
    if (program_ != 0) glDeleteProgram(program_);
    vbo_ = 0;
    program_ = 0;
    ready_ = false;
}

void Device::Begin(int width, int height) {
    if (!ready_) return;
    width_ = width > 0 ? width : 1;
    height_ = height > 0 ? height : 1;
    // SDL may have queued draws; they must land before raw GL takes over.
    SDL_RenderFlush(SDL_GetRenderer(window_));
    // SDL's renderer keeps its own GL state cache; hand the context back in
    // exactly the state it had.
    glGetIntegerv(GL_VIEWPORT, saved_viewport_);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, reinterpret_cast<GLint*>(&saved_fbo_));
    glGetIntegerv(GL_SCISSOR_BOX, saved_scissor_);
    glGetIntegerv(GL_CURRENT_PROGRAM, reinterpret_cast<GLint*>(&saved_program_));
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, reinterpret_cast<GLint*>(&saved_vbo_));
    glGetIntegerv(GL_TEXTURE_BINDING_2D, reinterpret_cast<GLint*>(&saved_texture_));
    glGetIntegerv(GL_ACTIVE_TEXTURE, &saved_active_texture_);
    saved_blend_ = glIsEnabled(GL_BLEND) ? 1 : 0;
    saved_scissor_enable_ = glIsEnabled(GL_SCISSOR_TEST) ? 1 : 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &saved_blend_src_);
    glGetIntegerv(GL_BLEND_DST_RGB, &saved_blend_dst_);
    // Do not bind the default framebuffer: SDL is drawing the world into its
    // own game-frame texture, and terrain must land in that same target.
    // Use the viewport SDL left bound, which is that frame in game pixels.
    // Coordinates are in the render target's pixels, before SDL applies its
    // zoom scale. The GL viewport may be smaller (w / zoom), so size the
    // projection from the target texture, not from the viewport.
    int target_w = 0, target_h = 0;
    target_tex_ = 0;
    if (SDL_Renderer* renderer = SDL_GetRenderer(window_)) {
        if (SDL_Texture* target = SDL_GetRenderTarget(renderer)) {
            SDL_QueryTexture(target, nullptr, nullptr, &target_w, &target_h);
            float u = 1.0f, v = 1.0f;
            if (SDL_GL_BindTexture(target, &u, &v) == 0) {
                GLint tex = 0;
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
                target_tex_ = static_cast<unsigned>(tex);
                SDL_GL_UnbindTexture(target);
            }
        }
        if (target_w <= 0 || target_h <= 0) {
            SDL_GetRendererOutputSize(renderer, &target_w, &target_h);
        }
    }
    width_ = target_w > 0 ? target_w : (saved_viewport_[2] > 0 ? saved_viewport_[2] : width_);
    height_ = target_h > 0 ? target_h : (saved_viewport_[3] > 0 ? saved_viewport_[3] : height_);
    if (target_tex_ != 0) {
        if (target_fbo_ == 0) glGenFramebuffers(1, &target_fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target_tex_, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(saved_fbo_));
            target_tex_ = 0;
        }
    }
    GLint fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program_);
    glUniform2f(glGetUniformLocation(program_, "u_size"),
                static_cast<float>(width_), static_cast<float>(height_));
    {
        static bool logged_frame = false;
        if (!logged_frame) {
            logged_frame = true;
            std::ofstream log("/dev/null", std::ios::app);
            if (log) log << "RHI frame fbo=" << fbo << " target_tex=" << target_tex_
                         << " viewport=" << width_ << "x" << height_ << "\n";
        }
    }
    glUniform1f(glGetUniformLocation(program_, "u_time"),
                static_cast<float>(SDL_GetTicks()) / 1000.0f);
    glUniform1f(glGetUniformLocation(program_, "u_solid"),
                access("/sdcard/Download/OpenAoK-rhi-solid.flag", F_OK) == 0 ? 1.0f : 0.0f);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
}

bool Device::Draw(SDL_Texture* texture, const SDL_FRect& dst) {
    if (!ready_ || texture == nullptr) return false;
    float u = 1.0f, v = 1.0f;
    if (SDL_GL_BindTexture(texture, &u, &v) != 0) return false;
    {
        static bool logged_draw = false;
        if (!logged_draw) {
            logged_draw = true;
            std::ofstream log("/dev/null", std::ios::app);
            int tw = 0, th = 0;
            SDL_QueryTexture(texture, nullptr, nullptr, &tw, &th);
            if (log) log << "RHI first draw dst=" << dst.x << "," << dst.y
                         << " " << dst.w << "x" << dst.h << " tex=" << tw << "x" << th
                         << " uv=" << u << "," << v << "\n";
        }
    }
    const float x0 = dst.x;
    const float y0 = dst.y;
    const float x1 = dst.x + dst.w;
    const float y1 = dst.y + dst.h;
    const float verts[] = {
        x0, y0, 0.0f, 0.0f,
        x1, y0, u,    0.0f,
        x0, y1, 0.0f, v,
        x1, y1, u,    v,
    };
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<const void*>(2 * sizeof(float)));
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(program_, "u_tex"), 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        static int errors = 0;
        if (errors < 8) {
            ++errors;
            std::ofstream log("/dev/null", std::ios::app);
            if (log) log << "RHI GL ERROR " << err << "\n";
        }
        SDL_GL_UnbindTexture(texture);
        return false;
    }
    SDL_GL_UnbindTexture(texture);
    return true;
}

void Device::End() {
    if (!ready_) return;
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(saved_vbo_));
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(saved_fbo_));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(saved_texture_));
    glUseProgram(static_cast<GLuint>(saved_program_));
    glActiveTexture(static_cast<GLenum>(saved_active_texture_));
    glViewport(saved_viewport_[0], saved_viewport_[1], saved_viewport_[2], saved_viewport_[3]);
    glScissor(saved_scissor_[0], saved_scissor_[1], saved_scissor_[2], saved_scissor_[3]);
    if (saved_scissor_enable_) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    if (saved_blend_) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBlendFunc(static_cast<GLenum>(saved_blend_src_), static_cast<GLenum>(saved_blend_dst_));
}

} // namespace RHI
