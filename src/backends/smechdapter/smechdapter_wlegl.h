/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once

// The EGL_WL_bind_wayland_display extension is not in the headers KWin builds against (epoxy, and
// KWin defines EGL_NO_PLATFORM_SPECIFIC_TYPES). The values are from the extension specification.

#include <epoxy/egl.h>

struct wl_display;
struct wl_resource;

#ifndef EGL_WAYLAND_BUFFER_WL
#define EGL_WAYLAND_BUFFER_WL 0x31D5
#endif
#ifndef EGL_WAYLAND_PLANE_WL
#define EGL_WAYLAND_PLANE_WL 0x31D6
#endif

namespace KWin
{

struct WaylandEglFunctions
{
    EGLBoolean (*bindWaylandDisplay)(EGLDisplay, wl_display *) = nullptr;
    EGLBoolean (*unbindWaylandDisplay)(EGLDisplay, wl_display *) = nullptr;
    EGLBoolean (*queryWaylandBuffer)(EGLDisplay, wl_resource *, EGLint, EGLint *) = nullptr;

    bool complete() const
    {
        return bindWaylandDisplay && unbindWaylandDisplay && queryWaylandBuffer;
    }

    /** Resolved through the current EGL implementation, so it has to be called after libhybris' EGL is loaded. */
    static const WaylandEglFunctions &get()
    {
        static const WaylandEglFunctions functions = []() {
            WaylandEglFunctions f;
            f.bindWaylandDisplay = reinterpret_cast<decltype(f.bindWaylandDisplay)>(eglGetProcAddress("eglBindWaylandDisplayWL"));
            f.unbindWaylandDisplay = reinterpret_cast<decltype(f.unbindWaylandDisplay)>(eglGetProcAddress("eglUnbindWaylandDisplayWL"));
            f.queryWaylandBuffer = reinterpret_cast<decltype(f.queryWaylandBuffer)>(eglGetProcAddress("eglQueryWaylandBufferWL"));
            return f;
        }();
        return functions;
    }
};

} // namespace KWin
