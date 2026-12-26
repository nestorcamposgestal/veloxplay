// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "fsrcnnx.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>

using namespace ComputeSteps;

namespace
{
constexpr int LAYERS = 13;

std::vector<double> Numbers(const QString &list)
{
	std::vector<double> numbers;
	for(const QString &number : list.split(QLatin1Char(',')))
		numbers.push_back(number.toDouble());
	return numbers;
}

std::vector<Layer> ReadLayers(const QString &shader)
{
	static const QRegularExpression bias(QStringLiteral(R"(^vec4 res = vec4\((.*)\);)"));
	static const QRegularExpression term(QStringLiteral(
		R"(^res \+= \w+\((.*)\) \* (?:float\()?(\w+)_texOff\((?:vec2\((-?\d),(-?\d)\)|0)\))"));
	static const QRegularExpression slope(QStringLiteral(R"(^res = max\(.* \+ vec4\((.*)\) \* min\()"));
	std::vector<Layer> layers;
	QString first_input;
	for(const QString &line : shader.split(QLatin1Char('\n')))
	{
		if(auto match = bias.match(line); match.hasMatch())
		{
			layers.push_back({ Numbers(match.captured(1)), {}, {} });
			first_input.clear();
		}
		else if(layers.empty())
			continue;
		else if(match = term.match(line); match.hasMatch())
		{
			if(first_input.isEmpty())
				first_input = match.captured(2);
			layers.back().terms.push_back({ match.captured(2) == first_input ? 0 : 1,
				match.captured(3).toInt(), match.captured(4).toInt(), Numbers(match.captured(1)) });
		}
		else if(match = slope.match(line); match.hasMatch())
			layers.back().slope = Numbers(match.captured(1));
	}
	return layers;
}

// The two that turn the luma into maps, the eight and the two that work on them, and the last one
bool AreExpected(const std::vector<Layer> &layers)
{
	if(layers.size() != LAYERS)
		return false;
	for(int i = 0; i < LAYERS; i++)
	{
		const Layer &layer = layers[i];
		const bool from_luma = i < 2, alone = i == 10 || i == 11;
		if(layer.bias.size() != 4 || layer.slope.size() != (from_luma || i == LAYERS - 1 ? 0 : 4)
			|| layer.terms.size() != (from_luma ? 25 : alone ? 2 : 18))
			return false;
		const int radius = from_luma ? 2 : alone ? 0 : 1;
		for(const Layer::Term &term : layer.terms)
			if(term.weights.size() != (from_luma ? 4 : 16) || std::abs(term.x) > radius || std::abs(term.y) > radius)
				return false;
	}
	return true;
}

// The first layer: a 5x5 sum of the luma. Four pixels see 6x6, which nine gathers read
QString FeaturesBody(const Layer *layers)
{
	QString code = start;
	for(int y = 0; y < 3; y++)
	{
		for(int x = 0; x < 3; x++)
		{
			code += QStringLiteral("V4 g%1%2 = V4(scale * textureGather(luma, (vec2(pos + origin) + vec2(%3.0, %4.0)) * pt));\n")
				.arg(x).arg(y).arg(x * 2 - 1).arg(y * 2 - 1);
		}
	}
	const char *component[2][2] = { { "w", "z" }, { "x", "y" } };
	for(int pixel = 0; pixel < 4; pixel++)
	{
		for(int image = 0; image < 2; image++)
		{
			code += QStringLiteral("{\nV4 sum = %1;\n").arg(Vector(layers[image].bias.data()));
			for(const Layer::Term &term : layers[image].terms)
			{
				const int x = term.x + 2 + pixel % 2, y = term.y + 2 + pixel / 2;
				code += QStringLiteral("sum += %1 * g%2%3.%4;\n").arg(Vector(term.weights.data())).arg(x / 2).arg(y / 2)
					.arg(QLatin1String(component[y % 2][x % 2]));
			}
			code += Store(image, pixel, QStringLiteral("sum")) + QStringLiteral("}\n");
		}
	}
	return code;
}

const QStringList maps_before = {
	QStringLiteral("V4(texelFetch(in0, ivec2(x[%1], y[%2]), 0))"),
	QStringLiteral("V4(texelFetch(in1, ivec2(x[%1], y[%2]), 0))"),
};

QString MappingBody(const Layer *layers)
{
	QString code = WinogradInputs(maps_before, { layers[0], layers[1] });
	for(int image = 0; image < 2; image++)
	{
		code += QStringLiteral("{\n") + WinogradLayer(layers[image], 2, QStringLiteral("sum"));
		for(int pixel = 0; pixel < 4; pixel++)
			code += Store(image, pixel, QStringLiteral("sum%1").arg(pixel));
		code += QStringLiteral("}\n");
	}
	return code;
}

// The last of them, with the layer after it, which mixes the maps of each pixel and adds the first ones
QString MappingAndResidualsBody(const Layer *layers, const Layer *residuals)
{
	QString code = WinogradInputs(maps_before, { layers[0], layers[1] })
		+ WinogradLayer(layers[0], 2, QStringLiteral("a")) + WinogradLayer(layers[1], 2, QStringLiteral("b"));
	for(int pixel = 0; pixel < 4; pixel++)
	{
		for(int image = 0; image < 2; image++)
		{
			code += QStringLiteral("{\nV4 sum = %1 + V4(texelFetch(features%2, %3, 0));\n")
				.arg(Vector(residuals[image].bias.data())).arg(image).arg(Pixel(pixel));
			for(const Layer::Term &term : residuals[image].terms)
				code += Products(QStringLiteral("sum"), term.weights, (term.input ? QStringLiteral("b") : QStringLiteral("a")) + QString::number(pixel));
			code += Slope(QStringLiteral("sum"), residuals[image]) + Store(image, pixel, QStringLiteral("sum")) + QStringLiteral("}\n");
		}
	}
	return code;
}

// Each pixel gives four of the picture that is twice as large
QString DoubledBody(const Layer &layer)
{
	QString code = WinogradInputs(maps_before, { layer }) + WinogradLayer(layer, 2, QStringLiteral("sum"));
	for(int pixel = 0; pixel < 4; pixel++)
		for(int i = 0; i < 4; i++)
			code += QStringLiteral("imageStore(out0, (%1) * 2 + ivec2(%2, %3), vec4(sum%4[%5]));\n")
				.arg(Pixel(pixel)).arg(i / 2).arg(i % 2).arg(pixel).arg(i);
	return code;
}
}

std::unique_ptr<Fsrcnnx> Fsrcnnx::Create(pl_gpu gpu, const QString &shader, bool half_floats)
{
	std::unique_ptr<Fsrcnnx> fsrcnnx(new Fsrcnnx);
	const auto caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE);
	fsrcnnx->gpu = gpu;
	fsrcnnx->maps_format = pl_find_fmt(gpu, PL_FMT_FLOAT, 4, 16, 16, caps);
	fsrcnnx->luma_format = pl_find_fmt(gpu, PL_FMT_FLOAT, 1, 16, 16, caps);
	if(!gpu->glsl.compute || !fsrcnnx->maps_format || !fsrcnnx->luma_format || !fsrcnnx->luma_format->gatherable)
		return nullptr;
	const std::vector<Layer> layers = ReadLayers(shader);
	if(!AreExpected(layers))
		return nullptr;

	fsrcnnx->arithmetic = Arithmetic(half_floats);
	fsrcnnx->features_step = { "FSRCNNX8 features", FeaturesBody(&layers[0]).toUtf8() };
	for(int i = 0; i < 3; i++)
		fsrcnnx->mapping_steps[i] = { "FSRCNNX8 mapping " + QByteArray::number(i + 1), MappingBody(&layers[2 + i * 2]).toUtf8() };
	fsrcnnx->mapping_steps[3] = { "FSRCNNX8 mapping 4, residuals", MappingAndResidualsBody(&layers[8], &layers[10]).toUtf8() };
	fsrcnnx->doubled_step = { "FSRCNNX8 sub-pixels", DoubledBody(layers[12]).toUtf8() };

	fsrcnnx->hook.stages = PL_HOOK_LUMA_INPUT;
	fsrcnnx->hook.input = PL_HOOK_SIG_TEX;
	fsrcnnx->hook.priv = fsrcnnx.get();
	fsrcnnx->hook.hook = Draw;
	fsrcnnx->hook.signature = 0x7655a2c9f3e81d01;
	return fsrcnnx;
}

Fsrcnnx::~Fsrcnnx()
{
	for(pl_tex *texture : { &features[0], &features[1], &maps[0][0], &maps[0][1], &maps[1][0], &maps[1][1], &doubled, &fitted })
		pl_tex_destroy(gpu, texture);
}

struct pl_hook_res Fsrcnnx::Draw(void *priv, const struct pl_hook_params *params)
{
	auto *fsrcnnx = static_cast<Fsrcnnx *>(priv);
	struct pl_hook_res res = {};
	res.failed = !fsrcnnx->Draw(params, &res);
	fsrcnnx->failed = res.failed;
	return res;
}

bool Fsrcnnx::Draw(const struct pl_hook_params *params, struct pl_hook_res *res)
{
	const pl_rect2df &rect = params->rect;
	const Visible visible(rect, params->tex);
	const int width = visible.width, height = visible.height;

	for(pl_tex *texture : { &features[0], &features[1], &maps[0][0], &maps[0][1], &maps[1][0], &maps[1][1] })
		if(!Prepare(gpu, texture, maps_format, width, height))
			return false;
	if(!Prepare(gpu, &doubled, luma_format, width * 2, height * 2))
		return false;

	res->output = PL_HOOK_SIG_TEX;
	res->components = 1;
	res->color = params->color;
	res->repr = params->repr;
	const float scale = pl_color_repr_normalize(&res->repr);
	const float texel[2] = { 1.0f / params->tex->params.w, 1.0f / params->tex->params.h };
	const int origin[2] = { visible.x, visible.y };
	if(!Run(params, arithmetic, features_step, width, height,
		{ Input("luma", params->tex), Output("out0", features[0]), Output("out1", features[1]) },
		{ Variable(pl_var_ivec2("origin"), origin), Variable(pl_var_vec2("pt"), texel), Variable(pl_var_float("scale"), &scale) }))
		return false;

	const int last[2] = { width - 1, height - 1 };
	const std::vector<struct pl_shader_var> variables = { Variable(pl_var_ivec2("last"), last) };
	const pl_tex *in = features;
	for(int i = 0; i < 4; i++)
	{
		const pl_tex *out = maps[i % 2];
		std::vector<struct pl_shader_desc> textures = { Input("in0", in[0]), Input("in1", in[1]), Output("out0", out[0]), Output("out1", out[1]) };
		if(i == 3)
			textures.insert(textures.end(), { Input("features0", features[0]), Input("features1", features[1]) });
		if(!Run(params, arithmetic, mapping_steps[i], width, height, textures, variables))
			return false;
		in = out;
	}
	if(!Run(params, arithmetic, doubled_step, width, height, { Input("in0", in[0]), Input("in1", in[1]), Output("out0", doubled) }, variables))
		return false;
	res->tex = doubled;
	res->rect = { (rect.x0 - origin[0]) * 2, (rect.y0 - origin[1]) * 2, (rect.x1 - origin[0]) * 2, (rect.y1 - origin[1]) * 2 };

	// Its size in the window, when that is up to twice smaller. libplacebo does the rest.
	const int fitted_width = std::abs(params->dst_rect.x1 - params->dst_rect.x0);
	const int fitted_height = std::abs(params->dst_rect.y1 - params->dst_rect.y0);
	const float ratio[2] = { (res->rect.x1 - res->rect.x0) / fitted_width, (res->rect.y1 - res->rect.y0) / fitted_height };
	const bool same_size = ratio[0] == 1.0f && ratio[1] == 1.0f;
	if(!same_size && ratio[0] >= 1.0f && ratio[1] >= 1.0f && ratio[0] < 2.0f && ratio[1] < 2.0f)
	{
		if(!Prepare(gpu, &fitted, luma_format, fitted_width, fitted_height))
			return false;
		if(!Fit(params, arithmetic, doubled, res->rect, fitted))
			return false;
		res->tex = fitted;
		res->rect = { 0.0f, 0.0f, static_cast<float>(fitted_width), static_cast<float>(fitted_height) };
	}
	return true;
}
