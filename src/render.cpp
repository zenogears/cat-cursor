#include "render.h"
#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <stdexcept>
#include <string>

namespace cat {

static const char *const VERTEX = R"(#version 330 core
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";
static const char *const FRAGMENT =
#include "cat.frag.inc"
;

struct Renderer::Impl {
    EGLDisplay display = EGL_NO_DISPLAY; EGLContext context = EGL_NO_CONTEXT; EGLSurface surface = EGL_NO_SURFACE;
    GLuint program = 0, vao = 0, fbo = 0, color = 0, ubo[2] = {}; int w = 0, h = 0;

    static GLuint shader(GLenum kind, const char *src) {
        GLuint s = glCreateShader(kind); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[2048] = ""; glGetShaderInfoLog(s, sizeof log, nullptr, log); throw std::runtime_error(std::string("Shader: ") + log); }
        return s;
    }
    /// Returns what went wrong, or nothing.
    std::string start() {
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API)) return "OpenGL could not be started";
        const EGLint want[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE}, size[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
        EGLConfig config; EGLint n = 0;
        if (!eglChooseConfig(display, want, &config, 1, &n) || n < 1) return "No usable OpenGL configuration";
        surface = eglCreatePbufferSurface(display, config, size);
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        return context == EGL_NO_CONTEXT || !eglMakeCurrent(display, surface, surface, context) ? "OpenGL 3.3 is needed" : "";
    }
    void stop() {
        if (display == EGL_NO_DISPLAY) return;
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
        if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
        eglTerminate(display); display = EGL_NO_DISPLAY; context = EGL_NO_CONTEXT; surface = EGL_NO_SURFACE;
    }
    Impl() {
        // The usual way first. On Wayland a driver may only draw off screen when it is asked for a display without windows.
        std::string why; auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        for (EGLenum way : {EGLenum(0), EGLenum(EGL_PLATFORM_SURFACELESS_MESA), EGLenum(EGL_PLATFORM_DEVICE_EXT)}) {
            void *device = EGL_DEFAULT_DISPLAY;
            if (way == EGL_PLATFORM_DEVICE_EXT) { auto devices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(eglGetProcAddress("eglQueryDevicesEXT")); EGLDeviceEXT d; EGLint n = 0; if (!devices || !devices(1, &d, &n) || n < 1) continue; device = d; }
            if (way && !get) continue;
            display = way ? get(way, device, nullptr) : eglGetDisplay(EGL_DEFAULT_DISPLAY); std::string bad = start();
            if (bad.empty()) { why.clear(); break; }
            if (why.empty()) why = bad;
            stop();
        }
        if (context == EGL_NO_CONTEXT) throw std::runtime_error(why.empty() ? "OpenGL could not be started" : why);

        program = glCreateProgram();
        GLuint v = shader(GL_VERTEX_SHADER, VERTEX), f = shader(GL_FRAGMENT_SHADER, FRAGMENT);
        glAttachShader(program, v); glAttachShader(program, f); glLinkProgram(program); glDeleteShader(v); glDeleteShader(f);
        GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok); if (!ok) throw std::runtime_error("The shader did not link");
        glUniformBlockBinding(program, glGetUniformBlockIndex(program, "C0"), 0);
        glUniformBlockBinding(program, glGetUniformBlockIndex(program, "C1"), 1);
        glGenVertexArrays(1, &vao); glGenBuffers(2, ubo); glGenFramebuffers(1, &fbo); glGenRenderbuffers(1, &color);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo[0]); glBufferData(GL_UNIFORM_BUFFER, sizeof(Uniforms), nullptr, GL_STREAM_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo[1]); glBufferData(GL_UNIFORM_BUFFER, sizeof(Prim) * MAX_PRIMS, nullptr, GL_STREAM_DRAW);
        glBindVertexArray(vao); glUseProgram(program); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glDisable(GL_BLEND); glDisable(GL_DITHER);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
    }
    ~Impl() { stop(); }
    void size(int nw, int nh) {
        if (nw == w && nh == h) return;
        w = nw; h = nh;
        glBindRenderbuffer(GL_RENDERBUFFER, color); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("OpenGL could not make a picture");
        glViewport(0, 0, w, h);
    }
};

Renderer::Renderer() : p(new Impl) {}
Renderer::~Renderer() = default;

void Renderer::draw(const RigFrame &f, Surface &to, float scale, float ox, float oy) {
    p->size(to.w, to.h);
    int n = std::min<int>(MAX_PRIMS, f.prims.size());
    Uniforms u = f.u; u.view.x = scale; u.view.y = to.h; u.view.z = n; u.headC.x -= ox; u.headC.y -= oy;
    Prim prims[MAX_PRIMS];
    for (int i = 0; i < n; i++) {
        Prim q = f.prims[i];
        q.a.x -= ox; q.a.y -= oy; q.b.x -= ox; q.b.y -= oy; q.sh.x -= ox; q.sh.y -= oy; q.sh.z -= ox; q.sh.w -= oy; prims[i] = q;
    }
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, p->ubo[0]); glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof u, &u);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, p->ubo[1]); glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(Prim) * n, prims);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(0, 0, to.w, to.h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, to.px.data());     // the shader already draws top row first
}

}
