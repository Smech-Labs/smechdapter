/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once

#include "core/outputlayer.h"
#include "opengl/eglbackend.h"

#include <epoxy/egl.h>

#include <memory>

namespace KWin
{

class GLFramebuffer;
class GLTexture;
class SmechdapterBackend;
class SmechdapterEglBackend;

/**
 * KWin renders each frame into an offscreen texture; endFrame() copies it to the
 * libhybris window surface and calls eglSwapBuffers(). No GBM, no dma-buf.
 */
class SmechdapterEglLayer : public OutputLayer
{
public:
    SmechdapterEglLayer(BackendOutput *output, SmechdapterEglBackend *backend);
    ~SmechdapterEglLayer() override;

    std::optional<OutputLayerBeginFrameInfo> beginFrame(OutputFrame *frame) override;
    bool endFrame(const Region &renderedDeviceRegion, const Region &damagedDeviceRegion, OutputFrame *frame) override;
    FormatModifierMap supportedDrmFormats() const override;
    void releaseBuffers() override;

private:
    SmechdapterEglBackend *const m_backend;
    std::unique_ptr<GLTexture> m_texture;
    std::unique_ptr<GLFramebuffer> m_framebuffer;
};

class SmechdapterEglBackend : public EglBackend
{
    Q_OBJECT

public:
    SmechdapterEglBackend(SmechdapterBackend *backend, RenderDevice *renderDevice);
    ~SmechdapterEglBackend() override;

    bool init() override;
    QList<OutputLayer *> compatibleOutputLayers(BackendOutput *output) override;

    SmechdapterBackend *backend() const;
    /** Draws the texture over the whole window surface and swaps. Returns false on GL/EGL errors. */
    bool presentTexture(GLTexture *texture);

private:
    void addOutput(BackendOutput *output);
    bool createBlitProgram();

    SmechdapterBackend *m_backend;
    ::EGLSurface m_surface = EGL_NO_SURFACE;
    bool m_waylandBound = false;
    unsigned m_program = 0;
    unsigned m_vbo = 0;
    int m_positionLocation = -1;
    int m_textureLocation = -1;
};

} // namespace KWin
