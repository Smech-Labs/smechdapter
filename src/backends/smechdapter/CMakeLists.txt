# SPDX-FileCopyrightText: 2026 Smech <smech@smech.xyz>
# SPDX-License-Identifier: GPL-2.0-or-later
target_sources(kwin PRIVATE
    smechdapter_backend.cpp
    smechdapter_buffer.cpp
    smechdapter_egl_backend.cpp
    smechdapter_hybris.cpp
    smechdapter_logging.cpp
    smechdapter_output.cpp
)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HYBRIS_HWC2 REQUIRED IMPORTED_TARGET GLOBAL libhwc2 hwcomposer-egl hybris-egl-platform)
target_link_libraries(kwin PRIVATE PkgConfig::HYBRIS_HWC2)
