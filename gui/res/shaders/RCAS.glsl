// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

// Robust Contrast-Adaptive Sharpening, the second pass of FidelityFX FSR v1.0.2 by AMD, on its own:
// it sharpens the picture at the output of any upscaler, or without one.
// Based on the port of FSR to mpv by agyild (FSR.glsl).
//
// The app writes the first lines of this file for each use:
//   @HOOK@        LUMA to sharpen the luma plane alone (one channel), or MAIN after an upscaler
//                 that works on the RGB picture
//   @COMPONENTS@  "//!COMPONENTS 1" with LUMA, nothing with MAIN
//   @LUMA_ONLY@   1 with LUMA, 0 with MAIN

//!PARAM rcas_strength
//!DESC How much it sharpens, from 0 (nothing) to 1 (AMD's maximum)
//!TYPE DYNAMIC float
//!MINIMUM 0.0
//!MAXIMUM 1.0
0.5

//!HOOK @HOOK@
//!BIND HOOKED
//!DESC FidelityFX RCAS sharpening
@COMPONENTS@

#if @LUMA_ONLY@
	#define COLOR float
	#define TEXEL(off) HOOKED_texOff(off).r
	#define OUTPUT_COLOR(c) vec4(c, 0.0, 0.0, 1.0)
	#define MAX3(c) (c)
#else
	#define COLOR vec3
	#define TEXEL(off) HOOKED_texOff(off).rgb
	#define OUTPUT_COLOR(c) vec4(c, 1.0)
	#define MAX3(c) max((c).r, max((c).g, (c).b))
#endif

#define RCAS_LIMIT (0.25 - (1.0 / 16.0)) // This is set at the limit of providing unnatural results for sharpening.

vec4 hook() {
	//    b
	//  d e f
	//    h
	COLOR b = TEXEL(vec2( 0.0, -1.0));
	COLOR d = TEXEL(vec2(-1.0,  0.0));
	COLOR e = TEXEL(vec2( 0.0,  0.0));
	COLOR f = TEXEL(vec2( 1.0,  0.0));
	COLOR h = TEXEL(vec2( 0.0,  1.0));

	// Min and max of the ring
	COLOR mn = min(min(b, d), min(f, h));
	COLOR mx = max(max(b, d), max(f, h));

	// The largest negative lobe that doesn't clip
	COLOR hitMin = min(mn, e) / max(4.0 * mx, COLOR(1.0e-5));
	COLOR hitMax = (COLOR(1.0) - max(mx, e)) / min(4.0 * mn - COLOR(4.0), COLOR(-1.0e-5));
	COLOR lobes = max(-hitMin, hitMax);
	float lobe = clamp(MAX3(lobes), -RCAS_LIMIT, 0.0) * rcas_strength;

	// Less of it on noise, such as the one video compression leaves
	COLOR noise = abs(0.25 * (b + d + f + h) - e) / max(max(mx, e) - min(mn, e), COLOR(1.0e-5));
	lobe *= 1.0 - 0.5 * clamp(MAX3(noise), 0.0, 1.0);

	return OUTPUT_COLOR((lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0));
}
