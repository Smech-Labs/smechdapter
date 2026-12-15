/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
    Based on the virtual backend: SPDX-FileCopyrightText: 2018 Roman Gilg <subdiff@gmail.com>
*/
#pragma once

#include "core/backendoutput.h"

#include <QTimer>

#include <memory>

namespace KWin
{

class OutputFrame;
class SmechdapterBackend;

class SmechdapterOutput : public BackendOutput
{
    Q_OBJECT

public:
    explicit SmechdapterOutput(SmechdapterBackend *backend);
    ~SmechdapterOutput() override;

    void init(const QSize &pixelSize, const QSize &physicalSizeInMM, int refreshMilliHz);

    std::expected<void, OutputError> testPresentation(const std::shared_ptr<OutputFrame> &frame) override;
    std::expected<void, OutputError> present(const QList<OutputLayer *> &layersToUpdate, const std::shared_ptr<OutputFrame> &frame) override;
    void applyChanges(const OutputConfiguration &config) override;

    void setOutputLayer(std::unique_ptr<OutputLayer> &&layer);
    OutputLayer *outputLayer() const;

    /** Starts listening to the HWC2 vsync events. Call once the backend owns a libhybris display. */
    void startVsync();

private:
    void vblank(std::chrono::nanoseconds timestamp);

    SmechdapterBackend *m_backend;
    std::unique_ptr<OutputLayer> m_layer;
    QTimer m_fallbackTimer;
    std::shared_ptr<OutputFrame> m_frame;
};

} // namespace KWin
