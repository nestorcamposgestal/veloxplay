// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "rendertest.h"
#include "d3d11backend.h"

#include <QLoggingCategory>
#include <QRandomGenerator>

#include <chiaki/time.h>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#ifdef Q_OS_WIN
#include <libavutil/hwcontext_d3d11va.h>
#endif
}

Q_DECLARE_LOGGING_CATEGORY(chiakiGui);

void RenderTest::stop()
{
	requestInterruption();
	wait();
}

void RenderTest::run()
{
	const double fps = qEnvironmentVariable("CHIAKI_RENDER_TEST_FPS", QStringLiteral("60")).toDouble();
	const double seconds = qEnvironmentVariable("CHIAKI_RENDER_TEST_SECONDS", QStringLiteral("0")).toDouble();
	uint64_t next_us = chiaki_time_now_monotonic_us();
	end_us = seconds > 0 ? next_us + static_cast<uint64_t>(seconds * 1000000.0) : 0;
	while(!isInterruptionRequested() && playOnce(1000000.0 / qMax(1.0, fps), next_us))
		;
}

bool RenderTest::playOnce(double interval_us, uint64_t &next_us)
{
	AVFormatContext *input = nullptr;
	if(avformat_open_input(&input, videoFile().constData(), nullptr, nullptr) < 0)
	{
		qCCritical(chiakiGui) << "[render-test] can't open" << videoFile();
		return false;
	}
	AVPacket *packet = av_packet_alloc();
	while(!isInterruptionRequested() && av_read_frame(input, packet) >= 0)
	{
		const uint64_t now_us = chiaki_time_now_monotonic_us();
		if(end_us && now_us >= end_us)
			requestInterruption();
		// Frames from a network don't come at even intervals
		static const uint32_t jitter_us = static_cast<uint32_t>(qMax(0, qEnvironmentVariableIntValue("CHIAKI_RENDER_TEST_JITTER_US")));
		const uint64_t due_us = next_us + (jitter_us ? QRandomGenerator::global()->bounded(jitter_us) : 0);
		if(due_us > now_us)
			QThread::usleep(static_cast<unsigned long>(due_us - now_us));
		next_us += static_cast<uint64_t>(interval_us);
		static const uint64_t arrival_us = qEnvironmentVariableIntValue("CHIAKI_RENDER_TEST_ARRIVAL_US");
		static const uint64_t lose = qEnvironmentVariableIntValue("CHIAKI_RENDER_TEST_LOSE");
		const bool lost = lose && ++frames % lose == 0;
		const uint32_t packets = 1 + static_cast<uint32_t>(packet->size) / 1400;
		chiaki_connection_stats_frame_begin(stats, now_us, packets);
		if(!lost)
			chiaki_connection_stats_frame_whole(stats, now_us + arrival_us, static_cast<uint64_t>(packet->size));
		chiaki_connection_stats_frame_end(stats, lost ? 0 : packets, 0);
		cb(packet->data, static_cast<size_t>(packet->size), 0, false, cb_user);
		av_packet_unref(packet);
	}
	av_packet_free(&packet);
	avformat_close_input(&input);
	return true;
}

#ifdef Q_OS_WIN
void RenderTest::uploadToD3D11(D3D11Backend *d3d11, AVFrame *&frame)
{
	static const QByteArray mode = qgetenv("CHIAKI_RENDER_TEST_D3D11");
	const bool ten_bit = frame->format == AV_PIX_FMT_YUV420P10;
	// What FFmpeg does with H.265: 1080p comes in textures of 1152 lines
	static constexpr int alignment = 128;
	if(!d3d11 || mode.isEmpty() || (frame->format != AV_PIX_FMT_YUV420P && !ten_bit))
		return;

	static AVBufferRef *device_ref = nullptr;
	static AVBufferRef *frames_ref = nullptr;
	if(!frames_ref)
	{
		device_ref = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
		auto *device = static_cast<AVD3D11VADeviceContext *>(reinterpret_cast<AVHWDeviceContext *>(device_ref->data)->hwctx);
		device->device = d3d11->device();
		device->device->AddRef();
		if(av_hwdevice_ctx_init(device_ref) < 0)
			return;
		frames_ref = av_hwframe_ctx_alloc(device_ref);
		auto *frames = reinterpret_cast<AVHWFramesContext *>(frames_ref->data);
		frames->format = AV_PIX_FMT_D3D11;
		frames->sw_format = ten_bit ? AV_PIX_FMT_P010 : AV_PIX_FMT_NV12;
		frames->width = FFALIGN(frame->width, alignment);
		frames->height = FFALIGN(frame->height, alignment);
		static_cast<AVD3D11VAFramesContext *>(frames->hwctx)->BindFlags =
			mode == "copy" ? D3D11_BIND_RENDER_TARGET : D3D11_BIND_SHADER_RESOURCE;
		if(av_hwframe_ctx_init(frames_ref) < 0)
		{
			qCCritical(chiakiGui) << "[render-test] can't create Direct3D 11 frames";
			av_buffer_unref(&frames_ref);
			return;
		}
	}

	AVFrame *planar = av_frame_alloc();
	planar->format = ten_bit ? AV_PIX_FMT_P010 : AV_PIX_FMT_NV12;
	planar->width = FFALIGN(frame->width, alignment);
	planar->height = FFALIGN(frame->height, alignment);
	av_frame_get_buffer(planar, 0);
	for(int y = 0; y < frame->height; y++)
	{
		const uint8_t *in = frame->data[0] + y * frame->linesize[0];
		uint8_t *out = planar->data[0] + y * planar->linesize[0];
		for(int x = 0; x < frame->width; x++)
		{
			if(ten_bit)
				reinterpret_cast<uint16_t *>(out)[x] = reinterpret_cast<const uint16_t *>(in)[x] << 6;
			else
				out[x] = in[x];
		}
	}
	for(int y = 0; y < frame->height / 2; y++)
	{
		uint8_t *out = planar->data[1] + y * planar->linesize[1];
		for(int x = 0; x < frame->width; x++)
		{
			const uint8_t *in = frame->data[1 + x % 2] + y * frame->linesize[1 + x % 2];
			if(ten_bit)
				reinterpret_cast<uint16_t *>(out)[x] = reinterpret_cast<const uint16_t *>(in)[x / 2] << 6;
			else
				out[x] = in[x / 2];
		}
	}

	AVFrame *hw = av_frame_alloc();
	if(av_hwframe_get_buffer(frames_ref, hw, 0) == 0 && av_hwframe_transfer_data(hw, planar, 0) == 0)
	{
		av_frame_copy_props(hw, frame);
		hw->width = frame->width;
		hw->height = frame->height;
		std::swap(hw, frame);
	}
	av_frame_free(&hw);
	av_frame_free(&planar);
}
#endif
