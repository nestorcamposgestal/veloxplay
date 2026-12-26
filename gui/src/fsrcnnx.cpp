// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "fsrcnnx.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>

#include <libplacebo/dispatch.h>

namespace
{
constexpr int GROUP = 8; // Threads per side
constexpr int LAYERS = 13;

// Four maps of a layer: the maps before it, at the pixel and around it, each four by a 4x4 matrix
// (by columns), or by a vector where the input is the luma alone
struct Layer
{
	struct Term
	{
		int input;
		int x, y;
		std::vector<double> weights;
	};
	std::vector<double> bias;
	std::vector<double> slope; // Of the values below zero; empty in the layers that leave them as they are
	std::vector<Term> terms;
};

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

QString Vector(const double *values)
{
	QStringList numbers;
	for(int i = 0; i < 4; i++)
		numbers.append(QString::number(values[i], 'g', 9));
	return QStringLiteral("V4(%1)").arg(numbers.join(QLatin1Char(',')));
}

// One product per line, that the compilers turn into one multiply-add each. They need more with a matrix.
QString Products(const QString &sum, const std::vector<double> &weights, const QString &maps)
{
	QString code;
	for(int i = 0; i < 4; i++)
		code += QStringLiteral("%1 += %2 * %3.%4;\n").arg(sum, Vector(&weights[i * 4]), maps, QStringLiteral("xyzw").at(i));
	return code;
}

QString Slope(const QString &name, const Layer &layer)
{
	return QStringLiteral("%1 = max(%1, V4(0.0)) + %2 * min(%1, V4(0.0));\n").arg(name, Vector(layer.slope.data()));
}

// Pixels are numbered 0 to 3: left and right, and below them left and right
QString Pixel(int pixel)
{
	return QStringLiteral("pos + ivec2(%1, %2)").arg(pixel % 2).arg(pixel / 2);
}

QString Store(int image, int pixel, const QString &value)
{
	return QStringLiteral("imageStore(out%1, %2, vec4(%3));\n").arg(image).arg(Pixel(pixel), value);
}

const QString start = QStringLiteral("ivec2 pos = ivec2(gl_GlobalInvocationID.xy) * 2;\n");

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

QString Name(const char *set, int input, int row, int column)
{
	return QStringLiteral("%1%2%3%4").arg(QLatin1String(set)).arg(input).arg(row).arg(column);
}

// The sums of four values in a line that Winograd's products use
QString WinogradSums(const std::array<QString, 4> &from, const std::array<QString, 4> &to)
{
	return QStringLiteral("V4 %1 = %5 - %7, %2 = %6 + %7, %3 = %7 - %6, %4 = %6 - %8;\n")
		.arg(to[0], to[1], to[2], to[3], from[0], from[1], from[2], from[3]);
}

// Winograd's F(2x2, 3x3): four pixels see 4x4 texels, and the 16 products are of sums of them, first
// along the rows and then along the columns
QString WinogradInputs()
{
	QString code = start + QStringLiteral(
		"ivec4 x = clamp(ivec4(pos.x) + ivec4(-1, 0, 1, 2), ivec4(0), ivec4(last.x));\n"
		"ivec4 y = clamp(ivec4(pos.y) + ivec4(-1, 0, 1, 2), ivec4(0), ivec4(last.y));\n");
	for(int input = 0; input < 2; input++)
	{
		for(int row = 0; row < 4; row++)
		{
			std::array<QString, 4> from, to;
			for(int column = 0; column < 4; column++)
			{
				from[column] = Name("t", input, row, column);
				to[column] = Name("r", input, row, column);
				code += QStringLiteral("V4 %1 = V4(texelFetch(in%2, ivec2(x[%3], y[%4]), 0));\n").arg(from[column]).arg(input).arg(column).arg(row);
			}
			code += WinogradSums(from, to);
		}
		for(int column = 0; column < 4; column++)
		{
			std::array<QString, 4> from, to;
			for(int row = 0; row < 4; row++)
			{
				from[row] = Name("r", input, row, column);
				to[row] = Name("s", input, row, column);
			}
			code += WinogradSums(from, to);
		}
	}
	return code;
}

// The weights of a layer for one of the 16 products
std::vector<double> WinogradWeights(const Layer &layer, int input, int row, int column)
{
	static constexpr double transform[4][3] = { { 1, 0, 0 }, { 0.5, 0.5, 0.5 }, { 0.5, -0.5, 0.5 }, { 0, 0, 1 } };
	std::vector<double> weights(16);
	for(const Layer::Term &term : layer.terms)
		if(term.input == input)
			for(int i = 0; i < 16; i++)
				weights[i] += transform[row][term.y + 1] * transform[column][term.x + 1] * term.weights[i];
	return weights;
}

// Four pixels of a 3x3 layer, in the variables <name>0 to <name>3
QString WinogradLayer(const Layer &layer, const QString &name)
{
	QString code;
	for(int pixel = 0; pixel < 4; pixel++)
		code += QStringLiteral("V4 %1%2 = %3;\n").arg(name).arg(pixel).arg(Vector(layer.bias.data()));
	for(int row = 0; row < 4; row++)
	{
		code += QStringLiteral("{\n");
		for(int column = 0; column < 4; column++)
		{
			code += QStringLiteral("V4 m%1 = V4(0.0);\n").arg(column);
			for(int input = 0; input < 2; input++)
				code += Products(QStringLiteral("m%1").arg(column), WinogradWeights(layer, input, row, column), Name("s", input, row, column));
		}
		code += QStringLiteral("V4 left = m0 + m1 + m2, right = m1 - m2 - m3;\n");
		if(row != 3)
			code += QStringLiteral("%10 += left;\n%11 += right;\n").replace(QStringLiteral("%1"), name);
		if(row != 0)
			code += QStringLiteral("%12 %2= left;\n%13 %2= right;\n").replace(QStringLiteral("%1"), name)
				.replace(QStringLiteral("%2"), row == 1 ? QStringLiteral("+") : QStringLiteral("-"));
		code += QStringLiteral("}\n");
	}
	if(!layer.slope.empty())
		for(int pixel = 0; pixel < 4; pixel++)
			code += Slope(name + QString::number(pixel), layer);
	return code;
}

QString MappingBody(const Layer *layers)
{
	QString code = WinogradInputs();
	for(int image = 0; image < 2; image++)
	{
		code += QStringLiteral("{\n") + WinogradLayer(layers[image], QStringLiteral("sum"));
		for(int pixel = 0; pixel < 4; pixel++)
			code += Store(image, pixel, QStringLiteral("sum%1").arg(pixel));
		code += QStringLiteral("}\n");
	}
	return code;
}

// The last of them, with the layer after it, which mixes the maps of each pixel and adds the first ones
QString MappingAndResidualsBody(const Layer *layers, const Layer *residuals)
{
	QString code = WinogradInputs() + WinogradLayer(layers[0], QStringLiteral("a")) + WinogradLayer(layers[1], QStringLiteral("b"));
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
	QString code = WinogradInputs() + WinogradLayer(layer, QStringLiteral("sum"));
	for(int pixel = 0; pixel < 4; pixel++)
		for(int i = 0; i < 4; i++)
			code += QStringLiteral("imageStore(out0, (%1) * 2 + ivec2(%2, %3), vec4(sum%4[%5]));\n")
				.arg(Pixel(pixel)).arg(i / 2).arg(i % 2).arg(pixel).arg(i);
	return code;
}

// Hermite, the same filter that libplacebo makes pictures smaller with
const char *fitted_body = R"(
vec2 at = origin + (vec2(gl_GlobalInvocationID.xy) + 0.5) * ratio - 0.5;
vec2 base = floor(at);
vec4 dx = min(abs(vec4(-1.0, 0.0, 1.0, 2.0) - (at.x - base.x)) / ratio.x, 1.0);
vec4 dy = min(abs(vec4(-1.0, 0.0, 1.0, 2.0) - (at.y - base.y)) / ratio.y, 1.0);
V4 wx = V4(dx * dx * (2.0 * dx - 3.0) + 1.0);
V4 wy = V4(dy * dy * (2.0 * dy - 3.0) + 1.0);
V4 a = V4(textureGather(luma, base * pt)), b = V4(textureGather(luma, (base + vec2(2.0, 0.0)) * pt));
V4 c = V4(textureGather(luma, (base + vec2(0.0, 2.0)) * pt)), d = V4(textureGather(luma, (base + vec2(2.0, 2.0)) * pt));
V4 rows = wx.x * V4(a.wx, c.wx) + wx.y * V4(a.zy, c.zy) + wx.z * V4(b.wx, d.wx) + wx.w * V4(b.zy, d.zy);
imageStore(out0, ivec2(gl_GlobalInvocationID.xy), vec4(dot(rows, wy) / (dot(wx, V4(1.0)) * dot(wy, V4(1.0)))));
)";

struct pl_shader_desc Input(const char *name, pl_tex texture)
{
	struct pl_shader_desc desc = {};
	desc.desc.name = name;
	desc.desc.type = PL_DESC_SAMPLED_TEX;
	desc.binding.object = texture;
	desc.binding.address_mode = PL_TEX_ADDRESS_CLAMP;
	desc.binding.sample_mode = PL_TEX_SAMPLE_NEAREST;
	return desc;
}

struct pl_shader_desc Output(const char *name, pl_tex texture)
{
	struct pl_shader_desc desc = {};
	desc.desc.name = name;
	desc.desc.type = PL_DESC_STORAGE_IMG;
	desc.desc.access = PL_DESC_ACCESS_WRITEONLY;
	desc.binding.object = texture;
	return desc;
}

struct pl_shader_var Variable(struct pl_var var, const void *data)
{
	struct pl_shader_var variable = {};
	variable.var = var;
	variable.data = data;
	return variable;
}

bool Prepare(pl_gpu gpu, pl_tex *texture, pl_fmt format, int width, int height)
{
	struct pl_tex_params params = {};
	params.w = width;
	params.h = height;
	params.format = format;
	params.sampleable = true;
	params.storable = true;
	return pl_tex_recreate(gpu, texture, &params);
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

	if(half_floats)
		fsrcnnx->prelude = "#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require\n";
	fsrcnnx->header = half_floats ? "#define V4 f16vec4\n" : "#define V4 vec4\n";
	fsrcnnx->features_step = { "FSRCNNX8 features", FeaturesBody(&layers[0]).toUtf8() };
	for(int i = 0; i < 3; i++)
		fsrcnnx->mapping_steps[i] = { "FSRCNNX8 mapping " + QByteArray::number(i + 1), MappingBody(&layers[2 + i * 2]).toUtf8() };
	fsrcnnx->mapping_steps[3] = { "FSRCNNX8 mapping 4, residuals", MappingAndResidualsBody(&layers[8], &layers[10]).toUtf8() };
	fsrcnnx->doubled_step = { "FSRCNNX8 sub-pixels", DoubledBody(layers[12]).toUtf8() };
	fsrcnnx->fitted_step = { "FSRCNNX8 to the size of the window", fitted_body, 1 };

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

bool Fsrcnnx::Run(const struct pl_hook_params *params, const Step &step, int width, int height,
	const std::vector<struct pl_shader_desc> &textures, const std::vector<struct pl_shader_var> &variables)
{
	struct pl_custom_shader custom = {};
	custom.prelude = prelude.constData();
	custom.header = header.constData();
	custom.description = step.description.constData();
	custom.body = step.body.constData();
	custom.input = PL_SHADER_SIG_NONE;
	custom.output = PL_SHADER_SIG_NONE;
	custom.descriptors = textures.data();
	custom.num_descriptors = static_cast<int>(textures.size());
	custom.variables = variables.data();
	custom.num_variables = static_cast<int>(variables.size());
	custom.compute = true;
	custom.compute_group_size[0] = GROUP;
	custom.compute_group_size[1] = GROUP;

	pl_shader shader = pl_dispatch_begin(params->dispatch);
	if(!pl_shader_custom(shader, &custom))
	{
		pl_dispatch_abort(params->dispatch, &shader);
		return false;
	}
	const int group_pixels = GROUP * step.pixels;
	struct pl_dispatch_compute_params dispatch = {};
	dispatch.shader = &shader;
	dispatch.dispatch_size[0] = (width + group_pixels - 1) / group_pixels;
	dispatch.dispatch_size[1] = (height + group_pixels - 1) / group_pixels;
	dispatch.dispatch_size[2] = 1;
	return pl_dispatch_compute(params->dispatch, &dispatch);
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
	const int texture_width = params->tex->params.w, texture_height = params->tex->params.h;
	const int origin[2] = {
		std::clamp(static_cast<int>(std::floor(std::min(rect.x0, rect.x1))), 0, texture_width - 1),
		std::clamp(static_cast<int>(std::floor(std::min(rect.y0, rect.y1))), 0, texture_height - 1),
	};
	const int width = std::clamp(static_cast<int>(std::ceil(std::max(rect.x0, rect.x1))), origin[0] + 1, texture_width) - origin[0];
	const int height = std::clamp(static_cast<int>(std::ceil(std::max(rect.y0, rect.y1))), origin[1] + 1, texture_height) - origin[1];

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
	const float texel[2] = { 1.0f / texture_width, 1.0f / texture_height };
	if(!Run(params, features_step, width, height,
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
		if(!Run(params, mapping_steps[i], width, height, textures, variables))
			return false;
		in = out;
	}
	if(!Run(params, doubled_step, width, height, { Input("in0", in[0]), Input("in1", in[1]), Output("out0", doubled) }, variables))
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
		const float doubled_origin[2] = { res->rect.x0, res->rect.y0 };
		const float doubled_texel[2] = { 0.5f / width, 0.5f / height };
		if(!Run(params, fitted_step, fitted_width, fitted_height, { Input("luma", doubled), Output("out0", fitted) },
			{ Variable(pl_var_vec2("origin"), doubled_origin), Variable(pl_var_vec2("ratio"), ratio), Variable(pl_var_vec2("pt"), doubled_texel) }))
			return false;
		res->tex = fitted;
		res->rect = { 0.0f, 0.0f, static_cast<float>(fitted_width), static_cast<float>(fitted_height) };
	}
	return true;
}
