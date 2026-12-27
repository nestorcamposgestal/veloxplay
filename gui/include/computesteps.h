// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_COMPUTESTEPS_H
#define CHIAKI_GUI_COMPUTESTEPS_H

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <vector>

#include <libplacebo/shaders/custom.h>

/**
 * What the upscalers written as compute shaders have in common: small networks whose layers draw 2x2
 * pixels with each thread, with Winograd's method for the 3x3 sums (16 products where the direct sum
 * has 36). The maps are in groups of four, one group per texture.
 */
namespace ComputeSteps
{
constexpr int GROUP = 8; // Threads per side

/// Four maps of a layer
struct Layer
{
	/// Four maps of the layer before it, at the pixel or next to it, by a 4x4 matrix in columns.
	/// Where the input is the luma alone, by a vector.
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

struct Step
{
	QByteArray description;
	QByteArray body;
	int pixels = 2; // Per side, that each thread draws
	QByteArray header; // What goes before the body: the memory that the threads of a group share
	size_t shared = 0; // and its bytes
};

/// What goes before each step. V4 is a vector of 16 bit numbers where the card has them.
struct Arithmetic
{
	QByteArray prelude;
	QByteArray header;
	explicit Arithmetic(bool half_floats = false);
};

QString Vector(const double *values);
/// Adds the product of four maps and a 4x4 matrix
QString Products(const QString &sum, const std::vector<double> &weights, const QString &maps);
QString Slope(const QString &name, const Layer &layer);
/// Position of one of the pixels of a thread: left and right, and below them left and right
QString Pixel(int pixel);
QString Store(int image, int pixel, const QString &value);
/// Goes first in the steps that draw 2x2 pixels per thread
extern const QString start;

/// Reads the maps that the layers of a step use, and makes the sums that the products of WinogradLayer
/// need. Each input is an expression that reads four maps at x[%1], y[%2], and "last" is the last pixel in
/// each direction. An input without terms away from the pixel costs a quarter of the reads and no sums.
QString WinogradInputs(const QStringList &inputs, const std::vector<Layer> &layers);
/// Four maps of a 3x3 layer for the pixels of the thread, in the variables <name>0 to <name>3
QString WinogradLayer(const Layer &layer, int inputs, const QString &name);

struct pl_shader_desc Input(const char *name, pl_tex texture, enum pl_tex_sample_mode mode = PL_TEX_SAMPLE_NEAREST);
struct pl_shader_desc Output(const char *name, pl_tex texture);
struct pl_shader_var Variable(struct pl_var var, const void *data);

/// The part of a texture that has the picture, in whole pixels. Decoders leave it larger.
struct Visible
{
	int x, y, width, height;
	Visible(const pl_rect2df &rect, pl_tex texture);
};

bool Prepare(pl_gpu gpu, pl_tex *texture, pl_fmt format, int width, int height);
bool Run(const struct pl_hook_params *params, const Arithmetic &arithmetic, const Step &step, int width, int height,
	const std::vector<struct pl_shader_desc> &textures, const std::vector<struct pl_shader_var> &variables);
/// Draws the part of a luma inside a rectangle, up to twice smaller, over a whole texture
bool Fit(const struct pl_hook_params *params, const Arithmetic &arithmetic, pl_tex luma, const pl_rect2df &rect, pl_tex fitted);
}

#endif
