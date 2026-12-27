// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/connectionstats.h>

#include <string.h>

// Connecting and the first picture are not representative
#define SETTLING_SECONDS 5
// A longer gap between two updates is not a second of video, but a computer that was asleep
#define UPDATE_MAX_US 3000000

// A second is bad when a frame is lost or more than this part of its packets
#define BAD_PACKETS_PERCENT 1
// The console uses the bitrate when it sends more than this part of it. Still pictures need less
#define USED_PERCENT 60

#define LOWER_SECONDS_MIN 60
#define LOWER_BAD_PERCENT 5
#define LOWER_TO_PERCENT 70
#define LOWER_BITRATE_MIN 3000

#define RAISE_SECONDS_MIN 120
#define RAISE_BAD_ONE_IN 200
#define RAISE_TO_PERCENT_MAX 150
#define RAISE_TO_PERCENT_MIN 115
// Latency matters more than the picture: a bigger frame takes longer to arrive, and this is
// the most that a suggestion may cost
#define RAISE_ADDED_US_MAX 2000

CHIAKI_EXPORT ChiakiErrorCode chiaki_connection_stats_init(ChiakiConnectionStats *stats)
{
	memset(stats, 0, sizeof(*stats));
	return chiaki_mutex_init(&stats->mutex, false);
}

CHIAKI_EXPORT void chiaki_connection_stats_fini(ChiakiConnectionStats *stats)
{
	chiaki_mutex_fini(&stats->mutex);
}

CHIAKI_EXPORT void chiaki_connection_stats_frame_begin(ChiakiConnectionStats *stats, uint64_t now_us, uint32_t packets)
{
	if(!stats->enabled)
		return;
	stats->frame_start_us = now_us;
	stats->frame_packets = packets;
	stats->frame_whole = false;
}

CHIAKI_EXPORT void chiaki_connection_stats_frame_whole(ChiakiConnectionStats *stats, uint64_t now_us, uint64_t bytes)
{
	if(!stats->frame_packets)
		return;
	stats->frame_whole = true;
	stats->frame_arrival_us = now_us - stats->frame_start_us;
	stats->frame_bytes = bytes;
}

CHIAKI_EXPORT void chiaki_connection_stats_frame_end(ChiakiConnectionStats *stats, uint32_t packets_received, uint32_t frames_skipped)
{
	if(!stats->frame_packets)
		return;
	uint64_t step = stats->frame_arrival_us / CHIAKI_ARRIVAL_STEP_US;
	if(step >= CHIAKI_ARRIVAL_STEPS)
		step = CHIAKI_ARRIVAL_STEPS - 1;

	chiaki_mutex_lock(&stats->mutex);
	ChiakiConnectionCounters *counters = &stats->counters;
	counters->packets += stats->frame_packets;
	if(packets_received < stats->frame_packets)
		counters->packets_lost += stats->frame_packets - packets_received;
	counters->frames_failed += frames_skipped;
	if(stats->frame_whole)
	{
		counters->frames++;
		counters->bytes += stats->frame_bytes;
		counters->arrival[step]++;
	}
	else
		counters->frames_failed++;
	chiaki_mutex_unlock(&stats->mutex);

	stats->frame_packets = 0;
}

CHIAKI_EXPORT void chiaki_connection_stats_get(ChiakiConnectionStats *stats, ChiakiConnectionCounters *counters)
{
	chiaki_mutex_lock(&stats->mutex);
	*counters = stats->counters;
	chiaki_mutex_unlock(&stats->mutex);
}

// to += now - before
static void add_difference(ChiakiConnectionCounters *to, const ChiakiConnectionCounters *now, const ChiakiConnectionCounters *before)
{
	to->frames += now->frames - before->frames;
	to->frames_failed += now->frames_failed - before->frames_failed;
	to->packets += now->packets - before->packets;
	to->packets_lost += now->packets_lost - before->packets_lost;
	to->bytes += now->bytes - before->bytes;
	for(size_t i=0; i<CHIAKI_ARRIVAL_STEPS; i++)
		to->arrival[i] += now->arrival[i] - before->arrival[i];
}

// Time in which this part of the frames had arrived, rounded up to a step
static uint32_t arrival_percentile(const ChiakiConnectionCounters *counters, unsigned int percent)
{
	uint64_t wanted = (counters->frames * percent + 99) / 100;
	uint64_t frames = 0;
	if(!wanted)
		return 0;
	for(size_t i=0; i<CHIAKI_ARRIVAL_STEPS; i++)
	{
		frames += counters->arrival[i];
		if(frames >= wanted)
			return (uint32_t)(i + 1) * CHIAKI_ARRIVAL_STEP_US;
	}
	return CHIAKI_ARRIVAL_STEPS * CHIAKI_ARRIVAL_STEP_US;
}

CHIAKI_EXPORT void chiaki_bitrate_advisor_init(ChiakiBitrateAdvisor *advisor, uint32_t bitrate)
{
	memset(advisor, 0, sizeof(*advisor));
	advisor->bitrate = bitrate;
	advisor->settling = SETTLING_SECONDS;
}

CHIAKI_EXPORT void chiaki_bitrate_advisor_update(ChiakiBitrateAdvisor *advisor, const ChiakiConnectionCounters *counters, uint64_t now_us)
{
	ChiakiConnectionCounters second = { 0 };
	add_difference(&second, counters, &advisor->last);
	uint64_t elapsed_us = advisor->last_us ? now_us - advisor->last_us : 0;
	advisor->last = *counters;
	advisor->last_us = now_us;

	if(!elapsed_us || elapsed_us > UPDATE_MAX_US || second.frames + second.frames_failed == 0)
		return;
	if(advisor->settling)
	{
		advisor->settling--;
		return;
	}

	static const ChiakiConnectionCounters none = { 0 };
	add_difference(&advisor->total, &second, &none);
	advisor->seconds++;
	if(second.frames_failed || second.packets_lost * 100 > second.packets * BAD_PACKETS_PERCENT)
		advisor->seconds_bad++;
	// bits per us are Mbps
	if(second.bytes * 8 * 1000 * 100 >= (uint64_t)advisor->bitrate * USED_PERCENT * elapsed_us)
	{
		add_difference(&advisor->used, &second, &none);
		advisor->seconds_used++;
		advisor->used_us += elapsed_us;
	}
}

CHIAKI_EXPORT void chiaki_bitrate_advisor_result(const ChiakiBitrateAdvisor *advisor, uint32_t bitrate_max, ChiakiBitrateAdvice *advice)
{
	memset(advice, 0, sizeof(*advice));
	advice->arrival_p50_us = arrival_percentile(&advisor->used, 50);
	advice->arrival_p95_us = arrival_percentile(&advisor->used, 95);
	if(advisor->used_us)
		advice->used_kbps = (uint32_t)(advisor->used.bytes * 8 * 1000 / advisor->used_us);

	const uint64_t bitrate = advisor->bitrate;
	if(!bitrate || advisor->seconds < LOWER_SECONDS_MIN)
	{
		advice->reason = CHIAKI_BITRATE_ADVICE_TOO_SHORT;
		return;
	}

	if((uint64_t)advisor->seconds_bad * 100 >= (uint64_t)advisor->seconds * LOWER_BAD_PERCENT)
	{
		// To the nearest Mbps
		uint32_t lower = (uint32_t)((bitrate * LOWER_TO_PERCENT / 100 + 500) / 1000 * 1000);
		if(lower < LOWER_BITRATE_MIN)
			lower = LOWER_BITRATE_MIN;
		if(lower >= bitrate)
		{
			advice->reason = CHIAKI_BITRATE_ADVICE_AT_LIMIT;
			return;
		}
		advice->reason = CHIAKI_BITRATE_ADVICE_LOWER;
		advice->bitrate = lower;
		return;
	}

	if(advisor->seconds_bad > 1 + advisor->seconds / RAISE_BAD_ONE_IN)
	{
		advice->reason = CHIAKI_BITRATE_ADVICE_UNSTABLE;
		return;
	}
	if(advisor->seconds < RAISE_SECONDS_MIN)
	{
		advice->reason = CHIAKI_BITRATE_ADVICE_TOO_SHORT;
		return;
	}
	if(advisor->seconds_used < RAISE_SECONDS_MIN)
	{
		advice->reason = CHIAKI_BITRATE_ADVICE_NOT_USED;
		return;
	}

	const uint64_t enough = bitrate * RAISE_TO_PERCENT_MIN / 100;
	if(bitrate_max < enough)
	{
		advice->reason = CHIAKI_BITRATE_ADVICE_AT_LIMIT;
		return;
	}
	// At worst, the time a frame takes to arrive grows as much as its size
	uint64_t raised = bitrate * RAISE_TO_PERCENT_MAX / 100;
	uint64_t raised_for_latency = bitrate + bitrate * RAISE_ADDED_US_MAX / advice->arrival_p95_us;
	if(raised > raised_for_latency)
		raised = raised_for_latency;
	if(raised > bitrate_max)
		raised = bitrate_max;
	raised = raised / 1000 * 1000;
	if(raised < enough)
	{
		advice->reason = CHIAKI_BITRATE_ADVICE_SLOW;
		return;
	}
	advice->reason = CHIAKI_BITRATE_ADVICE_RAISE;
	advice->bitrate = (uint32_t)raised;
	advice->added_us = (uint32_t)(advice->arrival_p95_us * (raised - bitrate) / bitrate);
}

CHIAKI_EXPORT uint32_t chiaki_bitrate_advice_max(unsigned int height)
{
	if(height <= 360)
		return 8000;
	if(height <= 540)
		return 15000;
	if(height <= 720)
		return 30000;
	return 50000;
}

CHIAKI_EXPORT const char *chiaki_bitrate_advice_reason_string(ChiakiBitrateAdviceReason reason)
{
	switch(reason)
	{
		case CHIAKI_BITRATE_ADVICE_TOO_SHORT:
			return "too_short";
		case CHIAKI_BITRATE_ADVICE_LOWER:
			return "lower";
		case CHIAKI_BITRATE_ADVICE_UNSTABLE:
			return "unstable";
		case CHIAKI_BITRATE_ADVICE_NOT_USED:
			return "not_used";
		case CHIAKI_BITRATE_ADVICE_SLOW:
			return "slow_arrival";
		case CHIAKI_BITRATE_ADVICE_AT_LIMIT:
			return "at_limit";
		case CHIAKI_BITRATE_ADVICE_RAISE:
			return "raise";
	}
	return "unknown";
}
