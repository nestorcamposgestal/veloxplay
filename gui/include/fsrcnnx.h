// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_FSRCNNX_H
#define CHIAKI_GUI_FSRCNNX_H

#include "computesteps.h"

#include <QString>

#include <memory>

/**
 * The upscaler of the Quality profile, FSRCNNX_x2_8-0-4-1, as compute shaders.
 *
 * The mpv shader draws every layer of the network in two passes that read the same 18 texels for
 * each pixel, which is far too much for an integrated card. This takes the weights from that shader
 * and gets the same picture with a fraction of the reads and of the arithmetic:
 *  - each step draws the eight maps of a layer at once, four pixels at a time;
 *  - the 3x3 layers use Winograd's method: 16 products where the direct sum has 36;
 *  - only the visible part of the texture is drawn, as decoders add lines below the picture;
 *  - when the window isn't exactly twice the picture, one step gives it its size, instead of two
 *    that filter all the colours again.
 *
 * Use it from the render thread only.
 */
class Fsrcnnx
{
	public:
		/**
		 * @param shader text of the mpv shader
		 * @param half_floats whether the card has 16 bit arithmetic
		 * @return null if the card can't do it or the shader isn't the expected one
		 */
		static std::unique_ptr<Fsrcnnx> Create(pl_gpu gpu, const QString &shader, bool half_floats);
		~Fsrcnnx();

		Fsrcnnx(const Fsrcnnx &) = delete;
		Fsrcnnx &operator=(const Fsrcnnx &) = delete;

		const struct pl_hook *Hook() const { return &hook; }
		/// Whether it couldn't be drawn. libplacebo doesn't try a hook that failed again.
		bool Failed() const { return failed; }

	private:
		Fsrcnnx() = default;
		static struct pl_hook_res Draw(void *priv, const struct pl_hook_params *params);
		bool Draw(const struct pl_hook_params *params, struct pl_hook_res *res);

		pl_gpu gpu = nullptr;
		struct pl_hook hook = {};
		bool failed = false;

		ComputeSteps::Arithmetic arithmetic;
		ComputeSteps::Step features_step;
		ComputeSteps::Step mapping_steps[4];
		ComputeSteps::Step doubled_step;

		pl_fmt maps_format = nullptr;
		pl_fmt luma_format = nullptr;
		pl_tex features[2] = {};
		pl_tex maps[2][2] = {};
		pl_tex doubled = nullptr;
		pl_tex fitted = nullptr;
};

#endif
