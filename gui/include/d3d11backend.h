// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_D3D11BACKEND_H
#define CHIAKI_GUI_D3D11BACKEND_H

#include <QtGlobal>

#ifdef Q_OS_WIN

#include <QSize>
#include <QString>

#include <atomic>

extern "C" {
#include <libavutil/buffer.h>
#include <libavutil/frame.h>
#include <libplacebo/log.h>
}

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <libplacebo/d3d11.h>

// Maps a D3D11VA frame that the shaders can read, without copying it. Undo with pl_unmap_avframe.
extern "C" bool chiaki_map_avframe_d3d11(pl_gpu gpu, struct pl_frame *out, const AVFrame *frame);

/**
 * One ID3D11Device for everything: D3D11VA decodes on it, libplacebo renders with it and Qt Quick
 * draws the interface with it, so a decoded frame reaches the screen without leaving the GPU.
 *
 * Except for create(), displayHdr(), hwDeviceCtx() and setPresentMode(), use it from the render
 * thread only.
 */
class D3D11Backend
{
	public:
		enum class PresentMode
		{
			// No vsync, may tear
			Immediate,
			// The newest finished frame at the next refresh
			Mailbox,
			// Every frame, one per refresh
			Fifo,
		};

		static D3D11Backend *create(pl_log log, QString *error);
		static const char *presentModeName(PresentMode mode);
		// Whether the display the window is on has HDR turned on in Windows; -1 if unknown. It doesn't
		// need the backend, and it is too slow to ask with every frame.
		static int displayHdr(HWND window);
		~D3D11Backend();

		D3D11Backend(const D3D11Backend &) = delete;
		D3D11Backend &operator=(const D3D11Backend &) = delete;

		pl_gpu gpu() const { return placebo->gpu; }
		ID3D11Device *device() const { return dev.Get(); }
		ID3D11DeviceContext *context() const { return ctx.Get(); }
		unsigned int vendorId() const { return adapter_desc.VendorId; }
		bool integratedGpu() const { return integrated; }
		// Whether the shaders can calculate with 16 bits
		bool halfFloats() const { return half_floats; }

		// D3D11VA context on this device, or null if it can't decode video. Owned by the backend.
		AVBufferRef *hwDeviceCtx();
		// Whether frame was decoded on this device
		bool ownsFrame(const AVFrame *frame) const;
		// Maps a D3D11VA frame; copies it on the GPU first if the shaders can't read decoder textures
		bool mapFrame(struct pl_frame *out, const AVFrame *frame);

		pl_swapchain createSwapchain(HWND window, const QSize &size, QString *state);
		void destroySwapchain(pl_swapchain *swapchain);
		// Drops every reference the context still has to the back buffers, so they can be resized
		void releaseBackBuffers();
		void setPresentMode(PresentMode mode) { present_mode.store(mode, std::memory_order_relaxed); }
		PresentMode presentMode() const { return present_mode.load(std::memory_order_relaxed); }
		bool tearingSupported() const { return tearing; }
		// With FIFO, waits until the display can take another frame. Call it before picking the frame
		// to draw, so that the wait happens before the newest one is chosen and not after.
		void waitForDisplay();
		// Returns the result of IDXGISwapChain::Present
		HRESULT present();
		// How Windows puts the window on the screen, or null if it doesn't say. With "composed" the
		// graphics card copies the window first; with "overlay" and "none" it doesn't.
		const char *composition() const;
		// S_OK while the device works, otherwise why it was lost
		HRESULT deviceStatus() const { return dev->GetDeviceRemovedReason(); }

		// Texture Qt Quick draws the interface into
		pl_tex createQuickTexture(const QSize &size);
		void destroyQuickTexture(pl_tex *tex);
		ID3D11Texture2D *quickTexture() const { return quick_texture.Get(); }
		static constexpr DXGI_FORMAT quickTextureFormat() { return DXGI_FORMAT_R8G8B8A8_UNORM; }
		// Call it after Qt Quick has drawn: a texture can't be read while it is still a render target
		void releaseQuickTarget();

	private:
		D3D11Backend() = default;
		bool probeShaderReadableDecoder() const;
		AVFrame *copyToShaderReadable(const AVFrame *frame);

		Microsoft::WRL::ComPtr<ID3D11Device> dev;
		Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
		Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
		DXGI_ADAPTER_DESC1 adapter_desc = {};
		pl_d3d11 placebo = {};
		bool integrated = false;
		bool half_floats = false;
		bool tearing = false;

		Microsoft::WRL::ComPtr<IDXGISwapChain1> dxgi_swapchain;
		HANDLE latency_waitable = nullptr;
		bool latency_waited = false;
		std::atomic<PresentMode> present_mode = PresentMode::Immediate;

		Microsoft::WRL::ComPtr<ID3D11Texture2D> quick_texture;

		AVBufferRef *hw_device_ctx = nullptr;
		bool hw_device_checked = false;
		bool zero_copy = false;
		AVBufferRef *copy_frames_ctx = nullptr;
};

#endif // Q_OS_WIN

#endif // CHIAKI_GUI_D3D11BACKEND_H
