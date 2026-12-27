// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_LUMACROP_H
#define CHIAKI_GUI_LUMACROP_H

#include <libplacebo/shaders/custom.h>

/**
 * Removes the lines that decoders add below the picture: with Direct3D 11, H.265 at 1080p comes in
 * textures of 1152 lines. An mpv upscaler gives the whole texture the size of the window, so the
 * picture came out smaller than the window and libplacebo stretched it again, with its slowest filter.
 *
 * It goes before the upscaler in the list of hooks. It does nothing if there are no such lines.
 */
extern const struct pl_hook luma_crop_hook;

#endif
