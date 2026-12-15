/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once

#include "core/graphicsbuffer.h"

#include <epoxy/egl.h>

#include <QSize>

struct wl_listener;

namespace KWin
{

/**
 * A client buffer that libhybris' EGL created through its android_wlegl Wayland protocol (bound with
 * eglBindWaylandDisplayWL). The pixels live in an Android graphics buffer; KWin never maps them, it
 * imports them as an EGLImage (EGL_WAYLAND_BUFFER_WL) and samples them on the GPU.
 */
class SmechdapterWaylandBuffer : public GraphicsBuffer
{
    Q_OBJECT

public:
    /** Display::BufferResolver. Returns nullptr when the resource is not one of ours. */
    static GraphicsBuffer *resolve(wl_resource *resource);
    /** The EGL display that eglBindWaylandDisplayWL() was called on. */
    static void setEglDisplay(::EGLDisplay display);

    ~SmechdapterWaylandBuffer() override;

    QSize size() const override;
    bool hasAlphaChannel() const override;
    uint32_t format() const override;
    uint64_t modifier() const override;
    uint32_t pitch() const override;
    wl_resource *waylandEglResource() const override;

private:
    SmechdapterWaylandBuffer(wl_resource *resource, const QSize &size, bool alpha);
    static void handleResourceDestroyed(wl_listener *listener, void *data);

    wl_resource *m_resource;
    QSize m_size;
    bool m_alpha;
};

} // namespace KWin
