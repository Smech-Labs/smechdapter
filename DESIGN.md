# smechdapter

KWin output backend for Android-vendor devices that run through libhybris (first target:
Galaxy Tab A7 Lite, SM-T220). GPL-2.0-or-later, same as KWin. Pinned to KWin 6.8.4 (Fedora
Rawhide at the time of writing).

## Status

Compiles into KWin 6.8.4 (`libkwin` and `kwin_wayland`, x86_64, against the libhybris headers).
Never run on a device. Stages 1 to 3 below are written; stages 4 and 5 are not. The remaining
`TODO(smechdapter-N)` markers are small (HWC2 vsync, dpi-derived scale).

## Layout

    src/backends/smechdapter/   new backend, copied in as src/backends/smechdapter of KWin
    patches/                    changes to KWin core (not written yet, see below)

## Stages

1. `smechdapter_hybris.cpp`: use the glibc-side HWC2 path in the pinned libhybris
   snapshot's `hybris/tests/test_common.cpp` (used by `test_glesv2` and
   `test_glesv3`) for display size/dpi/vsync, native window, and power.
   `compat/hwc2/tests/direct_hwc2_test.cpp` is the Android-side cross-check;
   the pinned tarball has no `test_hwcomposer2.cpp`.
2. `smechdapter_egl_backend.cpp`: window surface through libhybris EGL (private GL
   directory /usr/lib64/libhybris-gl, selected with LD_LIBRARY_PATH), KWin renders into an offscreen
   texture, endFrame() blits it to the window and swaps.
3. Output: dpi-derived scale, HWC2 vsync callback instead of the timer, rotation.
4. Input (libinput over the kernel event devices) and a session without logind.
5. Client buffers: libhybris binds `android_wlegl` with `eglBindWaylandDisplayWL`; `SmechdapterWaylandBuffer` wraps those `wl_buffer`s and KWin imports them as `EGL_WAYLAND_BUFFER_WL` images.

## Known problems in KWin 6.8 that need a core patch

1. `RenderDevice` has only two constructors: DRM device or udmabuf. Both are built on a DRM/GBM
   device id. Needs a third one that takes an existing EGLDisplay and has no allocator.
2. `EglDisplay` reads extensions such as EGL_EXT_image_dma_buf_import and builds its list of
   importable DRM formats from them. libhybris EGL has none of that.
3. `EglBackend::initClientExtensions()` requires EGL_EXT_platform_base and EGL_KHR_platform_gbm.
4. `GpuManager` decides which RenderDevice a backend gets. It has to learn about a "no DRM"
   device.
5. Client buffers: Wayland clients normally share dma-bufs. Without dma-buf import only wl_shm
   buffers and the libhybris wayland-egl path (eglBindWaylandDisplayWL) work. Clients that
   render on the GPU need the second one, otherwise they fall back to software copies.

Items 1 to 4 are one patch. Item 5 decides whether this is usable on a phone or only a demo.

## Wiring into KWin (not done yet)

- `src/backends/CMakeLists.txt`: `add_subdirectory(smechdapter)`
- `src/main_wayland.cpp`: add a `--smechdapter` option and a `BackendType::Smechdapter` case that does
  `a.setOutputBackend(std::make_unique<KWin::SmechdapterBackend>())`, like the virtual backend.
