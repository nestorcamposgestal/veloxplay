// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LATENCYSUMMARY_H
#define CHIAKI_LATENCYSUMMARY_H

#include <chiaki/log.h>

#include <cstdint>

/**
 * Every 10 s of a stream, writes one "[latency-summary]" line to the session log with the
 * mean and 95th percentile of each stage a video frame goes through in this app:
 *
 *  decode  packet handed to the decoder -> decoded frame ready for the window
 *  queue   frame ready -> picked up by the render thread
 *  render  picked up -> rendered and ready to submit (swapchain acquire wait excluded)
 *  present swapchain acquire wait + submit + swap until the present call returns
 *  total   packet handed to the decoder -> present call returned
 *
 * and, apart from those because it overlaps them:
 *
 *  gpu     time the graphics card spent on the video frame (scaling, colour, sharpening)
 *
 * plus the upscaler in use, the frames lost before decoding, the frames replaced before they were shown
 * and the times that the last frame was drawn again without a new one, for the interface.
 *
 * Recording is lock-free (relaxed atomics into fixed arrays), so the video threads never wait
 * on it; the percentiles are computed on the reporter's own thread.
 */
namespace LatencySummary
{
	/// Timestamps of one frame on its way to the screen, all from chiaki_time_now_monotonic_us().
	struct FrameTiming
	{
		uint64_t sample_us = 0;  // packet handed to the decoder (0 if unknown)
		uint64_t ready_us = 0;   // decoded frame ready, handed to the window
		uint64_t pickup_us = 0;  // render thread took it
		uint64_t acquire_wait_us = 0; // time blocked in pl_swapchain_start_frame for it
		uint64_t render_done_us = 0;  // rendered, about to submit
		bool valid = false;
	};

	/// Start a new summary for a session. Lines go to log.
	void Start(ChiakiLog *log);

	/// Write the last partial window and stop. Call while log is still valid.
	void Stop();

	/// Decoded frame ready: decode time = ready_us - sample_us.
	void RecordDecoded(uint64_t sample_us, uint64_t ready_us);

	/// Frame presented: queue, render, present and total times.
	void RecordPresented(const FrameTiming &timing, uint64_t present_complete_us);

	/// Time the graphics card spent on one video frame, if it reports it.
	void RecordGpu(uint64_t gpu_us);

	/// Name of the upscaler in use, or "none". It must be a string literal.
	void SetUpscaler(const char *name);

	/// Frames lost before decoding (network / decoder), as reported by the decoder.
	void AddLost(int frames);

	/// Frames decoded but replaced by a newer one before they were rendered.
	void AddReplaced(int frames);

	/// A frame was drawn again without a new one.
	void AddRepeated();

	/// Averages since the last call, for the menu and the statistics. 0 if there were no frames.
	struct Live
	{
		double fps = 0.0;
		double total_ms = 0.0;
		double gpu_ms = 0.0;
		const char *upscaler = "none";
	};
	Live TakeLive();

	/// Whether frames go straight to the renderer (direct) or through the libplacebo queue.
	void SetDirectPath(bool direct);
}

#endif // CHIAKI_LATENCYSUMMARY_H
