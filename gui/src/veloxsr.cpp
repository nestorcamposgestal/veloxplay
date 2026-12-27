// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "veloxsr.h"

#include <QStringList>

#include <algorithm>
#include <cmath>

#include <libplacebo/dispatch.h>

using namespace ComputeSteps;

namespace
{
// A window at most this much smaller than twice the picture gets its size in the last step
constexpr float SLIGHTLY_SMALLER = 1.15f;

// The text has "maps <number of maps> layers <number of layers between maps>" and then, for each 3x3
// layer, "layer <maps before> <maps>", its bias, its weights (for each map, for each one before it,
// three lines of three) and its slopes, which the last one doesn't have. Lines with # are comments.
bool ReadNetwork(const QString &text, int *groups, std::vector<std::vector<Layer>> *network)
{
	QStringList words;
	for(const QString &line : text.split(QLatin1Char('\n')))
		if(!line.startsWith(QLatin1Char('#')))
			words += line.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
	qsizetype at = 0;
	const auto expect = [&](const char *word) { return at < words.size() && words[at++] == QLatin1String(word); };
	const auto number = [&](double *value) {
		bool ok = false;
		*value = at < words.size() ? words[at++].toDouble(&ok) : 0.0;
		return ok && std::isfinite(*value);
	};
	double maps = 0.0, between = 0.0;
	if(!expect("maps") || !number(&maps) || !expect("layers") || !number(&between)
		|| (maps != 8 && maps != 12 && maps != 16) || between < 1 || between > 8)
		return false;
	*groups = static_cast<int>(maps) / 4;
	const int count = static_cast<int>(between) + 2;
	for(int i = 0; i < count; i++)
	{
		const bool first = i == 0, last = i == count - 1;
		const int in = first ? 1 : *groups + (last ? 1 : 0), out = last ? 4 : *groups;
		double from = 0.0, to = 0.0;
		if(!expect("layer") || !number(&from) || !number(&to) || from != in * 4 || to != out * 4)
			return false;
		std::vector<Layer> layers(out);
		for(Layer &layer : layers)
		{
			layer.bias.resize(4);
			for(int input = 0; input < in; input++)
				for(int y = -1; y <= 1; y++)
					for(int x = -1; x <= 1; x++)
						layer.terms.push_back({ input, x, y, std::vector<double>(16) });
		}
		for(int map = 0; map < out * 4; map++)
			if(!number(&layers[map / 4].bias[map % 4]))
				return false;
		for(int map = 0; map < out * 4; map++)
			for(int before = 0; before < in * 4; before++)
				for(int texel = 0; texel < 9; texel++)
					if(!number(&layers[map / 4].terms[before / 4 * 9 + texel].weights[before % 4 * 4 + map % 4]))
						return false;
		// Where all the weights are zero, there is nothing to read
		for(Layer &layer : layers)
			layer.terms.erase(std::remove_if(layer.terms.begin(), layer.terms.end(), [](const Layer::Term &term) {
				return std::all_of(term.weights.begin(), term.weights.end(), [](double weight) { return weight == 0.0; });
			}), layer.terms.end());
		if(!last)
		{
			for(int map = 0; map < out * 4; map++)
			{
				layers[map / 4].slope.resize(4);
				if(!number(&layers[map / 4].slope[map % 4]))
					return false;
			}
		}
		network->push_back(std::move(layers));
	}
	return at == words.size();
}

// The four pixels of a block: left and right, and below them left and right
const QString luma_blocks = QStringLiteral(
	"V4(scale * textureGather(luma, (vec2(origin) + vec2(x[%1], y[%2]) * 2.0 + 1.0) * pt).wzxy)");

QStringList MapsBefore(int groups)
{
	QStringList inputs;
	for(int i = 0; i < groups; i++)
		inputs.append(QStringLiteral("V4(texelFetch(in%3, ivec2(x[%1], y[%2]), 0))").replace(QStringLiteral("%3"), QString::number(i)));
	return inputs;
}

QString MapsBody(const std::vector<Layer> &layers, const QStringList &inputs)
{
	QString code = WinogradInputs(inputs, layers);
	for(int image = 0; image < static_cast<int>(layers.size()); image++)
	{
		code += QStringLiteral("{\n") + WinogradLayer(layers[image], inputs.size(), QStringLiteral("sum"));
		for(int pixel = 0; pixel < 4; pixel++)
			code += Store(image, pixel, QStringLiteral("sum%1").arg(pixel));
		code += QStringLiteral("}\n");
	}
	return code;
}

// Each block gives 4x4 pixels of the large picture, one line of them per four maps. The threads leave them
// in memory that their group shares, and then each instruction writes 8x8 pixels that are together. If each
// thread writes its own, each instruction writes 64 pixels far from each other, and an integrated card needs
// several times longer for that than for the sums.
constexpr int BLOCK = 4, OWN = 2 * BLOCK, TILE = GROUP * OWN; // Pixels per side of a block, a thread and a group
constexpr int LINES = OWN * 2; // Of four pixels, that each thread draws
// The threads that write or read at the same time have to do it in different banks of that memory: the
// lines of each thread are in an order of their own
const char *shared_tile = "struct Four { float at[4]; };\nshared Four tile[%1];\n";

QString DoubledBody(const std::vector<Layer> &layers, const QStringList &inputs)
{
	QString code = WinogradInputs(inputs, layers)
		+ QStringLiteral("uint own = gl_LocalInvocationIndex * %1u + gl_LocalInvocationID.x;\n").arg(LINES);
	for(int line = 0; line < BLOCK; line++)
	{
		code += QStringLiteral("{\n") + WinogradLayer(layers[line], inputs.size(), QStringLiteral("sum"));
		for(int pixel = 0; pixel < 4; pixel++)
			for(int column = 0; column < BLOCK; column++)
				code += QStringLiteral("tile[own ^ %1u].at[%2] = float(sum%3[%2]);\n")
					.arg((pixel / 2 * BLOCK + line) * 2 + pixel % 2).arg(column).arg(pixel);
		code += QStringLiteral("}\n");
	}
	code += QStringLiteral(
		"barrier();\n"
		"ivec2 at = ivec2(gl_WorkGroupID.xy) * %1 + ivec2(gl_LocalInvocationID.xy);\n"
		"uint four = gl_LocalInvocationID.y * 2u + gl_LocalInvocationID.x / 4u, column = gl_LocalInvocationID.x % 4u;\n"
		"for (uint first = 0u; first < %2u; first += %3u, at.y += %4) {\n")
		.arg(TILE).arg(GROUP * GROUP * LINES).arg(GROUP * LINES).arg(OWN);
	for(int x = 0; x < GROUP; x++)
		code += QStringLiteral("imageStore(out0, at + ivec2(%1, 0), vec4(tile[first + %2u + (four ^ %3u)].at[column]));\n")
			.arg(x * OWN).arg(x * LINES).arg(x);
	return code + QStringLiteral("}\n");
}

// The colours with the luma at their place, from around the pixels nearest to it
const char *gathered_body = R"(
ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
vec2 at = luma_origin + (vec2(pos) + 0.5) * luma_ratio;
vec2 low = max(at - 0.5, luma_limits.xy), high = min(at + 0.5, luma_limits.zw);
float y = 0.25 * (textureLod(luma, low * pt, 0.0).x + textureLod(luma, vec2(high.x, low.y) * pt, 0.0).x
	+ textureLod(luma, vec2(low.x, high.y) * pt, 0.0).x + textureLod(luma, high * pt, 0.0).x);
imageStore(out0, pos, vec4(luma_scale * y, scale * texelFetch(colours, origin + pos, 0).xy, 0.0));
)";

// How each colour follows the luma around each of its pixels: the slope of the line that fits best (x and
// z), and the value where that line crosses zero if it goes through the pixel (y and w)
QString FollowedBody()
{
	QString code = start + QStringLiteral(
		"ivec4 x = clamp(ivec4(pos.x) + ivec4(-1, 0, 1, 2), ivec4(0), ivec4(last.x));\n"
		"ivec4 y = clamp(ivec4(pos.y) + ivec4(-1, 0, 1, 2), ivec4(0), ivec4(last.y));\n"
		"vec3 t[16], u[16];\n"
		"for (int i = 0; i < 16; i++) {\n"
		"    t[i] = texelFetch(gathered, ivec2(x[i % 4], y[i / 4]), 0).xyz;\n"
		"    u[i] = t[i] * t[i].x;\n"
		"}\n");
	for(int pixel = 0; pixel < 4; pixel++)
	{
		const int middle = 5 + pixel % 2 + pixel / 2 * 4;
		const auto mean = [middle](const char *set) {
			return QStringLiteral("0.0625 * (%1[%2] + %1[%3] + %1[%4] + %1[%5]) + 0.125 * (%1[%6] + %1[%7] + %1[%8] + %1[%9]) + 0.25 * %1[%10]")
				.replace(QStringLiteral("%10"), QString::number(middle)).replace(QStringLiteral("%1"), QLatin1String(set))
				.replace(QStringLiteral("%2"), QString::number(middle - 5)).replace(QStringLiteral("%3"), QString::number(middle - 3))
				.replace(QStringLiteral("%4"), QString::number(middle + 3)).replace(QStringLiteral("%5"), QString::number(middle + 5))
				.replace(QStringLiteral("%6"), QString::number(middle - 4)).replace(QStringLiteral("%7"), QString::number(middle - 1))
				.replace(QStringLiteral("%8"), QString::number(middle + 1)).replace(QStringLiteral("%9"), QString::number(middle + 4));
		};
		code += QStringLiteral("{\nvec3 t_mean = %1;\nvec3 u_mean = %2;\n").arg(mean("t"), mean("u"));
		code += QStringLiteral(
			"vec3 spread = u_mean - t_mean * t_mean.x;\n"
			"vec2 slope = clamp(spread.yz / (max(spread.x, 0.0) + 1e-3), -1.0, 1.0);\n"
			"vec2 zero = t[%1].yz - slope * t[%1].x;\n"
			"imageStore(out0, %2, vec4(slope.x, zero.x, slope.y, zero.y));\n}\n").arg(middle).arg(Pixel(pixel));
	}
	return code;
}

// The parts of the last step of libplacebo that read the picture. Their names must be unlike any of its own.
// Between two pixels the change is smoother than a straight line, as in Hermite. A texture can only be
// read by one of the parts, so the luma, which goes first, leaves its value for the colours.
const char *shown_luma_body = R"(
vec2 velox_base = floor(velox_luma_pos), velox_part = velox_luma_pos - velox_base;
velox_part *= velox_part * (3.0 - 2.0 * velox_part);
vec2 velox_at = (velox_base + velox_part + 0.5) * velox_luma_pt;
velox_y = textureLod(velox_luma, velox_at, 0.0).x;
)";
// RCAS, from FidelityFX FSR 1 by AMD. RCAS.glsl has it alone, with its licence.
const char *sharpened_luma_body = R"(
float velox_b = textureLod(velox_luma, velox_at - vec2(0.0, velox_luma_pt.y), 0.0).x;
float velox_d = textureLod(velox_luma, velox_at - vec2(velox_luma_pt.x, 0.0), 0.0).x;
float velox_f = textureLod(velox_luma, velox_at + vec2(velox_luma_pt.x, 0.0), 0.0).x;
float velox_h = textureLod(velox_luma, velox_at + vec2(0.0, velox_luma_pt.y), 0.0).x;
float velox_least = min(min(velox_b, velox_d), min(velox_f, velox_h)), velox_most = max(max(velox_b, velox_d), max(velox_f, velox_h));
float velox_ring = velox_b + velox_d + velox_f + velox_h;
float velox_low = min(velox_least, velox_y), velox_high = max(velox_most, velox_y);
float velox_lobe = clamp(max(-velox_low / max(4.0 * velox_most, 1.0e-5), (1.0 - velox_high) / min(4.0 * velox_least - 4.0, -1.0e-5)), -0.1875, 0.0);
velox_lobe *= velox_sharpness * (1.0 - 0.5 * clamp(abs(0.25 * velox_ring - velox_y) / max(velox_high - velox_low, 1.0e-5), 0.0, 1.0));
velox_y = (velox_lobe * velox_ring + velox_y) / (4.0 * velox_lobe + 1.0);
)";
const char *shown_colours_body = R"(
vec4 velox_line = textureLod(velox_followed, velox_colours_pos, 0.0);
color.xy = velox_line.xz * velox_y + velox_line.yw;
)";

// A position that goes from one corner of the window to the other
struct Corners
{
	float at[4][2];
	Corners(const pl_rect2df &rect, float x_scale, float y_scale, float offset)
		: at { { rect.x0 * x_scale + offset, rect.y0 * y_scale + offset }, { rect.x1 * x_scale + offset, rect.y0 * y_scale + offset },
			{ rect.x0 * x_scale + offset, rect.y1 * y_scale + offset }, { rect.x1 * x_scale + offset, rect.y1 * y_scale + offset } }
	{
	}
	struct pl_shader_va Attribute(pl_gpu gpu, const char *name) const
	{
		struct pl_shader_va attribute = {};
		attribute.attr.name = name;
		attribute.attr.fmt = pl_find_vertex_fmt(gpu, PL_FMT_FLOAT, 2);
		for(int i = 0; i < 4; i++)
			attribute.data[i] = at[i];
		return attribute;
	}
};
}

std::unique_ptr<VeloxSr> VeloxSr::Create(pl_gpu gpu, const QString &network, bool half_floats)
{
	std::unique_ptr<VeloxSr> sr(new VeloxSr);
	const auto caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE | PL_FMT_CAP_LINEAR);
	sr->gpu = gpu;
	sr->maps_format = pl_find_fmt(gpu, PL_FMT_FLOAT, 4, 16, 16, caps);
	sr->luma_format = pl_find_fmt(gpu, PL_FMT_FLOAT, 1, 16, 16, caps);
	if(!gpu->glsl.compute || !sr->maps_format || !sr->luma_format || !sr->luma_format->gatherable || !pl_find_vertex_fmt(gpu, PL_FMT_FLOAT, 2))
		return nullptr;
	std::vector<std::vector<Layer>> layers;
	if(!ReadNetwork(network, &sr->groups, &layers))
		return nullptr;

	sr->arithmetic = Arithmetic(half_floats);
	const QStringList before = MapsBefore(sr->groups);
	const int last = static_cast<int>(layers.size()) - 1;
	sr->steps.push_back({ "VeloxSR 1", MapsBody(layers[0], { luma_blocks }).toUtf8() });
	for(int i = 1; i < last; i++)
		sr->steps.push_back({ "VeloxSR " + QByteArray::number(i + 1), MapsBody(layers[i], before).toUtf8() });
	sr->steps.push_back({ "VeloxSR " + QByteArray::number(last + 1), DoubledBody(layers[last], before + QStringList { luma_blocks }).toUtf8(), 2,
		QString::fromLatin1(shared_tile).arg(TILE * TILE / 4).toUtf8(), TILE * TILE * sizeof(float) });
	sr->gathered_step = { "VeloxSR colours 1", gathered_body, 1 };
	sr->followed_step = { "VeloxSR colours 2", FollowedBody().toUtf8() };
	for(std::vector<pl_tex> &set : sr->maps)
		set.resize(sr->groups);

	sr->hook.stages = static_cast<enum pl_hook_stage>(PL_HOOK_LUMA_INPUT | PL_HOOK_CHROMA_INPUT);
	sr->hook.input = PL_HOOK_SIG_TEX;
	sr->hook.priv = sr.get();
	sr->hook.hook = Draw;
	sr->hook.signature = 0x3f1d86b2c4a97e05;
	return sr;
}

VeloxSr::~VeloxSr()
{
	for(std::vector<pl_tex> &set : maps)
		for(pl_tex &texture : set)
			pl_tex_destroy(gpu, &texture);
	for(pl_tex *texture : { &doubled, &fitted, &gathered, &followed })
		pl_tex_destroy(gpu, texture);
}

struct pl_hook_res VeloxSr::Draw(void *priv, const struct pl_hook_params *params)
{
	auto *sr = static_cast<VeloxSr *>(priv);
	struct pl_hook_res res = {};
	res.failed = !(params->stage == PL_HOOK_LUMA_INPUT ? sr->DrawLuma(params, &res) : sr->DrawColours(params, &res));
	if(res.failed)
		sr->failed = true;
	return res;
}

bool VeloxSr::DrawLuma(const struct pl_hook_params *params, struct pl_hook_res *res)
{
	luma = {};
	const pl_rect2df &rect = params->rect;
	const Visible visible(rect, params->tex);
	const int width = (visible.width + 1) / 2, height = (visible.height + 1) / 2; // In blocks of 2x2
	for(std::vector<pl_tex> &set : maps)
		for(pl_tex &texture : set)
			if(!Prepare(gpu, &texture, maps_format, width, height))
				return false;
	if(!Prepare(gpu, &doubled, luma_format, width * 4, height * 4))
		return false;

	res->components = 1;
	res->color = params->color;
	res->repr = params->repr;
	const float scale = pl_color_repr_normalize(&res->repr);
	const float texel[2] = { 1.0f / params->tex->params.w, 1.0f / params->tex->params.h };
	const int origin[2] = { visible.x, visible.y }, last[2] = { width - 1, height - 1 };
	const std::vector<struct pl_shader_var> luma_variables = {
		Variable(pl_var_ivec2("origin"), origin),
		Variable(pl_var_vec2("pt"), texel),
		Variable(pl_var_float("scale"), &scale),
		Variable(pl_var_ivec2("last"), last),
	};
	static const char *in_names[] = { "in0", "in1", "in2", "in3" };
	static const char *out_names[] = { "out0", "out1", "out2", "out3" };
	const std::vector<pl_tex> *in = nullptr;
	for(int i = 0; i < static_cast<int>(steps.size()); i++)
	{
		const bool is_first = i == 0, is_last = i == static_cast<int>(steps.size()) - 1;
		const std::vector<pl_tex> &out = maps[i % 2];
		std::vector<struct pl_shader_desc> textures;
		if(is_first || is_last)
			textures.push_back(Input("luma", params->tex));
		for(int group = 0; group < groups; group++)
		{
			if(!is_first)
				textures.push_back(Input(in_names[group], (*in)[group]));
			if(!is_last)
				textures.push_back(Output(out_names[group], out[group]));
		}
		if(is_last)
			textures.push_back(Output("out0", doubled));
		if(!Run(params, arithmetic, steps[i], width, height, textures,
			is_first || is_last ? luma_variables : std::vector<struct pl_shader_var> { luma_variables.back() }))
			return false;
		in = &out;
	}

	luma.small = params->tex;
	luma.small_rect = rect;
	luma.scale = scale;
	luma.large = doubled;
	luma.large_rect = { (rect.x0 - visible.x) * 2, (rect.y0 - visible.y) * 2, (rect.x1 - visible.x) * 2, (rect.y1 - visible.y) * 2 };

	// Its size in the window, when that is up to twice smaller. libplacebo makes larger ones.
	const float large_width = std::abs(luma.large_rect.x1 - luma.large_rect.x0), large_height = std::abs(luma.large_rect.y1 - luma.large_rect.y0);
	luma.width = std::abs(params->dst_rect.x1 - params->dst_rect.x0);
	luma.height = std::abs(params->dst_rect.y1 - params->dst_rect.y0);
	const float ratio[2] = { large_width / luma.width, large_height / luma.height };
	const float least = std::min(ratio[0], ratio[1]), most = std::max(ratio[0], ratio[1]);
	if(least < 1.0f || most >= 2.0f)
	{
		luma.width = static_cast<int>(std::lround(large_width));
		luma.height = static_cast<int>(std::lround(large_height));
	}
	else if(most >= SLIGHTLY_SMALLER)
	{
		if(!Prepare(gpu, &fitted, luma_format, luma.width, luma.height))
			return false;
		if(!Fit(params, arithmetic, doubled, luma.large_rect, fitted))
			return false;
		luma.large = fitted;
		luma.large_rect = { 0.0f, 0.0f, static_cast<float>(luma.width), static_cast<float>(luma.height) };
	}

	res->output = PL_HOOK_SIG_COLOR;
	res->rect = { 0.0f, 0.0f, static_cast<float>(luma.width), static_cast<float>(luma.height) };
	res->sh = Shown(params, nullptr);
	return res->sh != nullptr;
}

bool VeloxSr::DrawColours(const struct pl_hook_params *params, struct pl_hook_res *res)
{
	if(!luma.large || params->components != 2) // Colours in some other way: libplacebo draws them
		return true;
	const pl_rect2df &rect = params->rect;
	const Visible visible(rect, params->tex);
	if(!Prepare(gpu, &gathered, maps_format, visible.width, visible.height) || !Prepare(gpu, &followed, maps_format, visible.width, visible.height))
		return false;

	res->components = 2;
	res->color = params->color;
	res->repr = params->repr;
	const float scale = pl_color_repr_normalize(&res->repr);
	const pl_rect2df &small = luma.small_rect;
	const float luma_ratio[2] = { (small.x1 - small.x0) / (rect.x1 - rect.x0), (small.y1 - small.y0) / (rect.y1 - rect.y0) };
	const float luma_origin[2] = { small.x0 + (visible.x - rect.x0) * luma_ratio[0], small.y0 + (visible.y - rect.y0) * luma_ratio[1] };
	const Visible luma_visible(small, luma.small);
	const float luma_limits[4] = { luma_visible.x + 0.5f, luma_visible.y + 0.5f,
		luma_visible.x + luma_visible.width - 0.5f, luma_visible.y + luma_visible.height - 0.5f };
	const float texel[2] = { 1.0f / luma.small->params.w, 1.0f / luma.small->params.h };
	const int origin[2] = { visible.x, visible.y }, last[2] = { visible.width - 1, visible.height - 1 };
	if(!Run(params, arithmetic, gathered_step, visible.width, visible.height,
			{ Input("luma", luma.small, PL_TEX_SAMPLE_LINEAR), Input("colours", params->tex), Output("out0", gathered) },
			{ Variable(pl_var_vec2("luma_origin"), luma_origin), Variable(pl_var_vec2("luma_ratio"), luma_ratio),
				Variable(pl_var_vec4("luma_limits"), luma_limits), Variable(pl_var_vec2("pt"), texel),
				Variable(pl_var_float("luma_scale"), &luma.scale), Variable(pl_var_float("scale"), &scale),
				Variable(pl_var_ivec2("origin"), origin) })
		|| !Run(params, arithmetic, followed_step, visible.width, visible.height,
			{ Input("gathered", gathered), Output("out0", followed) }, { Variable(pl_var_ivec2("last"), last) }))
		return false;

	const pl_rect2df inside = { rect.x0 - visible.x, rect.y0 - visible.y, rect.x1 - visible.x, rect.y1 - visible.y };
	res->output = PL_HOOK_SIG_COLOR;
	res->rect = { 0.0f, 0.0f, static_cast<float>(luma.width), static_cast<float>(luma.height) };
	res->sh = Shown(params, &inside);
	return res->sh != nullptr;
}

// Part of the last step, that gives the picture its size: the luma, or the colours if there is their place in
// their texture. libplacebo joins it with the rest in one shader if each part has its own id, and numbers the
// ones that it makes from 0.
pl_shader VeloxSr::Shown(const struct pl_hook_params *params, const pl_rect2df *colours)
{
	std::vector<struct pl_shader_var> variables;
	QByteArray header, body;
	struct pl_shader_desc texture;
	struct pl_shader_va position;
	const pl_tex from = colours ? followed : luma.large;
	const float texel[2] = { 1.0f / from->params.w, 1.0f / from->params.h };
	const Corners corners = colours ? Corners(*colours, texel[0], texel[1], 0.0f) : Corners(luma.large_rect, 1.0f, 1.0f, -0.5f);
	if(colours)
	{
		body = shown_colours_body;
		texture = Input("velox_followed", from, PL_TEX_SAMPLE_LINEAR);
		position = corners.Attribute(gpu, "velox_colours_pos");
	}
	else
	{
		header = "float velox_y;\n";
		body = shown_luma_body;
		variables.push_back(Variable(pl_var_vec2("velox_luma_pt"), texel));
		if(sharpness > 0.0f)
		{
			body += sharpened_luma_body;
			variables.push_back(Variable(pl_var_float("velox_sharpness"), &sharpness));
			variables.back().dynamic = true;
		}
		body += "color.x = velox_y;\n";
		texture = Input("velox_luma", from, PL_TEX_SAMPLE_LINEAR);
		position = corners.Attribute(gpu, "velox_luma_pos");
	}

	struct pl_custom_shader custom = {};
	custom.description = colours ? "VeloxSR colours" : "VeloxSR luma";
	custom.header = header.constData();
	custom.body = body.constData();
	custom.input = PL_SHADER_SIG_NONE;
	custom.output = PL_SHADER_SIG_COLOR;
	custom.descriptors = &texture;
	custom.num_descriptors = 1;
	custom.variables = variables.data();
	custom.num_variables = static_cast<int>(variables.size());
	custom.vertex_attribs = &position;
	custom.num_vertex_attribs = 1;
	custom.output_w = luma.width;
	custom.output_h = luma.height;

	struct pl_shader_params own = {};
	own.id = colours ? 251 : 250;
	own.gpu = gpu;
	pl_shader shader = pl_dispatch_begin(params->dispatch);
	pl_shader_reset(shader, &own);
	if(!pl_shader_custom(shader, &custom))
		pl_dispatch_abort(params->dispatch, &shader);
	return shader;
}
