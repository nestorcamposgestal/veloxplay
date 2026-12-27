// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CONNECTIONSTATS_H
#define CHIAKI_CONNECTIONSTATS_H

#include "common.h"
#include "thread.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * How the video reaches this device during a session, and the bitrate that suits the connection.
 *
 * The console takes a maximum bitrate only when the stream starts, so all this can do is to look
 * at a whole session and suggest a value for the next one.
 */

#define CHIAKI_ARRIVAL_STEP_US 250
#define CHIAKI_ARRIVAL_STEPS 128 // the last one also counts whatever took longer

typedef struct chiaki_connection_counters_t
{
	uint64_t frames; // received whole, or repaired
	uint64_t frames_failed; // not received, or with too much missing to repair
	uint64_t packets; // that the received frames had, error correction included
	uint64_t packets_lost;
	uint64_t bytes; // of video, without error correction
	uint32_t arrival[CHIAKI_ARRIVAL_STEPS]; // frames by the time from their first packet until they were whole
} ChiakiConnectionCounters;

typedef struct chiaki_connection_stats_t
{
	bool enabled; // to be set before the stream starts. Nothing is counted otherwise

	ChiakiMutex mutex; // protects counters
	ChiakiConnectionCounters counters;

	// The frame being received, only for the thread that receives it
	uint64_t frame_start_us;
	uint32_t frame_packets; // 0 if there is none
	bool frame_whole;
	uint64_t frame_arrival_us;
	uint64_t frame_bytes;
} ChiakiConnectionStats;

CHIAKI_EXPORT ChiakiErrorCode chiaki_connection_stats_init(ChiakiConnectionStats *stats);
CHIAKI_EXPORT void chiaki_connection_stats_fini(ChiakiConnectionStats *stats);

/** The first packet of a frame is here. @param packets the ones the frame has, error correction included */
CHIAKI_EXPORT void chiaki_connection_stats_frame_begin(ChiakiConnectionStats *stats, uint64_t now_us, uint32_t packets);
/** There are enough packets for the whole frame */
CHIAKI_EXPORT void chiaki_connection_stats_frame_whole(ChiakiConnectionStats *stats, uint64_t now_us, uint64_t bytes);
/** No more packets of the frame are expected. @param frames_skipped frames after it of which nothing came */
CHIAKI_EXPORT void chiaki_connection_stats_frame_end(ChiakiConnectionStats *stats, uint32_t packets_received, uint32_t frames_skipped);

CHIAKI_EXPORT void chiaki_connection_stats_get(ChiakiConnectionStats *stats, ChiakiConnectionCounters *counters);

typedef struct chiaki_bitrate_advisor_t
{
	uint32_t bitrate; // kbps asked of the console
	uint64_t last_us;
	ChiakiConnectionCounters last;
	uint32_t settling; // seconds left before it starts to count
	uint32_t seconds;
	uint32_t seconds_bad; // with frames or too many packets lost
	uint32_t seconds_used; // in which the console used most of the bitrate
	uint64_t used_us;
	ChiakiConnectionCounters total;
	ChiakiConnectionCounters used; // the part of total in seconds_used
} ChiakiBitrateAdvisor;

typedef enum chiaki_bitrate_advice_reason_t
{
	CHIAKI_BITRATE_ADVICE_TOO_SHORT, // not enough video to tell
	CHIAKI_BITRATE_ADVICE_LOWER, // too much is lost
	CHIAKI_BITRATE_ADVICE_UNSTABLE, // something is lost, but not so much as to lower it
	CHIAKI_BITRATE_ADVICE_NOT_USED, // the console hardly reached the bitrate, so more is untested
	CHIAKI_BITRATE_ADVICE_SLOW, // more would delay the frames too much
	CHIAKI_BITRATE_ADVICE_AT_LIMIT, // already as high, or as low, as it is suggested
	CHIAKI_BITRATE_ADVICE_RAISE // there is room for more
} ChiakiBitrateAdviceReason;

typedef struct chiaki_bitrate_advice_t
{
	ChiakiBitrateAdviceReason reason;
	uint32_t bitrate; // kbps to use instead, 0 to stay
	uint32_t added_us; // the most that a frame would take longer to arrive with it
	uint32_t used_kbps; // average while the console used most of the bitrate
	uint32_t arrival_p50_us; // of the frames in that time
	uint32_t arrival_p95_us;
} ChiakiBitrateAdvice;

CHIAKI_EXPORT void chiaki_bitrate_advisor_init(ChiakiBitrateAdvisor *advisor, uint32_t bitrate);
/** To be called about once a second during the stream */
CHIAKI_EXPORT void chiaki_bitrate_advisor_update(ChiakiBitrateAdvisor *advisor, const ChiakiConnectionCounters *counters, uint64_t now_us);
/** @param bitrate_max kbps that it won't suggest to exceed */
CHIAKI_EXPORT void chiaki_bitrate_advisor_result(const ChiakiBitrateAdvisor *advisor, uint32_t bitrate_max, ChiakiBitrateAdvice *advice);
/** Bitrate from which more makes no visible difference, in kbps */
CHIAKI_EXPORT uint32_t chiaki_bitrate_advice_max(unsigned int height);
CHIAKI_EXPORT const char *chiaki_bitrate_advice_reason_string(ChiakiBitrateAdviceReason reason);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_CONNECTIONSTATS_H
