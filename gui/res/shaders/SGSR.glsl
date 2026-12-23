// Snapdragon Game Super Resolution 1
// Copyright (c) 2025, Qualcomm Innovation Center, Inc. All rights reserved.
// SPDX-License-Identifier: BSD-3-Clause
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice,
//    this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its contributors
//    may be used to endorse or promote products derived from this software
//    without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
// POSSIBILITY OF SUCH DAMAGE.
//
// Changes from sgsr/v1/include/glsl/sgsr1_shader_mobile.frag in
// https://github.com/SnapdragonStudios/snapdragon-gsr:
// - Made it a libplacebo / mpv user shader.
// - It works on the luma plane alone, instead of adding the luma change it finds in
//   the green channel to the three colours. The chroma planes go through the
//   renderer's own scaler.

//!HOOK LUMA
//!BIND HOOKED
//!DESC Snapdragon Game Super Resolution 1
//!WHEN OUTPUT.w HOOKED.w > OUTPUT.h HOOKED.h > *
//!WIDTH OUTPUT.w
//!HEIGHT OUTPUT.h
//!COMPONENTS 1

#define EDGE_THRESHOLD (8.0 / 255.0)
#define EDGE_SHARPNESS 2.0

float fastLanczos2(float x) {
	float wA = x - 4.0;
	float wB = x * wA - wA;
	wA *= wA;
	return wB * wA;
}

vec2 weightY(float dx, float dy, float c, float std) {
	float x = ((dx * dx) + (dy * dy)) * 0.55 + clamp(abs(c) * std, 0.0, 1.0);
	float w = fastLanczos2(x);
	return vec2(w, w * c);
}

// The 2x2 texels around a texel corner, in textureGather's order:
// bottom left, bottom right, top right, top left
vec4 gatherLuma(vec2 corner) {
#ifdef HOOKED_gather
	return HOOKED_gather(corner, 0);
#else
	vec2 h = 0.5 * HOOKED_pt;
	return vec4(HOOKED_tex(corner + vec2(-h.x, h.y)).r, HOOKED_tex(corner + h).r,
		HOOKED_tex(corner + vec2(h.x, -h.y)).r, HOOKED_tex(corner - h).r);
#endif
}

vec4 hook() {
	float luma = HOOKED_tex(HOOKED_pos).r;

	vec2 imgCoord = HOOKED_pos * HOOKED_size + vec2(-0.5, 0.5);
	vec2 imgCoordPixel = floor(imgCoord);
	vec2 coord = imgCoordPixel * HOOKED_pt;
	vec2 pl = imgCoord - imgCoordPixel;
	vec4 left = gatherLuma(coord);

	float edgeVote = abs(left.z - left.y) + abs(luma - left.y) + abs(luma - left.z);
	if (edgeVote > EDGE_THRESHOLD) {
		coord.x += HOOKED_pt.x;

		vec4 right = gatherLuma(coord + vec2(HOOKED_pt.x, 0.0));
		vec4 upDown;
		upDown.xy = gatherLuma(coord + vec2(0.0, -HOOKED_pt.y)).wz;
		upDown.zw = gatherLuma(coord + vec2(0.0, HOOKED_pt.y)).yx;

		float mean = (left.y + left.z + right.x + right.w) * 0.25;
		left -= vec4(mean);
		right -= vec4(mean);
		upDown -= vec4(mean);
		float center = luma - mean;

		float sum = dot(abs(left) + abs(right) + abs(upDown), vec4(1.0));
		float std = 2.181818 / sum;

		vec2 aWY = weightY(pl.x, pl.y + 1.0, upDown.x, std);
		aWY += weightY(pl.x - 1.0, pl.y + 1.0, upDown.y, std);
		aWY += weightY(pl.x - 1.0, pl.y - 2.0, upDown.z, std);
		aWY += weightY(pl.x, pl.y - 2.0, upDown.w, std);
		aWY += weightY(pl.x + 1.0, pl.y - 1.0, left.x, std);
		aWY += weightY(pl.x, pl.y - 1.0, left.y, std);
		aWY += weightY(pl.x, pl.y, left.z, std);
		aWY += weightY(pl.x + 1.0, pl.y, left.w, std);
		aWY += weightY(pl.x - 1.0, pl.y - 1.0, right.x, std);
		aWY += weightY(pl.x - 2.0, pl.y - 1.0, right.y, std);
		aWY += weightY(pl.x - 2.0, pl.y, right.z, std);
		aWY += weightY(pl.x - 1.0, pl.y, right.w, std);

		float finalY = aWY.y / aWY.x;
		float maxY = max(max(left.y, left.z), max(right.x, right.w));
		float minY = min(min(left.y, left.z), min(right.x, right.w));
		finalY = clamp(EDGE_SHARPNESS * finalY, minY, maxY);

		// Smooths high contrast input
		float deltaY = clamp(finalY - center, -23.0 / 255.0, 23.0 / 255.0);
		luma = clamp(luma + deltaY, 0.0, 1.0);
	}
	return vec4(luma, 0.0, 0.0, 1.0);
}
