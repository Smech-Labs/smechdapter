# smechdapter

A KWin output backend for Android-vendor devices that run through
[libhybris](https://github.com/libhybris/libhybris). It lets KWin (Plasma Mobile's compositor) draw
on the display through the vendor's own GPU driver and HWC2 composer, with no DRM/KMS and no software
rendering.

First target: Samsung Galaxy Tab A7 Lite (SM-T220, MediaTek, Android 12 vendor image) running
Fedora Rawhide. Pinned to **KWin 6.8.4**.

## Status: early, untested on hardware

| Part | State |
| --- | --- |
| Compiles into KWin 6.8.4 (`libkwin`, `kwin_wayland --smechdapter`) | yes, checked on x86_64 against libhybris headers |
| HWC2 display bring-up, power, size, refresh rate, DPI-derived scale | written, never run |
| EGL window surface + blit to the HWC2 window | written, never run |
| HWC2 vsync driving KWin's render loop (with a fallback timer) | written, never run |
| GPU Wayland clients through libhybris' `android_wlegl` (`eglBindWaylandDisplayWL`, `EGL_WAYLAND_BUFFER_WL` import) | written, never run |
| Fedora aarch64 package | submitted to COPR [smech/hybris](https://copr.fedorainfracloud.org/coprs/smech/hybris/), result not yet checked |
| Touch and key input | not done (no-op session, no input backend) |
| Run on a real device | not done |

Do not expect a working desktop from this yet.

## What is in here

- `src/backends/smechdapter/`: the new backend (copied to `src/backends/smechdapter/` in KWin).
- `patches/smechdapter-kwin-6.8.4.patch`: everything as one patch against the KWin 6.8.4 tag: the new
  backend plus the changes to KWin itself. `git apply` it, nothing else to copy.
- `packaging/kwin.spec.diff`: the change to Fedora's `kwin.spec` that the COPR build uses.
- `DESIGN.md`: how it works and what is still open.

### Changes to KWin itself

- `RenderDevice`: a constructor that wraps an existing EGL display (KWin 6.8 otherwise needs a DRM/GBM device), and a null-safe `allocator()`.
- `GraphicsBuffer::waylandEglResource()`, used by `EglDisplay::importBufferAsImage()` (`EGL_WAYLAND_BUFFER_WL`) and by the OpenGL texture code, so libhybris buffers can be sampled.
- `Display::setBufferResolver()`, a hook so a backend can turn its own `wl_buffer`s into `GraphicsBuffer`s.
- `--smechdapter` command-line option and the CMake line.

## Building

1. Install libhybris and its headers. Packages for Fedora aarch64 (and the specs) are in the COPR
   [smech/hybris](https://copr.fedorainfracloud.org/coprs/smech/hybris/).
2. Get KWin 6.8.4, `git apply patches/smechdapter-kwin-6.8.4.patch`, and build as usual.
3. Run with libhybris' EGL instead of libglvnd's:

       LD_LIBRARY_PATH=/usr/lib64/libhybris-gl kwin_wayland --smechdapter

   The backend sets `EGL_PLATFORM=hwcomposer` itself if it is not set.

## Needs from the vendor EGL driver

`EGL_KHR_no_config_context` and `EGL_KHR_surfaceless_context`, because KWin creates its contexts that
way. If a driver lacks them, the backend fails at startup with a message and needs a small patch.
For GPU clients it also needs `EGL_WL_bind_wayland_display`; without it only `wl_shm` clients work.

## Known gaps

- No input yet: touch and keys need a libinput backend and a session.
- The GPU client path assumes RGBA buffers sample as `GL_TEXTURE_2D`; YUV buffers (video) would need `GL_TEXTURE_EXTERNAL_OES`.
- No zero-copy path for KWin's own windows beyond the single blit.

## License

GPL-2.0-or-later, the same as KWin. The HWC2 bring-up follows libhybris' test code (Apache-2.0).
The backend is based on KWin's `virtual` backend.

Written with help from Claude (Anthropic); every change is reviewed and run by a person before it is trusted.
