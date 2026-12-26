// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_VELOXSR_H
#define CHIAKI_GUI_VELOXSR_H

#include "computesteps.h"

#include <QString>

#include <memory>
#include <vector>

/**
 * The upscaler of the Quality profile: a small network made for this, that doubles the size of the
 * picture and cleans what the compression of the stream leaves around the edges.
 *
 * It has to fit in the time that an integrated card has for a 4K picture at 60 fps, so it works on
 * blocks of 2x2 pixels: a quarter of the reads and writes of a network that works on single ones. Its
 * weights are in gui/res/shaders/VeloxSR.txt, and scripts/upscaler has the program that makes them.
 *
 * The colours come at half the size of the luma. Instead of filtering them alone, this finds how they
 * follow the luma around each of their pixels and applies that to the large luma. It takes less time
 * and the colours change where the edges are.
 *
 * Use it from the render thread only.
 */
class VeloxSr
{
	public:
		/**
		 * @param network text with the weights
		 * @param half_floats whether the card has 16 bit arithmetic
		 * @return null if the card can't do it or the text isn't right
		 */
		static std::unique_ptr<VeloxSr> Create(pl_gpu gpu, const QString &network, bool half_floats);
		~VeloxSr();

		VeloxSr(const VeloxSr &) = delete;
		VeloxSr &operator=(const VeloxSr &) = delete;

		const struct pl_hook *Hook() const { return &hook; }
		/// Whether it couldn't be drawn. libplacebo doesn't try a hook that failed again.
		bool Failed() const { return failed; }
		/// From 0 to 1, as part of the last step. No other hook can work on the luma after this one.
		void SetSharpness(float strength) { sharpness = strength; }

	private:
		VeloxSr() = default;
		static struct pl_hook_res Draw(void *priv, const struct pl_hook_params *params);
		bool DrawLuma(const struct pl_hook_params *params, struct pl_hook_res *res);
		bool DrawColours(const struct pl_hook_params *params, struct pl_hook_res *res);
		pl_shader Shown(const struct pl_hook_params *params, const pl_rect2df *colours);

		pl_gpu gpu = nullptr;
		struct pl_hook hook = {};
		bool failed = false;
		float sharpness = 0.0f;

		ComputeSteps::Arithmetic arithmetic;
		std::vector<ComputeSteps::Step> steps; // From the luma to the first maps, between maps, and to the large luma
		ComputeSteps::Step gathered_step;
		ComputeSteps::Step followed_step;

		int groups = 0; // Of four maps
		pl_fmt maps_format = nullptr;
		pl_fmt luma_format = nullptr;
		std::vector<pl_tex> maps[2];
		pl_tex doubled = nullptr;
		pl_tex fitted = nullptr;
		pl_tex gathered = nullptr;
		pl_tex followed = nullptr;

		// What the colours need from the luma of the same picture
		struct
		{
			pl_tex small = nullptr;
			pl_rect2df small_rect = {};
			float scale = 1.0f;
			pl_tex large = nullptr;
			pl_rect2df large_rect = {};
			int width = 0;
			int height = 0;
		} luma;
};

#endif
