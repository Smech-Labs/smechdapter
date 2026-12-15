/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once

#include <QSize>

#include <chrono>
#include <functional>
#include <memory>

namespace KWin
{

/**
 * Thin wrapper around the libhybris hwcomposer (HWC2) display and its native window.
 * All libhybris/Android headers stay inside smechdapter_hybris.cpp so the rest of KWin
 * never sees them.
 */
class SmechdapterHybris
{
public:
    /** Brings up HWC2 and waits up to 5 s for the primary display. Returns nullptr on failure. */
    static std::unique_ptr<SmechdapterHybris> create();
    ~SmechdapterHybris();

    QSize pixelSize() const;
    QSize physicalSizeInMM() const;
    int refreshRateMilliHz() const;

    /** The ANativeWindow* to hand to eglCreateWindowSurface() (as EGLNativeWindowType). */
    void *nativeWindow() const;

    void setPower(bool on);

    /** Called from a libhybris binder thread, not from the Qt main thread. */
    void setVsyncCallback(std::function<void(std::chrono::nanoseconds)> callback);
    void setVsyncEnabled(bool enabled);

private:
    SmechdapterHybris();
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace KWin
