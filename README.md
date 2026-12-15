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
| HWC2 display bring-up (`smechdapter_hybris.cpp`) | written from libhybris' `test_common.cpp`, never run |
| EGL window surface + blit to the HWC2 window | written, never run |
| Display power, refresh rate, size and DPI from HWC2 | written, never run |
| HWC2 vsync driving KWin's render loop | not done (timer based for now) |
| Touch and key input | not done (no-op session, no input backend) |
| GPU-accelerated Wayland clients | not done, see below |
| Run on a real device | not done |

Do not expect a working desktop from this yet.

## What is in here

- `src/backends/smechdapter/`: the new backend. Copy it to `src/backends/smechdapter/` in a KWin 6.8.4 tree.
- `patches/0001-smechdapter-core-and-wiring.patch`: the changes to KWin itself. A new `RenderDevice`
  constructor that wraps an existing EGL display (KWin 6.8 otherwise needs a DRM/GBM render device),
  a null-safe `allocator()`, the `add_subdirectory` line and the `--smechdapter` command-line option.
- `DESIGN.md`: how it works and what is still open.

## Building

1. Install libhybris and its headers. Packages for Fedora aarch64 (and the specs) are in the COPR
   [smech/hybris](https://copr.fedorainfracloud.org/coprs/smech/hybris/).
2. Get KWin 6.8.4, apply the patch, copy the backend in, and build as usual.
3. Run with libhybris' EGL instead of libglvnd's:

       LD_LIBRARY_PATH=/usr/lib64/libhybris-gl kwin_wayland --smechdapter

   The backend sets `EGL_PLATFORM=hwcomposer` itself if it is not set.

## Needs from the vendor EGL driver

`EGL_KHR_no_config_context` and `EGL_KHR_surfaceless_context`, because KWin creates its contexts that
way. If a driver lacks them, the backend fails at startup with a message and needs a small patch.

## The open problem: GPU clients

Wayland clients normally share GPU buffers with KWin through dma-buf. libhybris' EGL has no dma-buf
import, so only `wl_shm` buffers work today, and those are copied by the CPU. Making GPU clients fast
means going through the libhybris Wayland-EGL path (`eglBindWaylandDisplayWL`). That decides whether
this is usable on a phone, and it is the next big piece of work.

## License

GPL-2.0-or-later, the same as KWin. The HWC2 bring-up follows libhybris' test code (Apache-2.0).
The backend is based on KWin's `virtual` backend.

Written with help from Claude (Anthropic); every change is reviewed and run by a person before it is trusted.
