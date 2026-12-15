/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "smechdapter_backend.h"

#include "core/gpumanager.h"
#include "core/renderdevice.h"
#include "opengl/egldisplay.h"
#include "smechdapter_egl_backend.h"
#include "smechdapter_hybris.h"
#include "smechdapter_logging.h"
#include "smechdapter_output.h"

#include <epoxy/egl.h>

#include <cstdlib>

namespace KWin
{

SmechdapterBackend::SmechdapterBackend(QObject *parent)
    : OutputBackend(parent)
{
}

SmechdapterBackend::~SmechdapterBackend()
{
    if (m_output) {
        m_output->unref();
    }
}

bool SmechdapterBackend::initialize()
{
    m_hybris = SmechdapterHybris::create();
    if (!m_hybris) {
        qCWarning(KWIN_SMECHDAPTER) << "Could not bring up the libhybris display";
        return false;
    }

    // libhybris' EGL picks its platform from this variable when it is first used. The process also has
    // to load libhybris' libEGL/libGLESv2 (LD_LIBRARY_PATH=/usr/lib64/libhybris-gl), not libglvnd's.
    setenv("EGL_PLATFORM", "hwcomposer", 0);

    // KWin normally finds its render devices through DRM. There is none here, so wrap the Android
    // EGL display in a RenderDevice (core patch) and register it ourselves.
    auto eglDisplay = EglDisplay::create(eglGetDisplay(EGL_DEFAULT_DISPLAY), nullptr);
    if (!eglDisplay) {
        qCWarning(KWIN_SMECHDAPTER) << "libhybris EGL display could not be initialized";
        return false;
    }
    GpuManager::self()->addDevice(std::make_unique<RenderDevice>(std::move(eglDisplay), QStringLiteral("libhybris")));

    m_output = new SmechdapterOutput(this);
    m_output->init(m_hybris->pixelSize(), m_hybris->physicalSizeInMM(), m_hybris->refreshRateMilliHz());
    m_output->startVsync();
    Q_EMIT outputAdded(m_output);
    Q_EMIT outputsQueried();
    return true;
}

QList<CompositingType> SmechdapterBackend::supportedCompositors() const
{
    return {OpenGLCompositing};
}

std::unique_ptr<EglBackend> SmechdapterBackend::createOpenGLBackend(RenderDevice *renderDevice)
{
    return std::make_unique<SmechdapterEglBackend>(this, renderDevice);
}

QList<BackendOutput *> SmechdapterBackend::outputs() const
{
    return m_output ? QList<BackendOutput *>{m_output} : QList<BackendOutput *>{};
}

SmechdapterHybris *SmechdapterBackend::hybris() const
{
    return m_hybris.get();
}

} // namespace KWin

#include "moc_smechdapter_backend.cpp"
