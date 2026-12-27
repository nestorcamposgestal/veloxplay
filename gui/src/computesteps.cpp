// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "computesteps.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <libplacebo/dispatch.h>

namespace ComputeSteps
{
const QString start = QStringLiteral("ivec2 pos = ivec2(gl_GlobalInvocationID.xy) * 2;\n");

Arithmetic::Arithmetic(bool half_floats)
	: prelude(half_floats ? "#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require\n" : "")
	, header(half_floats ? "#define V4 f16vec4\n" : "#define V4 vec4\n")
{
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
	const bool gentle = std::all_of(layer.slope.begin(), layer.slope.end(), [](double slope) { return slope <= 1.0; });
	return (gentle ? QStringLiteral("%1 = max(%1, %2 * %1);\n") : QStringLiteral("%1 = max(%1, V4(0.0)) + %2 * min(%1, V4(0.0));\n"))
		.arg(name, Vector(layer.slope.data()));
}

QString Pixel(int pixel)
{
	return QStringLiteral("pos + ivec2(%1, %2)").arg(pixel % 2).arg(pixel / 2);
}

QString Store(int image, int pixel, const QString &value)
{
	return QStringLiteral("imageStore(out%1, %2, vec4(%3));\n").arg(image).arg(Pixel(pixel), value);
}

static QString Name(const char *set, int input, int row, int column)
{
	return QStringLiteral("%1%2%3%4").arg(QLatin1String(set)).arg(input).arg(row).arg(column);
}

// The sums of four values in a line that Winograd's products use
static QString WinogradSums(const std::array<QString, 4> &from, const std::array<QString, 4> &to)
{
	return QStringLiteral("V4 %1 = %5 - %7, %2 = %6 + %7, %3 = %7 - %6, %4 = %6 - %8;\n")
		.arg(to[0], to[1], to[2], to[3], from[0], from[1], from[2], from[3]);
}

static bool SeenAround(const std::vector<Layer> &layers, int input)
{
	return std::any_of(layers.begin(), layers.end(), [input](const Layer &layer) {
		return std::any_of(layer.terms.begin(), layer.terms.end(), [input](const Layer::Term &term) {
			return term.input == input && (term.x || term.y);
		});
	});
}

// Winograd's F(2x2, 3x3): four pixels see 4x4 texels, and the 16 products are of sums of them, first
// along the rows and then along the columns
QString WinogradInputs(const QStringList &inputs, const std::vector<Layer> &layers)
{
	QString code = start + QStringLiteral(
		"ivec4 x = clamp(ivec4(pos.x) + ivec4(-1, 0, 1, 2), ivec4(0), ivec4(last.x));\n"
		"ivec4 y = clamp(ivec4(pos.y) + ivec4(-1, 0, 1, 2), ivec4(0), ivec4(last.y));\n");
	for(int input = 0; input < inputs.size(); input++)
	{
		if(!SeenAround(layers, input))
		{
			for(int pixel = 0; pixel < 4; pixel++)
				code += QStringLiteral("V4 %1 = %2;\n").arg(Name("t", input, 1 + pixel / 2, 1 + pixel % 2),
					inputs[input].arg(1 + pixel % 2).arg(1 + pixel / 2));
			continue;
		}
		for(int row = 0; row < 4; row++)
		{
			std::array<QString, 4> from, to;
			for(int column = 0; column < 4; column++)
			{
				from[column] = Name("t", input, row, column);
				to[column] = Name("r", input, row, column);
				code += QStringLiteral("V4 %1 = %2;\n").arg(from[column], inputs[input].arg(column).arg(row));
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
static std::vector<double> WinogradWeights(const Layer &layer, int input, int row, int column)
{
	static constexpr double transform[4][3] = { { 1, 0, 0 }, { 0.5, 0.5, 0.5 }, { 0.5, -0.5, 0.5 }, { 0, 0, 1 } };
	std::vector<double> weights(16);
	for(const Layer::Term &term : layer.terms)
		if(term.input == input)
			for(int i = 0; i < 16; i++)
				weights[i] += transform[row][term.y + 1] * transform[column][term.x + 1] * term.weights[i];
	return weights;
}

QString WinogradLayer(const Layer &layer, int inputs, const QString &name)
{
	QString code;
	for(int pixel = 0; pixel < 4; pixel++)
		code += QStringLiteral("V4 %1%2 = %3;\n").arg(name).arg(pixel).arg(Vector(layer.bias.data()));
	std::vector<int> around;
	for(int input = 0; input < inputs; input++)
	{
		if(SeenAround({ layer }, input))
		{
			around.push_back(input);
			continue;
		}
		for(const Layer::Term &term : layer.terms)
			for(int pixel = 0; pixel < 4 && term.input == input; pixel++)
				code += Products(name + QString::number(pixel), term.weights, Name("t", input, 1 + pixel / 2, 1 + pixel % 2));
	}
	for(int row = 0; row < 4; row++)
	{
		code += QStringLiteral("{\n");
		for(int column = 0; column < 4; column++)
		{
			code += QStringLiteral("V4 m%1 = V4(0.0);\n").arg(column);
			for(int input : around)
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

struct pl_shader_desc Input(const char *name, pl_tex texture, enum pl_tex_sample_mode mode)
{
	struct pl_shader_desc desc = {};
	desc.desc.name = name;
	desc.desc.type = PL_DESC_SAMPLED_TEX;
	desc.binding.object = texture;
	desc.binding.address_mode = PL_TEX_ADDRESS_CLAMP;
	desc.binding.sample_mode = mode;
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

Visible::Visible(const pl_rect2df &rect, pl_tex texture)
	: x(std::clamp(static_cast<int>(std::floor(std::min(rect.x0, rect.x1))), 0, texture->params.w - 1))
	, y(std::clamp(static_cast<int>(std::floor(std::min(rect.y0, rect.y1))), 0, texture->params.h - 1))
	, width(std::clamp(static_cast<int>(std::ceil(std::max(rect.x0, rect.x1))), x + 1, texture->params.w) - x)
	, height(std::clamp(static_cast<int>(std::ceil(std::max(rect.y0, rect.y1))), y + 1, texture->params.h) - y)
{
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

bool Run(const struct pl_hook_params *params, const Arithmetic &arithmetic, const Step &step, int width, int height,
	const std::vector<struct pl_shader_desc> &textures, const std::vector<struct pl_shader_var> &variables)
{
	const QByteArray header = arithmetic.header + step.header;
	struct pl_custom_shader custom = {};
	custom.prelude = arithmetic.prelude.constData();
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
	custom.compute_shmem = step.shared;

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

// Hermite, the same filter that libplacebo makes pictures smaller with
static const char *fitted_body = R"(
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

bool Fit(const struct pl_hook_params *params, const Arithmetic &arithmetic, pl_tex luma, const pl_rect2df &rect, pl_tex fitted)
{
	static const Step step = { "to the size of the window", fitted_body, 1 };
	const int width = fitted->params.w, height = fitted->params.h;
	const float origin[2] = { rect.x0, rect.y0 };
	const float ratio[2] = { (rect.x1 - rect.x0) / width, (rect.y1 - rect.y0) / height };
	const float texel[2] = { 1.0f / luma->params.w, 1.0f / luma->params.h };
	return Run(params, arithmetic, step, width, height, { Input("luma", luma), Output("out0", fitted) },
		{ Variable(pl_var_vec2("origin"), origin), Variable(pl_var_vec2("ratio"), ratio), Variable(pl_var_vec2("pt"), texel) });
}
}
