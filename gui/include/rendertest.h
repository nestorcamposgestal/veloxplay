// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_RENDERTEST_H
#define CHIAKI_GUI_RENDERTEST_H

// Development only (cmake -DCHIAKI_ENABLE_RENDER_TEST=ON): plays a video file through the decoder
// and the renderer as if a console was sending it, to try them without one. See scripts/dev/README.md

#include <QByteArray>
#include <QThread>

#include <chiaki/session.h>

class D3D11Backend;
struct AVFrame;

class RenderTest : public QThread
{
	Q_OBJECT

	public:
		// Path of the video file, an H.264 or H.265 elementary stream; empty to run normally
		static QByteArray videoFile() { return qgetenv("CHIAKI_RENDER_TEST_VIDEO"); }

		RenderTest(ChiakiVideoSampleCallback cb, void *cb_user, ChiakiConnectionStats *stats, QObject *parent)
			: QThread(parent), cb(cb), cb_user(cb_user), stats(stats) {}
		~RenderTest() override { stop(); }
		void stop();

#ifdef Q_OS_WIN
		// Replaces a frame in system memory with a Direct3D 11 one, for drivers that can't decode.
		// CHIAKI_RENDER_TEST_D3D11=shader uses textures the shaders can read and =copy ones they can't
		static void uploadToD3D11(D3D11Backend *d3d11, AVFrame *&frame);
#endif

	protected:
		void run() override;

	private:
		bool playOnce(double interval_us, uint64_t &next_us);

		ChiakiVideoSampleCallback cb;
		void *cb_user;
		// As if the frames had taken CHIAKI_RENDER_TEST_ARRIVAL_US to arrive and one in
		// CHIAKI_RENDER_TEST_LOSE had been lost
		ChiakiConnectionStats *stats;
		uint64_t frames = 0;
		uint64_t end_us = 0; // CHIAKI_RENDER_TEST_SECONDS
};

#endif // CHIAKI_GUI_RENDERTEST_H
