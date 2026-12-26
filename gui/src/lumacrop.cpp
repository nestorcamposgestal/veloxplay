// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "lumacrop.h"

#include <cmath>

#include <libplacebo/dispatch.h>

static struct pl_hook_res CropLuma(void *, const struct pl_hook_params *params)
{
	struct pl_hook_res res = {};
	const pl_rect2df &rect = params->rect;
	const int width = static_cast<int>(std::lround(rect.x1 - rect.x0)), height = static_cast<int>(std::lround(rect.y1 - rect.y0));
	const bool whole = width >= params->tex->params.w && height >= params->tex->params.h;
	const bool whole_pixels = std::floor(rect.x0) == rect.x0 && std::floor(rect.y0) == rect.y0
		&& rect.x1 - rect.x0 == width && rect.y1 - rect.y0 == height;
	if(whole || !whole_pixels || width <= 0 || height <= 0)
		return res;

	struct pl_shader_desc texture = {};
	texture.desc.name = "luma";
	texture.desc.type = PL_DESC_SAMPLED_TEX;
	texture.binding.object = params->tex;
	const int origin[2] = { static_cast<int>(rect.x0), static_cast<int>(rect.y0) };
	struct pl_shader_var variable = {};
	variable.var = pl_var_ivec2("origin");
	variable.data = origin;
	struct pl_custom_shader custom = {};
	custom.description = "cropping";
	custom.body = "color = texelFetch(luma, origin + ivec2(gl_FragCoord.xy), 0);\n";
	custom.output = PL_SHADER_SIG_COLOR;
	custom.descriptors = &texture;
	custom.num_descriptors = 1;
	custom.variables = &variable;
	custom.num_variables = 1;
	custom.output_w = width;
	custom.output_h = height;
	pl_shader shader = pl_dispatch_begin(params->dispatch);
	if(!pl_shader_custom(shader, &custom))
	{
		pl_dispatch_abort(params->dispatch, &shader);
		res.failed = true;
		return res;
	}
	res.output = PL_HOOK_SIG_COLOR;
	res.sh = shader;
	res.repr = params->repr;
	res.color = params->color;
	res.components = params->components;
	res.rect = { 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height) };
	return res;
}

static struct pl_hook LumaCropHook()
{
	struct pl_hook hook = {};
	hook.stages = PL_HOOK_LUMA_INPUT;
	hook.input = PL_HOOK_SIG_TEX;
	hook.hook = CropLuma;
	hook.signature = 0x1c0d3a5e9b7f2461;
	return hook;
}

const struct pl_hook luma_crop_hook = LumaCropHook();
