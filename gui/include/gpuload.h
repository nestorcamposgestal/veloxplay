// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GPULOAD_H
#define CHIAKI_GPULOAD_H

#include <cstdint>

/**
 * Tells whether the picture settings are too much for the graphics card: it needs a good part of the
 * time there is for each frame of the video, and frames are skipped because of that. Only with both,
 * as a slow network skips frames too, and a card that saves power takes longer without skipping any.
 *
 * It decides after a few seconds in a row, so that a moment of trouble changes nothing.
 */
class GpuLoad
{
	public:
		/// After the settings or the window changed: the first moments with the new ones don't count.
		void Reset() { *this = GpuLoad(); }

		/**
		 * A picture was drawn.
		 *
		 * @param gpu_us what the graphics card spent on it, or 0 if it didn't tell
		 * @param frame_us time from one frame of the video to the next
		 * @param arrived frames of the video that arrived since the start of the app
		 * @param shown_known whether first can be trusted
		 * @param first whether this is the first time that this frame of the video is drawn
		 */
		void Drawn(uint64_t now_us, uint64_t gpu_us, uint64_t frame_us, uint32_t arrived, bool shown_known, bool first)
		{
			if(!window_start_us)
			{
				window_start_us = now_us;
				window_arrived = arrived;
				return;
			}
			if(gpu_us)
			{
				gpu_sum_us += gpu_us;
				gpu_count++;
			}
			if(first)
				shown++;
			if(now_us - window_start_us < WINDOW_US)
				return;

			const uint32_t arrived_count = arrived - window_arrived;
			if(!arrived_count)
			{
				// Without video, as while it connects, there is nothing to keep up with, and a card
				// with so little to do slows down
				Reset();
				return;
			}
			if(settling)
				settling = false;
			else if(gpu_count)
			{
				const uint64_t gpu_average_us = gpu_sum_us / gpu_count;
				const bool bad = shown_known
					? shown * 100ull < arrived_count * static_cast<uint64_t>(SHOWN_PERCENT)
						&& gpu_average_us * 100 >= frame_us * BUSY_PERCENT
					: gpu_average_us >= frame_us;
				streak = bad == last_bad ? streak + 1 : 1;
				last_bad = bad;
				if(streak >= WINDOWS)
					too_much = bad;
			}
			window_start_us = now_us;
			window_arrived = arrived;
			gpu_sum_us = 0;
			gpu_count = 0;
			shown = 0;
		}

		bool TooMuch() const { return too_much; }

	private:
		static constexpr uint64_t WINDOW_US = 1000000;
		static constexpr unsigned int WINDOWS = 3;
		static constexpr unsigned int SHOWN_PERCENT = 90;
		// Not all the time from one frame to the next is for drawing: a frame that isn't ready when the
		// screen refreshes waits for the next refresh, and an integrated card at 4K skipped a quarter of
		// them with 12 ms of 16.7
		static constexpr unsigned int BUSY_PERCENT = 60;

		uint64_t window_start_us = 0;
		uint32_t window_arrived = 0;
		uint64_t gpu_sum_us = 0;
		uint32_t gpu_count = 0;
		uint32_t shown = 0;
		unsigned int streak = 0;
		bool settling = true;
		bool last_bad = false;
		bool too_much = false;
};

#endif // CHIAKI_GPULOAD_H
