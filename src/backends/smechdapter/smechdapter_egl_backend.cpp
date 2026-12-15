/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "smechdapter_egl_backend.h"

#include "core/renderdevice.h"
#include "core/rendertarget.h"
#include "opengl/eglcontext.h"
#include "opengl/egldisplay.h"
#include "opengl/glframebuffer.h"
#include "opengl/gltexture.h"
#include "smechdapter_backend.h"
#include "smechdapter_buffer.h"
#include "smechdapter_hybris.h"
#include "wayland/display.h"
#include "wayland_server.h"
#include "smechdapter_logging.h"
#include "smechdapter_output.h"
#include "smechdapter_wlegl.h"

#include <epoxy/gl.h>

namespace KWin
{

SmechdapterEglLayer::SmechdapterEglLayer(BackendOutput *output, SmechdapterEglBackend *backend)
    : OutputLayer(output, OutputLayerType::Primary)
    , m_backend(backend)
{
}

SmechdapterEglLayer::~SmechdapterEglLayer()
{
    (void)m_backend->openglContext()->makeCurrent();
}

std::optional<OutputLayerBeginFrameInfo> SmechdapterEglLayer::beginFrame(OutputFrame *frame)
{
    if (!m_backend->openglContext()->makeCurrent()) {
        return std::nullopt;
    }

    const QSize size = m_output->modeSize();
    if (!m_texture || m_texture->size() != size) {
        m_framebuffer.reset();
        m_texture = GLTexture::allocate(GL_RGBA8, size);
        if (!m_texture) {
            return std::nullopt;
        }
        m_framebuffer = std::make_unique<GLFramebuffer>(m_texture.get());
        if (!m_framebuffer->valid()) {
            m_framebuffer.reset();
            m_texture.reset();
            return std::nullopt;
        }
    }

    return OutputLayerBeginFrameInfo{
        .renderTarget = RenderTarget(m_framebuffer.get()),
        .repaint = Region::infinite(),
    };
}

bool SmechdapterEglLayer::endFrame(const Region &renderedDeviceRegion, const Region &damagedDeviceRegion, OutputFrame *frame)
{
    glFlush();
    return m_backend->presentTexture(m_texture.get());
}

FormatModifierMap SmechdapterEglLayer::supportedDrmFormats() const
{
    // Nothing is shared with clients through this layer, only the compositor itself draws to it.
    return {};
}

void SmechdapterEglLayer::releaseBuffers()
{
    m_framebuffer.reset();
    m_texture.reset();
}

SmechdapterEglBackend::SmechdapterEglBackend(SmechdapterBackend *backend, RenderDevice *renderDevice)
    : EglBackend(renderDevice)
    , m_backend(backend)
{
}

SmechdapterEglBackend::~SmechdapterEglBackend()
{
    for (BackendOutput *output : m_backend->outputs()) {
        static_cast<SmechdapterOutput *>(output)->setOutputLayer(nullptr);
    }
    if (m_waylandBound) {
        Display::setBufferResolver(nullptr);
        SmechdapterWaylandBuffer::setEglDisplay(EGL_NO_DISPLAY);
        WaylandEglFunctions::get().unbindWaylandDisplay(eglDisplayObject()->handle(), static_cast<wl_display *>(*waylandServer()->display()));
    }
    if (m_surface != EGL_NO_SURFACE) {
        eglDestroySurface(eglDisplayObject()->handle(), m_surface);
    }
    cleanup();
}

SmechdapterBackend *SmechdapterEglBackend::backend() const
{
    return m_backend;
}

bool SmechdapterEglBackend::init()
{
    // initClientExtensions() is not called: it insists on EGL_KHR_platform_gbm, which Android EGL doesn't have.
    if (!createContext()) {
        qCWarning(KWIN_SMECHDAPTER, "Could not create the rendering context");
        return false;
    }

    ::EGLDisplay display = eglDisplayObject()->handle();
    const EGLint configAttribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_NONE,
    };
    EGLConfig config = nullptr;
    EGLint numConfigs = 0;
    if (!eglChooseConfig(display, configAttribs, &config, 1, &numConfigs) || numConfigs < 1) {
        qCWarning(KWIN_SMECHDAPTER, "No EGL window config (RGBA8888, ES2)");
        return false;
    }
    m_surface = eglCreateWindowSurface(display, config, reinterpret_cast<EGLNativeWindowType>(m_backend->hybris()->nativeWindow()), nullptr);
    if (m_surface == EGL_NO_SURFACE) {
        qCWarning(KWIN_SMECHDAPTER, "eglCreateWindowSurface failed: 0x%x", eglGetError());
        return false;
    }

    // The blit program has to be created with the context current.
    if (!openglContext()->makeCurrent() || !createBlitProgram()) {
        return false;
    }

    // GPU clients: let libhybris' android_wlegl protocol create their buffers, and teach KWin to
    // import them. Without this only wl_shm clients work.
    if (eglDisplayObject()->hasExtension(QByteArrayLiteral("EGL_WL_bind_wayland_display")) && WaylandEglFunctions::get().complete()) {
        wl_display *waylandDisplay = static_cast<wl_display *>(*waylandServer()->display());
        if (WaylandEglFunctions::get().bindWaylandDisplay(display, waylandDisplay)) {
            m_waylandBound = true;
            SmechdapterWaylandBuffer::setEglDisplay(display);
            Display::setBufferResolver(&SmechdapterWaylandBuffer::resolve);
            qCInfo(KWIN_SMECHDAPTER) << "libhybris wayland-egl bound: GPU clients enabled";
        } else {
            qCWarning(KWIN_SMECHDAPTER, "eglBindWaylandDisplayWL failed (0x%x), only wl_shm clients will work", eglGetError());
        }
    } else {
        qCWarning(KWIN_SMECHDAPTER, "EGL_WL_bind_wayland_display missing, only wl_shm clients will work");
    }

    for (BackendOutput *output : m_backend->outputs()) {
        addOutput(output);
    }
    return true;
}

bool SmechdapterEglBackend::createBlitProgram()
{
    const char *vertexSource =
        "attribute vec2 position;\n"
        "varying vec2 uv;\n"
        "void main() {\n"
        "    uv = position * 0.5 + 0.5;\n"
        "    gl_Position = vec4(position, 0.0, 1.0);\n"
        "}\n";
    const char *fragmentSource =
        "precision mediump float;\n"
        "varying vec2 uv;\n"
        "uniform sampler2D tex;\n"
        "void main() {\n"
        "    gl_FragColor = texture2D(tex, uv);\n"
        "}\n";

    auto compile = [](GLenum type, const char *source) -> GLuint {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            qCWarning(KWIN_SMECHDAPTER, "Blit shader failed: %s", log);
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    };

    GLuint vs = compile(GL_VERTEX_SHADER, vertexSource);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vs || !fs) {
        return false;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        qCWarning(KWIN_SMECHDAPTER, "Blit program failed to link");
        glDeleteProgram(program);
        return false;
    }
    m_program = program;
    m_positionLocation = glGetAttribLocation(program, "position");
    m_textureLocation = glGetUniformLocation(program, "tex");

    static const GLfloat quad[] = {-1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f};
    glGenBuffers(1, &m_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

bool SmechdapterEglBackend::presentTexture(GLTexture *texture)
{
    if (!texture || !m_program) {
        return false;
    }
    ::EGLDisplay display = eglDisplayObject()->handle();
    ::EGLContext context = openglContext()->handle();

    // The context normally runs surfaceless. Attach the window surface just for this blit.
    if (!eglMakeCurrent(display, m_surface, m_surface, context)) {
        qCWarning(KWIN_SMECHDAPTER, "eglMakeCurrent(window) failed: 0x%x", eglGetError());
        return false;
    }

    // Keep KWin's view of the GL state intact.
    GLint prevFramebuffer = 0, prevProgram = 0, prevTexture = 0, prevBuffer = 0, prevActive = 0;
    GLint prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFramebuffer);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    const GLboolean blendWasOn = glIsEnabled(GL_BLEND);
    const GLboolean scissorWasOn = glIsEnabled(GL_SCISSOR_TEST);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, texture->size().width(), texture->size().height());
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(m_program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture->texture());
    glUniform1i(m_textureLocation, 0);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glEnableVertexAttribArray(m_positionLocation);
    glVertexAttribPointer(m_positionLocation, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(m_positionLocation);

    const bool swapped = eglSwapBuffers(display, m_surface);
    if (!swapped) {
        qCWarning(KWIN_SMECHDAPTER, "eglSwapBuffers failed: 0x%x", eglGetError());
    }

    glBindBuffer(GL_ARRAY_BUFFER, prevBuffer);
    glBindTexture(GL_TEXTURE_2D, prevTexture);
    glActiveTexture(prevActive);
    glUseProgram(prevProgram);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    if (blendWasOn) {
        glEnable(GL_BLEND);
    }
    if (scissorWasOn) {
        glEnable(GL_SCISSOR_TEST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, prevFramebuffer);

    // Back to surfaceless so the rest of KWin behaves as it expects.
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context);
    return swapped;
}

void SmechdapterEglBackend::addOutput(BackendOutput *output)
{
    static_cast<SmechdapterOutput *>(output)->setOutputLayer(std::make_unique<SmechdapterEglLayer>(output, this));
}

QList<OutputLayer *> SmechdapterEglBackend::compatibleOutputLayers(BackendOutput *output)
{
    return {static_cast<SmechdapterOutput *>(output)->outputLayer()};
}

} // namespace KWin

#include "moc_smechdapter_egl_backend.cpp"
