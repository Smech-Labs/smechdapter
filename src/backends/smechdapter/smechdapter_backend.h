/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later
    Based on the virtual backend: SPDX-FileCopyrightText: 2015 Martin Gräßlin <mgraesslin@kde.org>
*/
#pragma once

#include "core/backendoutput.h"
#include "core/outputbackend.h"

#include <memory>

namespace KWin
{

class SmechdapterHybris;
class SmechdapterOutput;

/**
 * Output backend for Android-vendor devices that run through libhybris.
 * One built-in display, rendered to an HWC2 native window.
 */
class KWIN_EXPORT SmechdapterBackend : public OutputBackend
{
    Q_OBJECT

public:
    explicit SmechdapterBackend(QObject *parent = nullptr);
    ~SmechdapterBackend() override;

    bool initialize() override;

    std::unique_ptr<EglBackend> createOpenGLBackend(RenderDevice *renderDevice) override;

    QList<BackendOutput *> outputs() const override;
    QList<CompositingType> supportedCompositors() const override;

    SmechdapterHybris *hybris() const;

private:
    std::unique_ptr<SmechdapterHybris> m_hybris;
    SmechdapterOutput *m_output = nullptr;
};

} // namespace KWin
