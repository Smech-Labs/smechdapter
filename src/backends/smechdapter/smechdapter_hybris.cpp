/*
    SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
    SPDX-License-Identifier: GPL-2.0-or-later

    The HWC2 bring-up follows libhybris' own hybris/tests/test_common.cpp
    (create_hwcomposer2_window() and HWComposer2::present()), Apache-2.0,
    SPDX-FileCopyrightText: libhybris contributors.
*/
#include "smechdapter_hybris.h"
#include "smechdapter_logging.h"

#include <hwcomposer_window.h>
#include <hybris/hwc2/hwc2_compatibility_layer.h>

#include <unistd.h>

#include <mutex>

namespace KWin
{

namespace
{

hwc2_compat_device_t *s_device = nullptr;

std::mutex s_vsyncMutex;
std::function<void(std::chrono::nanoseconds)> s_vsyncCallback;

void onVsyncReceived(HWC2EventListener *, int32_t, hwc2_display_t, int64_t timestamp)
{
    std::lock_guard<std::mutex> lock(s_vsyncMutex);
    if (s_vsyncCallback) {
        s_vsyncCallback(std::chrono::nanoseconds(timestamp));
    }
}

void onHotplugReceived(HWC2EventListener *, int32_t, hwc2_display_t display, bool connected, bool)
{
    hwc2_compat_device_on_hotplug(s_device, display, connected);
}

void onRefreshReceived(HWC2EventListener *, int32_t, hwc2_display_t)
{
}

HWC2EventListener s_listener = {
    &onVsyncReceived,
    &onHotplugReceived,
    &onRefreshReceived,
};

/**
 * Native window whose finished buffers go to HWC2 as the client target, one layer, no overlays.
 * Same logic as HWComposer2 in libhybris' tests.
 */
class SmechWindow : public HWComposerNativeWindow
{
public:
    SmechWindow(unsigned int width, unsigned int height, unsigned int format,
                hwc2_compat_display_t *display, hwc2_compat_layer_t *layer)
        : HWComposerNativeWindow(width, height, format)
        , m_display(display)
        , m_layer(layer)
    {
    }

    ~SmechWindow() override
    {
        if (m_lastBuffer) {
            m_lastBuffer->common.decRef(&m_lastBuffer->common);
        }
    }

protected:
    void present(HWComposerNativeWindowBuffer *buffer) override
    {
        uint32_t numTypes = 0;
        uint32_t numRequests = 0;
        hwc2_error_t error = hwc2_compat_display_validate(m_display, &numTypes, &numRequests);
        if (error != HWC2_ERROR_NONE && error != HWC2_ERROR_HAS_CHANGES) {
            qCWarning(KWIN_SMECHDAPTER, "HWC2 validate failed: %d", int(error));
            return;
        }
        if (numTypes || numRequests) {
            qCWarning(KWIN_SMECHDAPTER, "HWC2 validate wants changes (%u types, %u requests)", numTypes, numRequests);
            return;
        }
        error = hwc2_compat_display_accept_changes(m_display);
        if (error != HWC2_ERROR_NONE) {
            qCWarning(KWIN_SMECHDAPTER, "HWC2 acceptChanges failed: %d", int(error));
            return;
        }

        hwc2_compat_display_set_client_target(m_display, /* slot */ 0, buffer, getFenceBufferFd(buffer), HAL_DATASPACE_UNKNOWN);

        int presentFence = -1;
        hwc2_compat_display_present(m_display, &presentFence);

        hwc2_compat_out_fences_t *fences = nullptr;
        error = hwc2_compat_display_get_release_fences(m_display, &fences);
        if (error != HWC2_ERROR_NONE) {
            qCWarning(KWIN_SMECHDAPTER, "HWC2 getReleaseFences failed: %d", int(error));
            return;
        }
        setFenceBufferFd(buffer, hwc2_compat_out_fences_get_fence(fences, m_layer));
        hwc2_compat_out_fences_destroy(fences);

        // The present fence of frame n also means the buffer of frame n-1 is free.
        if (m_lastBuffer) {
            const int oldFence = getFenceBufferFd(m_lastBuffer);
            if (oldFence != -1) {
                close(oldFence);
            }
            setFenceBufferFd(m_lastBuffer, presentFence);
            m_lastBuffer->common.decRef(&m_lastBuffer->common);
        } else if (presentFence != -1) {
            close(presentFence);
        }

        m_lastBuffer = buffer;
        m_lastBuffer->common.incRef(&m_lastBuffer->common);
    }

private:
    hwc2_compat_display_t *m_display;
    hwc2_compat_layer_t *m_layer;
    HWComposerNativeWindowBuffer *m_lastBuffer = nullptr;
};

} // namespace

struct SmechdapterHybris::Private
{
    hwc2_compat_display_t *display = nullptr;
    hwc2_compat_layer_t *layer = nullptr;
    std::unique_ptr<SmechWindow> window;
    QSize pixelSize;
    QSize physicalSizeMM;
    int refreshMilliHz = 60000;
};

SmechdapterHybris::SmechdapterHybris()
    : d(std::make_unique<Private>())
{
}

SmechdapterHybris::~SmechdapterHybris()
{
    {
        std::lock_guard<std::mutex> lock(s_vsyncMutex);
        s_vsyncCallback = nullptr;
    }
    if (d->display) {
        hwc2_compat_display_set_vsync_enabled(d->display, HWC2_VSYNC_DISABLE);
    }
    d->window.reset();
}

std::unique_ptr<SmechdapterHybris> SmechdapterHybris::create()
{
    std::unique_ptr<SmechdapterHybris> h(new SmechdapterHybris);

    s_device = hwc2_compat_device_new(false);
    if (!s_device) {
        qCWarning(KWIN_SMECHDAPTER, "hwc2_compat_device_new() failed");
        return nullptr;
    }
    hwc2_compat_device_register_callback(s_device, &s_listener, /* composerSequenceId */ 0);

    for (int i = 0; i < 5 * 1000 && !h->d->display; ++i) {
        h->d->display = hwc2_compat_device_get_display_by_id(s_device, 0);
        if (!h->d->display) {
            usleep(1000);
        }
    }
    if (!h->d->display) {
        qCWarning(KWIN_SMECHDAPTER, "No primary HWC2 display after 5 s");
        return nullptr;
    }

    hwc2_compat_display_set_power_mode(h->d->display, HWC2_POWER_MODE_ON);

    HWC2DisplayConfig *config = hwc2_compat_display_get_active_config(h->d->display);
    if (!config) {
        qCWarning(KWIN_SMECHDAPTER, "No active HWC2 display config");
        return nullptr;
    }

    h->d->pixelSize = QSize(config->width, config->height);
    if (config->vsyncPeriod > 0) {
        h->d->refreshMilliHz = int(1e12 / double(config->vsyncPeriod));
    }
    // dpiX/dpiY are reported as dots per 1000 inches by some HALs and as dots per inch by others.
    double dpiX = config->dpiX;
    double dpiY = config->dpiY;
    if (dpiX > 1000) {
        dpiX /= 1000;
    }
    if (dpiY > 1000) {
        dpiY /= 1000;
    }
    if (dpiX > 0 && dpiY > 0) {
        h->d->physicalSizeMM = QSize(int(config->width / dpiX * 25.4), int(config->height / dpiY * 25.4));
    }

    h->d->layer = hwc2_compat_display_create_layer(h->d->display);
    hwc2_compat_layer_set_composition_type(h->d->layer, HWC2_COMPOSITION_CLIENT);
    hwc2_compat_layer_set_blend_mode(h->d->layer, HWC2_BLEND_MODE_NONE);
    hwc2_compat_layer_set_source_crop(h->d->layer, 0.0f, 0.0f, config->width, config->height);
    hwc2_compat_layer_set_display_frame(h->d->layer, 0, 0, config->width, config->height);
    hwc2_compat_layer_set_visible_region(h->d->layer, 0, 0, config->width, config->height);

    h->d->window = std::make_unique<SmechWindow>(config->width, config->height, HAL_PIXEL_FORMAT_RGBA_8888, h->d->display, h->d->layer);

    qCInfo(KWIN_SMECHDAPTER) << "HWC2 display" << h->d->pixelSize << "at" << h->d->refreshMilliHz / 1000.0 << "Hz, physical" << h->d->physicalSizeMM << "mm";
    return h;
}

QSize SmechdapterHybris::pixelSize() const
{
    return d->pixelSize;
}

QSize SmechdapterHybris::physicalSizeInMM() const
{
    return d->physicalSizeMM;
}

int SmechdapterHybris::refreshRateMilliHz() const
{
    return d->refreshMilliHz;
}

void *SmechdapterHybris::nativeWindow() const
{
    return static_cast<ANativeWindow *>(d->window.get());
}

void SmechdapterHybris::setPower(bool on)
{
    hwc2_compat_display_set_power_mode(d->display, on ? HWC2_POWER_MODE_ON : HWC2_POWER_MODE_OFF);
}

void SmechdapterHybris::setVsyncCallback(std::function<void(std::chrono::nanoseconds)> callback)
{
    std::lock_guard<std::mutex> lock(s_vsyncMutex);
    s_vsyncCallback = std::move(callback);
}

void SmechdapterHybris::setVsyncEnabled(bool enabled)
{
    hwc2_compat_display_set_vsync_enabled(d->display, enabled ? HWC2_VSYNC_ENABLE : HWC2_VSYNC_DISABLE);
}

} // namespace KWin
