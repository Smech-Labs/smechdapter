/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "smechdapter_buffer.h"
#include "smechdapter_logging.h"
#include "smechdapter_wlegl.h"

#include <QHash>

#include <drm_fourcc.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

namespace KWin
{

namespace
{

::EGLDisplay s_eglDisplay = EGL_NO_DISPLAY;
QHash<wl_resource *, SmechdapterWaylandBuffer *> s_buffers;

struct DestroyListener
{
    wl_listener listener;
    SmechdapterWaylandBuffer *buffer;
};

}

void SmechdapterWaylandBuffer::setEglDisplay(::EGLDisplay display)
{
    s_eglDisplay = display;
}

GraphicsBuffer *SmechdapterWaylandBuffer::resolve(wl_resource *resource)
{
    if (s_eglDisplay == EGL_NO_DISPLAY || !WaylandEglFunctions::get().complete()) {
        return nullptr;
    }
    if (SmechdapterWaylandBuffer *known = s_buffers.value(resource)) {
        return known;
    }

    // Ask libhybris whether this wl_buffer is one of its own.
    EGLint width = 0, height = 0, textureFormat = 0;
    if (!WaylandEglFunctions::get().queryWaylandBuffer(s_eglDisplay, resource, EGL_WIDTH, &width)
        || !WaylandEglFunctions::get().queryWaylandBuffer(s_eglDisplay, resource, EGL_HEIGHT, &height)) {
        return nullptr;
    }
    WaylandEglFunctions::get().queryWaylandBuffer(s_eglDisplay, resource, EGL_TEXTURE_FORMAT, &textureFormat);

    auto *buffer = new SmechdapterWaylandBuffer(resource, QSize(width, height), textureFormat == EGL_TEXTURE_RGBA);
    s_buffers.insert(resource, buffer);

    auto *destroy = new DestroyListener;
    destroy->listener.notify = &SmechdapterWaylandBuffer::handleResourceDestroyed;
    destroy->buffer = buffer;
    wl_resource_add_destroy_listener(resource, &destroy->listener);
    return buffer;
}

void SmechdapterWaylandBuffer::handleResourceDestroyed(wl_listener *listener, void *data)
{
    auto *destroy = reinterpret_cast<DestroyListener *>(listener);
    SmechdapterWaylandBuffer *buffer = destroy->buffer;
    wl_list_remove(&listener->link);
    delete destroy;

    s_buffers.remove(buffer->m_resource);
    buffer->m_resource = nullptr;
    buffer->drop();
}

SmechdapterWaylandBuffer::SmechdapterWaylandBuffer(wl_resource *resource, const QSize &size, bool alpha)
    : m_resource(resource)
    , m_size(size)
    , m_alpha(alpha)
{
    // Tell the client it may reuse the buffer once KWin no longer samples from it.
    connect(this, &GraphicsBuffer::released, this, [this]() {
        if (m_resource) {
            wl_buffer_send_release(m_resource);
        }
    });
}

SmechdapterWaylandBuffer::~SmechdapterWaylandBuffer() = default;

QSize SmechdapterWaylandBuffer::size() const
{
    return m_size;
}

bool SmechdapterWaylandBuffer::hasAlphaChannel() const
{
    return m_alpha;
}

uint32_t SmechdapterWaylandBuffer::format() const
{
    return m_alpha ? DRM_FORMAT_ARGB8888 : DRM_FORMAT_XRGB8888;
}

uint64_t SmechdapterWaylandBuffer::modifier() const
{
    return DRM_FORMAT_MOD_INVALID;
}

uint32_t SmechdapterWaylandBuffer::pitch() const
{
    return 0;
}

wl_resource *SmechdapterWaylandBuffer::waylandEglResource() const
{
    return m_resource;
}

} // namespace KWin

#include "moc_smechdapter_buffer.cpp"
