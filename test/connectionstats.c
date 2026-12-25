// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <munit.h>

#include <chiaki/connectionstats.h>
#include <chiaki/session.h>
#include <chiaki/time.h>

#include <stdlib.h>
#include <string.h>

#include "test_log.h"

#define FPS 60
#define SECOND_US 1000000

typedef struct
{
	unsigned int seconds;
	unsigned int lossy_every; // one second of so many loses a frame, 0 for none
	unsigned int kbps; // sent by the console
	unsigned int arrival_us;
} Play;

static void play(ChiakiBitrateAdvisor *advisor, ChiakiConnectionStats *stats, uint64_t *now_us, Play play)
{
	const uint32_t packets = 40;
	for(unsigned int second=0; second<play.seconds; second++)
	{
		const bool lossy = play.lossy_every && second % play.lossy_every == play.lossy_every - 1;
		for(unsigned int frame=0; frame<FPS; frame++)
		{
			chiaki_connection_stats_frame_begin(stats, *now_us, packets);
			if(!lossy || frame)
				chiaki_connection_stats_frame_whole(stats, *now_us + play.arrival_us, play.kbps * 1000 / 8 / FPS);
			chiaki_connection_stats_frame_end(stats, lossy && !frame ? packets / 2 : packets, 0);
		}
		*now_us += SECOND_US;
		ChiakiConnectionCounters counters;
		chiaki_connection_stats_get(stats, &counters);
		chiaki_bitrate_advisor_update(advisor, &counters, *now_us);
	}
}

static ChiakiBitrateAdvice advise(uint32_t bitrate, uint32_t bitrate_max, Play p)
{
	ChiakiConnectionStats stats;
	munit_assert_int(chiaki_connection_stats_init(&stats), ==, CHIAKI_ERR_SUCCESS);
	stats.enabled = true;
	ChiakiBitrateAdvisor advisor;
	chiaki_bitrate_advisor_init(&advisor, bitrate);
	uint64_t now_us = 5 * SECOND_US;
	play(&advisor, &stats, &now_us, p);
	ChiakiBitrateAdvice advice;
	chiaki_bitrate_advisor_result(&advisor, bitrate_max, &advice);
	chiaki_connection_stats_fini(&stats);
	return advice;
}

static MunitResult test_raise(const MunitParameter params[], void *user)
{
	// A clean and quick connection: half as much again
	ChiakiBitrateAdvice advice = advise(15000, 50000, (Play){ 300, 0, 14000, 1100 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_RAISE);
	munit_assert_uint32(advice.bitrate, ==, 22000);
	munit_assert_uint32(advice.arrival_p95_us, ==, 1250);
	munit_assert_uint32(advice.added_us, ==, 1250 * 7 / 15);
	munit_assert_uint32(advice.used_kbps, >=, 13900);
	munit_assert_uint32(advice.used_kbps, <=, 14000);

	// The slower the frames arrive, the smaller the step, so as not to delay them
	advice = advise(15000, 50000, (Play){ 300, 0, 14000, 7900 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_RAISE);
	munit_assert_uint32(advice.bitrate, ==, 18000);
	munit_assert_uint32(advice.added_us, <=, 2000);
	advice = advise(15000, 50000, (Play){ 300, 0, 14000, 14000 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_SLOW);
	munit_assert_uint32(advice.bitrate, ==, 0);

	// Never beyond the limit, nor for a step that would not be noticed
	advice = advise(40000, 50000, (Play){ 300, 0, 39000, 1100 });
	munit_assert_uint32(advice.bitrate, ==, 50000);
	advice = advise(45000, 50000, (Play){ 300, 0, 44000, 1100 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_AT_LIMIT);
	munit_assert_uint32(advice.bitrate, ==, 0);
	return MUNIT_OK;
}

static MunitResult test_lower(const MunitParameter params[], void *user)
{
	ChiakiBitrateAdvice advice = advise(30000, 50000, (Play){ 300, 10, 20000, 5000 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_LOWER);
	munit_assert_uint32(advice.bitrate, ==, 21000);
	munit_assert_uint32(advice.added_us, ==, 0);

	// Also when the console has already gone down by itself
	advice = advise(30000, 50000, (Play){ 300, 10, 4000, 5000 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_LOWER);

	advice = advise(7000, 50000, (Play){ 300, 10, 7000, 5000 });
	munit_assert_uint32(advice.bitrate, ==, 5000);

	advice = advise(3000, 50000, (Play){ 300, 2, 3000, 5000 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_AT_LIMIT);
	munit_assert_uint32(advice.bitrate, ==, 0);
	return MUNIT_OK;
}

static MunitResult test_stay(const MunitParameter params[], void *user)
{
	// Some loss
	ChiakiBitrateAdvice advice = advise(15000, 50000, (Play){ 300, 40, 14000, 1100 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_UNSTABLE);
	// Too short, lossy or not
	advice = advise(15000, 50000, (Play){ 60, 2, 14000, 1100 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_TOO_SHORT);
	advice = advise(15000, 50000, (Play){ 110, 0, 14000, 1100 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_TOO_SHORT);
	advice = advise(15000, 50000, (Play){ 0, 0, 0, 0 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_TOO_SHORT);
	// A still picture says nothing about what the connection can take
	advice = advise(15000, 50000, (Play){ 900, 0, 5000, 1100 });
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_NOT_USED);
	munit_assert_uint32(advice.bitrate, ==, 0);
	return MUNIT_OK;
}

static MunitResult test_pauses(const MunitParameter params[], void *user)
{
	ChiakiConnectionStats stats;
	munit_assert_int(chiaki_connection_stats_init(&stats), ==, CHIAKI_ERR_SUCCESS);
	stats.enabled = true;
	ChiakiBitrateAdvisor advisor;
	chiaki_bitrate_advisor_init(&advisor, 15000);
	uint64_t now_us = SECOND_US;

	// The loss of the first seconds is not counted
	play(&advisor, &stats, &now_us, (Play){ 5, 1, 14000, 1100 });
	munit_assert_uint32(advisor.seconds, ==, 0);
	play(&advisor, &stats, &now_us, (Play){ 101, 0, 14000, 1100 });
	munit_assert_uint32(advisor.seconds, ==, 100);

	// Seconds without video, and the one after the computer was asleep
	ChiakiConnectionCounters counters;
	chiaki_connection_stats_get(&stats, &counters);
	for(size_t i=0; i<10; i++)
		chiaki_bitrate_advisor_update(&advisor, &counters, now_us += SECOND_US);
	now_us += 3600ull * SECOND_US;
	play(&advisor, &stats, &now_us, (Play){ 1, 1, 14000, 1100 });
	munit_assert_uint32(advisor.seconds, ==, 100);
	munit_assert_uint32(advisor.seconds_bad, ==, 0);

	play(&advisor, &stats, &now_us, (Play){ 20, 0, 14000, 1100 });
	ChiakiBitrateAdvice advice;
	chiaki_bitrate_advisor_result(&advisor, 50000, &advice);
	munit_assert_int(advice.reason, ==, CHIAKI_BITRATE_ADVICE_RAISE);
	chiaki_connection_stats_fini(&stats);
	return MUNIT_OK;
}

static MunitResult test_counters(const MunitParameter params[], void *user)
{
	ChiakiConnectionStats stats;
	munit_assert_int(chiaki_connection_stats_init(&stats), ==, CHIAKI_ERR_SUCCESS);
	stats.enabled = true;

	chiaki_connection_stats_frame_end(&stats, 0, 0); // before the first one
	chiaki_connection_stats_frame_begin(&stats, 1000, 10);
	chiaki_connection_stats_frame_whole(&stats, 1500, 5000);
	chiaki_connection_stats_frame_end(&stats, 9, 0); // one packet was repaired
	chiaki_connection_stats_frame_begin(&stats, 17000, 20);
	chiaki_connection_stats_frame_end(&stats, 5, 2);
	chiaki_connection_stats_frame_begin(&stats, 34000, 10);
	chiaki_connection_stats_frame_whole(&stats, 99000, 6000);
	chiaki_connection_stats_frame_end(&stats, 10, 0);

	ChiakiConnectionCounters counters;
	chiaki_connection_stats_get(&stats, &counters);
	munit_assert_uint64(counters.frames, ==, 2);
	munit_assert_uint64(counters.frames_failed, ==, 3);
	munit_assert_uint64(counters.packets, ==, 40);
	munit_assert_uint64(counters.packets_lost, ==, 16);
	munit_assert_uint64(counters.bytes, ==, 11000);
	munit_assert_uint32(counters.arrival[2], ==, 1);
	munit_assert_uint32(counters.arrival[CHIAKI_ARRIVAL_STEPS - 1], ==, 1);
	chiaki_connection_stats_fini(&stats);
	return MUNIT_OK;
}

#define UNIT_SIZE 0x100

static void receive(ChiakiVideoReceiver *receiver, uint16_t frame, uint16_t unit)
{
	uint8_t data[UNIT_SIZE] = { 0 };
	ChiakiTakionAVPacket packet = { 0 };
	packet.is_video = true;
	packet.frame_index = frame;
	packet.unit_index = unit;
	packet.units_in_frame_total = 4;
	packet.units_in_frame_fec = 1;
	packet.data = data;
	packet.data_size = sizeof(data);
	chiaki_video_receiver_av_packet(receiver, &packet);
}

static MunitResult test_video_receiver(const MunitParameter params[], void *user)
{
	ChiakiSession *session = calloc(1, sizeof(ChiakiSession));
	munit_assert_not_null(session);
	session->log = get_test_log();
	ChiakiConnectionStats *stats = &session->stream_connection.connection_stats;
	munit_assert_int(chiaki_connection_stats_init(stats), ==, CHIAKI_ERR_SUCCESS);
	ChiakiVideoReceiver receiver;
	chiaki_video_receiver_init(&receiver, session, NULL);
	ChiakiVideoProfile profile = { 1920, 1080, 0, NULL };
	profile.header = calloc(1, 64);
	profile.header_sz = 1;
	chiaki_video_receiver_stream_info(&receiver, &profile, 1);

	// Nothing is counted until it is asked for
	for(uint16_t frame=1; frame<4; frame++)
		for(uint16_t unit=0; unit<4; unit++)
			receive(&receiver, frame, unit);
	ChiakiConnectionCounters counters;
	chiaki_connection_stats_get(stats, &counters);
	const ChiakiConnectionCounters none = { 0 };
	munit_assert_memory_equal(sizeof(none), &counters, &none);
	stats->enabled = true;

	// The first frame whole, the second one with a packet repaired, and the third one slow
	for(uint16_t unit=0; unit<4; unit++)
		receive(&receiver, 4, unit);
	receive(&receiver, 5, 0);
	receive(&receiver, 5, 2);
	receive(&receiver, 5, 3);
	receive(&receiver, 6, 0);
	const uint64_t start_us = chiaki_time_now_monotonic_us();
	while(chiaki_time_now_monotonic_us() - start_us < 3000)
		;
	receive(&receiver, 6, 1);
	receive(&receiver, 6, 2);
	receive(&receiver, 6, 3);
	receive(&receiver, 7, 0);

	chiaki_connection_stats_get(stats, &counters);
	munit_assert_uint64(counters.frames, ==, 3);
	munit_assert_uint64(counters.frames_failed, ==, 0);
	munit_assert_uint64(counters.packets, ==, 12);
	munit_assert_uint64(counters.packets_lost, ==, 1);
	munit_assert_uint64(counters.bytes, ==, 3 * 3 * (UNIT_SIZE - 2));
	uint32_t slow = 0;
	for(size_t i=3000/CHIAKI_ARRIVAL_STEP_US; i<CHIAKI_ARRIVAL_STEPS; i++)
		slow += counters.arrival[i];
	munit_assert_uint32(slow, >=, 1);

	chiaki_video_receiver_fini(&receiver);
	chiaki_connection_stats_fini(stats);
	free(session);
	return MUNIT_OK;
}

#define TEST(name) { "/" #name, test_##name, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }

MunitTest tests_connection_stats[] = {
	TEST(counters),
	TEST(raise),
	TEST(lower),
	TEST(stay),
	TEST(pauses),
	TEST(video_receiver),
	{ NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};
