/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "smechdapter_output.h"
#include "smechdapter_backend.h"
#include "smechdapter_hybris.h"

#include "core/outputconfiguration.h"
#include "core/outputlayer.h"
#include "core/renderbackend.h"
#include "core/renderloop.h"

#include <QMetaObject>

#include <cmath>

namespace KWin
{

SmechdapterOutput::SmechdapterOutput(SmechdapterBackend *backend)
    : BackendOutput()
    , m_backend(backend)
{
    // If HWC2 never delivers the vsync event (display off, driver hiccup), finish the frame anyway
    // so the render loop does not stall.
    m_fallbackTimer.setSingleShot(true);
    connect(&m_fallbackTimer, &QTimer::timeout, this, [this]() {
        vblank(std::chrono::steady_clock::now().time_since_epoch());
    });
}

SmechdapterOutput::~SmechdapterOutput()
{
    if (auto hybris = m_backend->hybris()) {
        hybris->setVsyncCallback(nullptr);
    }
}

void SmechdapterOutput::startVsync()
{
    // The callback runs on a libhybris binder thread, so hop to the main thread.
    m_backend->hybris()->setVsyncCallback([this](std::chrono::nanoseconds timestamp) {
        QMetaObject::invokeMethod(this, [this, timestamp]() {
            vblank(timestamp);
        }, Qt::QueuedConnection);
    });
}

void SmechdapterOutput::init(const QSize &pixelSize, const QSize &physicalSizeInMM, int refreshMilliHz)
{
    // Scale from the physical density, rounded to quarter steps. Falls back to 1 if the HAL gave no size.
    qreal scale = 1.0;
    if (physicalSizeInMM.width() > 0) {
        const double dpi = pixelSize.width() / (physicalSizeInMM.width() / 25.4);
        scale = std::clamp(std::round(dpi / 96.0 * 4.0) / 4.0, 1.0, 3.0);
    }

    setInformation(Information{
        .name = QStringLiteral("HWC-1"),
        .physicalSize = physicalSizeInMM,
        .capabilities = Capability::Disable,
        .internal = true,
    });

    auto mode = std::make_shared<OutputMode>(OutputModeline(pixelSize, refreshMilliHz, OutputModeline::Flag::Preferred));
    m_renderLoop->setRefreshRate(refreshMilliHz);
    m_fallbackTimer.setInterval(std::max(50, 3 * 1000000 / std::max(1, refreshMilliHz)));
    setState(State{
        .scale = scale,
        .modes = {mode},
        .currentMode = mode,
        .scaleSetting = scale,
    });
}

std::expected<void, OutputError> SmechdapterOutput::testPresentation(const std::shared_ptr<OutputFrame> &frame)
{
    return {};
}

std::expected<void, OutputError> SmechdapterOutput::present(const QList<OutputLayer *> &layersToUpdate, const std::shared_ptr<OutputFrame> &frame)
{
    m_frame = frame;
    if (m_frame) {
        // Vsync events cost power, so only listen while a frame is waiting to be reported as presented.
        m_backend->hybris()->setVsyncEnabled(true);
        m_fallbackTimer.start();
    }
    return {};
}

void SmechdapterOutput::applyChanges(const OutputConfiguration &config)
{
    auto props = config.constChangeSet(this);
    if (!props) {
        return;
    }
    Q_EMIT aboutToChange(props.get());

    State next = m_state;
    next.enabled = props->enabled.value_or(m_state.enabled);
    next.transform = props->transform.value_or(m_state.transform);
    next.position = props->pos.value_or(m_state.position);
    next.scale = props->scale.value_or(m_state.scale);
    next.scaleSetting = props->scaleSetting.value_or(m_state.scaleSetting);
    next.uuid = props->uuid.value_or(m_state.uuid);
    next.priority = props->priority.value_or(m_state.priority);
    next.dpmsMode = props->dpmsMode.value_or(next.dpmsMode);
    setState(next);

    if (auto hybris = m_backend->hybris()) {
        hybris->setPower(next.enabled && next.dpmsMode == DpmsMode::On);
    }
    Q_EMIT changed();
}

void SmechdapterOutput::vblank(std::chrono::nanoseconds timestamp)
{
    if (m_frame) {
        m_fallbackTimer.stop();
        m_backend->hybris()->setVsyncEnabled(false);
        m_frame->presented(timestamp, PresentationMode::VSync);
        m_frame.reset();
    }
}

void SmechdapterOutput::setOutputLayer(std::unique_ptr<OutputLayer> &&layer)
{
    m_layer = std::move(layer);
}

OutputLayer *SmechdapterOutput::outputLayer() const
{
    return m_layer.get();
}

} // namespace KWin

#include "moc_smechdapter_output.cpp"
