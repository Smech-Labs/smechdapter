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
#include "utils/vsyncsource.h"

namespace KWin
{

SmechdapterOutput::SmechdapterOutput(SmechdapterBackend *backend)
    : BackendOutput()
    , m_backend(backend)
    , m_vsyncMonitor(std::make_unique<VsyncSource>())
{
    // TODO(smechdapter-3): replace the timer based VsyncSource with the HWC2 vsync callback.
    connect(m_vsyncMonitor.get(), &VsyncSource::vblankOccurred, this, &SmechdapterOutput::vblank);
}

SmechdapterOutput::~SmechdapterOutput() = default;

void SmechdapterOutput::init(const QSize &pixelSize, const QSize &physicalSizeInMM, int refreshMilliHz)
{
    setInformation(Information{
        .name = QStringLiteral("HWC-1"),
        .physicalSize = physicalSizeInMM,
        .capabilities = Capability::Disable,
        .internal = true,
    });

    auto mode = std::make_shared<OutputMode>(OutputModeline(pixelSize, refreshMilliHz, OutputModeline::Flag::Preferred));
    m_renderLoop->setRefreshRate(refreshMilliHz);
    m_vsyncMonitor->setRefreshRate(refreshMilliHz);
    setState(State{
        .scale = 1.5, // TODO(smechdapter-3): derive from the HWC2 dpi
        .modes = {mode},
        .currentMode = mode,
        .scaleSetting = 1.5,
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
        m_vsyncMonitor->arm(m_frame->targetPageflipTime().time_since_epoch());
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
