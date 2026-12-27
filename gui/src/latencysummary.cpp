// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "latencysummary.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

namespace LatencySummary
{
namespace
{

enum Stage
{
	StageDecode,
	StageQueue,
	StageRender,
	StagePresent,
	StageTotal,
	StageGpu,
	StageCount
};

const char *const stage_names[StageCount] = { "decode", "queue", "render", "present", "total", "gpu" };

// 10 s at 240 fps is 2400 frames; anything past this in one window is counted but not sampled
constexpr uint32_t kCapacity = 4096;
constexpr std::chrono::seconds kInterval(10);

struct Bank
{
	std::atomic<uint32_t> count[StageCount];
	std::atomic<uint32_t> samples[StageCount][kCapacity];
	std::atomic<int64_t> lost;
	std::atomic<int64_t> replaced;
	std::atomic<int64_t> repeated;
};

// Two banks: the video threads write into the active one while the reporter reads the other.
// Static storage, so every atomic starts at zero.
Bank banks[2];
std::atomic<int> active_bank(0);
std::atomic<bool> recording(false);
std::atomic<int> direct_path(-1);
std::atomic<const char *> upscaler("none");

// Running sums for TakeLive()
std::atomic<uint64_t> live_sum[StageCount];
std::atomic<uint32_t> live_count[StageCount];
// When it was called last; it is only called from the interface
std::chrono::steady_clock::time_point live_start;

std::mutex control_mutex;
std::condition_variable control_cond;
bool stop_requested = false;
// Heap-allocated and never destroyed by a static destructor: a joinable std::thread destroyed
// at exit would call std::terminate if the app quit without ending the session first.
std::thread *reporter = nullptr;
ChiakiLog *summary_log = nullptr;

void resetBank(Bank &bank)
{
	for(int stage = 0; stage < StageCount; stage++)
		bank.count[stage].store(0, std::memory_order_relaxed);
	bank.lost.store(0, std::memory_order_relaxed);
	bank.replaced.store(0, std::memory_order_relaxed);
	bank.repeated.store(0, std::memory_order_relaxed);
}

void record(Stage stage, uint64_t us)
{
	if(!recording.load(std::memory_order_relaxed))
		return;
	live_sum[stage].fetch_add(us, std::memory_order_relaxed);
	live_count[stage].fetch_add(1, std::memory_order_relaxed);
	Bank &bank = banks[active_bank.load(std::memory_order_acquire)];
	const uint32_t index = bank.count[stage].fetch_add(1, std::memory_order_relaxed);
	if(index < kCapacity)
		bank.samples[stage][index].store(us > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(us), std::memory_order_relaxed);
}

void report(ChiakiLog *log, Bank &bank, double window_s, bool final_window)
{
	uint32_t counts[StageCount];
	bool any = false;
	for(int stage = 0; stage < StageCount; stage++)
	{
		counts[stage] = bank.count[stage].load(std::memory_order_relaxed);
		any = any || counts[stage] > 0;
	}
	const int64_t lost = bank.lost.load(std::memory_order_relaxed);
	const int64_t replaced = bank.replaced.load(std::memory_order_relaxed);
	if(final_window && !any && lost == 0 && replaced == 0)
		return;

	const int path = direct_path.load(std::memory_order_relaxed);
	char line[1024];
	size_t len = 0;
	auto append = [&](const char *fmt, auto... args) {
		if(len >= sizeof(line))
			return;
		const int written = std::snprintf(line + len, sizeof(line) - len, fmt, args...);
		if(written > 0)
			len += static_cast<size_t>(written);
	};

	append("[latency-summary] window_s=%.1f%s path=%s frames=%u decoded=%u",
		window_s,
		final_window ? " final=1" : "",
		path == 1 ? "direct" : (path == 0 ? "queue" : "unknown"),
		counts[StagePresent],
		counts[StageDecode]);

	std::vector<uint32_t> values;
	values.reserve(kCapacity);
	bool capped = false;
	for(int stage = 0; stage < StageCount; stage++)
	{
		const uint32_t n = std::min(counts[stage], kCapacity);
		capped = capped || counts[stage] > kCapacity;
		if(n == 0)
		{
			append(" %s_avg_ms=n/a %s_p95_ms=n/a", stage_names[stage], stage_names[stage]);
			continue;
		}
		values.clear();
		uint64_t sum = 0;
		for(uint32_t i = 0; i < n; i++)
		{
			const uint32_t v = bank.samples[stage][i].load(std::memory_order_relaxed);
			values.push_back(v);
			sum += v;
		}
		// nearest-rank 95th percentile
		const size_t p95_index = static_cast<size_t>((static_cast<uint64_t>(n) * 95 + 99) / 100) - 1;
		std::nth_element(values.begin(), values.begin() + p95_index, values.end());
		append(" %s_avg_ms=%.2f %s_p95_ms=%.2f",
			stage_names[stage], static_cast<double>(sum) / n / 1000.0,
			stage_names[stage], values[p95_index] / 1000.0);
	}
	append(" upscaler=%s lost=%lld replaced=%lld repeated=%lld", upscaler.load(std::memory_order_relaxed), static_cast<long long>(lost),
		static_cast<long long>(replaced), static_cast<long long>(bank.repeated.load(std::memory_order_relaxed)));
	if(capped)
		append("%s", " capped=1");

	CHIAKI_LOGI(log, "%s", line);
}

void reporterMain()
{
	auto window_start = std::chrono::steady_clock::now();
	std::unique_lock<std::mutex> lock(control_mutex);
	ChiakiLog *log = summary_log;
	while(true)
	{
		const bool stopping = control_cond.wait_until(lock, window_start + kInterval, [] { return stop_requested; });
		const auto now = std::chrono::steady_clock::now();
		const double window_s = std::chrono::duration<double>(now - window_start).count();
		window_start = now;

		// Swap banks: new samples go to the other one, cleared first.
		const int old_bank = active_bank.load(std::memory_order_relaxed);
		resetBank(banks[1 - old_bank]);
		active_bank.store(1 - old_bank, std::memory_order_release);
		lock.unlock();

		// A writer that picked the old bank just before the swap is a few instructions from done
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
		if(log)
			report(log, banks[old_bank], window_s, stopping);

		lock.lock();
		if(stopping)
			break;
	}
}

} // namespace

void Start(ChiakiLog *log)
{
	Stop();
	std::lock_guard<std::mutex> lock(control_mutex);
	summary_log = log;
	resetBank(banks[0]);
	resetBank(banks[1]);
	active_bank.store(0, std::memory_order_relaxed);
	direct_path.store(-1, std::memory_order_relaxed);
	stop_requested = false;
	recording.store(true, std::memory_order_release);
	reporter = new std::thread(reporterMain);
}

void Stop()
{
	std::thread *thread = nullptr;
	{
		std::lock_guard<std::mutex> lock(control_mutex);
		if(!reporter)
			return;
		stop_requested = true;
		thread = reporter;
		reporter = nullptr;
	}
	control_cond.notify_all();
	thread->join();
	delete thread;
	recording.store(false, std::memory_order_relaxed);
	std::lock_guard<std::mutex> lock(control_mutex);
	summary_log = nullptr;
}

void RecordDecoded(uint64_t sample_us, uint64_t ready_us)
{
	if(sample_us && ready_us >= sample_us)
		record(StageDecode, ready_us - sample_us);
}

void RecordPresented(const FrameTiming &timing, uint64_t present_complete_us)
{
	if(!timing.valid || !recording.load(std::memory_order_relaxed))
		return;
	if(timing.pickup_us >= timing.ready_us)
		record(StageQueue, timing.pickup_us - timing.ready_us);
	if(timing.render_done_us >= timing.pickup_us)
	{
		uint64_t render_us = timing.render_done_us - timing.pickup_us;
		render_us = render_us > timing.acquire_wait_us ? render_us - timing.acquire_wait_us : 0;
		record(StageRender, render_us);
	}
	if(present_complete_us >= timing.render_done_us)
		record(StagePresent, timing.acquire_wait_us + (present_complete_us - timing.render_done_us));
	if(timing.sample_us && present_complete_us >= timing.sample_us)
		record(StageTotal, present_complete_us - timing.sample_us);
}

void RecordGpu(uint64_t gpu_us)
{
	if(gpu_us > 0)
		record(StageGpu, gpu_us);
}

void SetUpscaler(const char *name)
{
	upscaler.store(name, std::memory_order_relaxed);
}

Live TakeLive()
{
	auto take = [](Stage stage) {
		const uint32_t count = live_count[stage].exchange(0, std::memory_order_relaxed);
		const uint64_t sum = live_sum[stage].exchange(0, std::memory_order_relaxed);
		return count ? static_cast<double>(sum) / count / 1000.0 : 0.0;
	};
	const auto now = std::chrono::steady_clock::now();
	const double elapsed_s = std::chrono::duration<double>(now - live_start).count();
	live_start = now;
	Live live;
	if(elapsed_s > 0)
		live.fps = live_count[StageTotal].load(std::memory_order_relaxed) / elapsed_s;
	live.total_ms = take(StageTotal);
	live.gpu_ms = take(StageGpu);
	live.upscaler = upscaler.load(std::memory_order_relaxed);
	return live;
}

void AddLost(int frames)
{
	if(frames <= 0 || !recording.load(std::memory_order_relaxed))
		return;
	banks[active_bank.load(std::memory_order_acquire)].lost.fetch_add(frames, std::memory_order_relaxed);
}

void AddReplaced(int frames)
{
	if(frames <= 0 || !recording.load(std::memory_order_relaxed))
		return;
	banks[active_bank.load(std::memory_order_acquire)].replaced.fetch_add(frames, std::memory_order_relaxed);
}

void AddRepeated()
{
	if(recording.load(std::memory_order_relaxed))
		banks[active_bank.load(std::memory_order_acquire)].repeated.fetch_add(1, std::memory_order_relaxed);
}

void SetDirectPath(bool direct)
{
	direct_path.store(direct ? 1 : 0, std::memory_order_relaxed);
}

} // namespace LatencySummary
