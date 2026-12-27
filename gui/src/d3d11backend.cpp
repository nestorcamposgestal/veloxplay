// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "d3d11backend.h"

#ifdef Q_OS_WIN

#include <QLoggingCategory>

#include <memory>

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
}

using Microsoft::WRL::ComPtr;

Q_DECLARE_LOGGING_CATEGORY(chiakiGui);

// Enough for the frame on screen, the next one and the one being drawn, without the renderer
// waiting for the display
static constexpr UINT SWAPCHAIN_BUFFERS = 3;
static constexpr DWORD DISPLAY_WAIT_TIMEOUT_MS = 100;

static QString hresultString(HRESULT hr)
{
	return QStringLiteral("0x%1").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
}

D3D11Backend *D3D11Backend::create(pl_log log, QString *error)
{
	auto fail = [error](const QString &reason) -> D3D11Backend * {
		if(error)
			*error = reason;
		return nullptr;
	};

	std::unique_ptr<D3D11Backend> backend(new D3D11Backend);
	static const D3D_FEATURE_LEVEL levels[] = {
		D3D_FEATURE_LEVEL_12_1,
		D3D_FEATURE_LEVEL_12_0,
		D3D_FEATURE_LEVEL_11_1,
		D3D_FEATURE_LEVEL_11_0,
	};
	D3D_FEATURE_LEVEL level = {};
	// The default adapter is the one Windows assigns to the app (Settings > Display > Graphics). It
	// normally drives the display too, which saves copying every frame between two GPUs.
	auto createDevice = [&](UINT flags) {
		return D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
			levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, &backend->dev, &level, &backend->ctx);
	};
	HRESULT hr = createDevice(D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT);
	if(FAILED(hr))
		hr = createDevice(D3D11_CREATE_DEVICE_BGRA_SUPPORT);
	if(FAILED(hr))
		return fail(QStringLiteral("D3D11CreateDevice failed (%1)").arg(hresultString(hr)));

	// The decoder uses the context from another thread
	ComPtr<ID3D11Multithread> multithread;
	if(FAILED(backend->ctx.As(&multithread)))
		return fail(QStringLiteral("ID3D11Multithread is not available"));
	multithread->SetMultithreadProtected(TRUE);

	ComPtr<IDXGIDevice1> dxgi_device;
	ComPtr<IDXGIAdapter> adapter;
	ComPtr<IDXGIAdapter1> adapter1;
	if(FAILED(backend->dev.As(&dxgi_device)) || FAILED(dxgi_device->GetAdapter(&adapter))
		|| FAILED(adapter->GetParent(IID_PPV_ARGS(&backend->factory))))
		return fail(QStringLiteral("DXGI 1.2 is not available"));
	if(SUCCEEDED(adapter.As(&adapter1)))
		adapter1->GetDesc1(&backend->adapter_desc);

	ComPtr<IDXGIFactory5> factory5;
	BOOL allow_tearing = FALSE;
	if(SUCCEEDED(backend->factory.As(&factory5))
		&& SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow_tearing, sizeof(allow_tearing))))
		backend->tearing = allow_tearing;

	D3D11_FEATURE_DATA_D3D11_OPTIONS2 options2 = {};
	if(SUCCEEDED(backend->dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &options2, sizeof(options2))))
		backend->integrated = options2.UnifiedMemoryArchitecture;

	D3D11_FEATURE_DATA_SHADER_MIN_PRECISION_SUPPORT precision = {};
	if(SUCCEEDED(backend->dev->CheckFeatureSupport(D3D11_FEATURE_SHADER_MIN_PRECISION_SUPPORT, &precision, sizeof(precision))))
		backend->half_floats = precision.AllOtherShaderStagesMinPrecision & D3D11_SHADER_MIN_PRECISION_16_BIT;

	struct pl_d3d11_params params = {};
	params.device = backend->dev.Get();
	params.allow_software = true;
	backend->placebo = pl_d3d11_create(log, &params);
	if(!backend->placebo)
		return fail(QStringLiteral("libplacebo could not use the Direct3D 11 device"));

	qCInfo(chiakiGui).noquote() << QStringLiteral(
		"[d3d11] adapter=\"%1\" vendor=%2 feature_level=%3 integrated=%4 tearing_supported=%5 half_floats=%6")
		.arg(QString::fromWCharArray(backend->adapter_desc.Description))
		.arg(backend->adapter_desc.VendorId, 4, 16, QLatin1Char('0'))
		.arg(static_cast<int>(level), 0, 16)
		.arg(backend->integrated ? 1 : 0)
		.arg(backend->tearing ? 1 : 0)
		.arg(backend->half_floats ? 1 : 0);
	return backend.release();
}

const char *D3D11Backend::presentModeName(PresentMode mode)
{
	switch(mode)
	{
		case PresentMode::Immediate: return "IMMEDIATE";
		case PresentMode::Mailbox: return "MAILBOX";
		case PresentMode::Fifo: return "FIFO";
	}
	return "OTHER";
}

D3D11Backend::~D3D11Backend()
{
	av_buffer_unref(&copy_frames_ctx);
	av_buffer_unref(&hw_device_ctx);
	pl_d3d11_destroy(&placebo);
}

bool D3D11Backend::probeShaderReadableDecoder() const
{
	// Not every driver lets a shader read a texture the decoder writes to
	for(DXGI_FORMAT format : { DXGI_FORMAT_NV12, DXGI_FORMAT_P010 })
	{
		D3D11_TEXTURE2D_DESC desc = {};
		desc.Width = 1920;
		desc.Height = 1088;
		desc.MipLevels = 1;
		desc.ArraySize = 2;
		desc.Format = format;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_DECODER | D3D11_BIND_SHADER_RESOURCE;
		ComPtr<ID3D11Texture2D> texture;
		HRESULT hr = dev->CreateTexture2D(&desc, nullptr, &texture);
		if(FAILED(hr))
		{
			qCInfo(chiakiGui).noquote() << "[d3d11] decoder textures are not readable by shaders, format"
				<< static_cast<int>(format) << hresultString(hr);
			return false;
		}
	}
	return true;
}

AVBufferRef *D3D11Backend::hwDeviceCtx()
{
	if(hw_device_checked)
		return hw_device_ctx;
	hw_device_checked = true;

	ComPtr<ID3D11VideoDevice> video_device;
	if(FAILED(dev.As(&video_device)) || video_device->GetVideoDecoderProfileCount() == 0)
	{
		qCWarning(chiakiGui) << "[d3d11] this device can't decode video";
		return nullptr;
	}

	hw_device_ctx = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
	if(!hw_device_ctx)
		return nullptr;
	auto *device_ctx = reinterpret_cast<AVHWDeviceContext *>(hw_device_ctx->data);
	auto *d3d11_ctx = static_cast<AVD3D11VADeviceContext *>(device_ctx->hwctx);
	d3d11_ctx->device = dev.Get();
	d3d11_ctx->device->AddRef(); // released by FFmpeg
	zero_copy = probeShaderReadableDecoder();
	if(zero_copy)
		d3d11_ctx->BindFlags = D3D11_BIND_SHADER_RESOURCE;
	if(av_hwdevice_ctx_init(hw_device_ctx) < 0)
	{
		qCWarning(chiakiGui) << "[d3d11] failed to create the D3D11VA context";
		av_buffer_unref(&hw_device_ctx);
		return nullptr;
	}
	qCInfo(chiakiGui) << "[d3d11] video decoding on the render device, frames are"
		<< (zero_copy ? "read in place (zero copy)" : "copied once on the GPU");
	return hw_device_ctx;
}

bool D3D11Backend::ownsFrame(const AVFrame *frame) const
{
	if(!frame || frame->format != AV_PIX_FMT_D3D11 || !frame->hw_frames_ctx)
		return false;
	const auto *frames_ctx = reinterpret_cast<const AVHWFramesContext *>(frame->hw_frames_ctx->data);
	const auto *d3d11_ctx = static_cast<const AVD3D11VADeviceContext *>(frames_ctx->device_ctx->hwctx);
	return d3d11_ctx->device == dev.Get();
}

AVFrame *D3D11Backend::copyToShaderReadable(const AVFrame *frame)
{
	const auto *source_ctx = reinterpret_cast<const AVHWFramesContext *>(frame->hw_frames_ctx->data);
	if(copy_frames_ctx)
	{
		const auto *copy_ctx = reinterpret_cast<const AVHWFramesContext *>(copy_frames_ctx->data);
		if(copy_ctx->sw_format != source_ctx->sw_format || copy_ctx->width != source_ctx->width
			|| copy_ctx->height != source_ctx->height)
			av_buffer_unref(&copy_frames_ctx);
	}
	if(!copy_frames_ctx)
	{
		copy_frames_ctx = av_hwframe_ctx_alloc(source_ctx->device_ref);
		if(!copy_frames_ctx)
			return nullptr;
		auto *copy_ctx = reinterpret_cast<AVHWFramesContext *>(copy_frames_ctx->data);
		copy_ctx->format = AV_PIX_FMT_D3D11;
		copy_ctx->sw_format = source_ctx->sw_format;
		copy_ctx->width = source_ctx->width;
		copy_ctx->height = source_ctx->height;
		static_cast<AVD3D11VAFramesContext *>(copy_ctx->hwctx)->BindFlags = D3D11_BIND_SHADER_RESOURCE;
		if(av_hwframe_ctx_init(copy_frames_ctx) < 0)
		{
			av_buffer_unref(&copy_frames_ctx);
			return nullptr;
		}
	}

	AVFrame *copy = av_frame_alloc();
	if(!copy)
		return nullptr;
	if(av_hwframe_get_buffer(copy_frames_ctx, copy, 0) < 0 || av_frame_copy_props(copy, frame) < 0)
	{
		av_frame_free(&copy);
		return nullptr;
	}
	copy->width = frame->width;
	copy->height = frame->height;
	const D3D11_BOX box = { 0, 0, 0, static_cast<UINT>(source_ctx->width), static_cast<UINT>(source_ctx->height), 1 };
	ctx->CopySubresourceRegion(
		reinterpret_cast<ID3D11Texture2D *>(copy->data[0]), static_cast<UINT>(reinterpret_cast<intptr_t>(copy->data[1])), 0, 0, 0,
		reinterpret_cast<ID3D11Texture2D *>(frame->data[0]), static_cast<UINT>(reinterpret_cast<intptr_t>(frame->data[1])), &box);
	return copy;
}

bool D3D11Backend::mapFrame(struct pl_frame *out, const AVFrame *frame)
{
	const auto *texture = reinterpret_cast<ID3D11Texture2D *>(frame->data[0]);
	if(!texture)
		return false;
	D3D11_TEXTURE2D_DESC desc;
	const_cast<ID3D11Texture2D *>(texture)->GetDesc(&desc);
	if(desc.BindFlags & D3D11_BIND_SHADER_RESOURCE)
		return chiaki_map_avframe_d3d11(gpu(), out, frame);

	AVFrame *copy = copyToShaderReadable(frame);
	if(!copy)
		return false;
	const bool ok = chiaki_map_avframe_d3d11(gpu(), out, copy);
	av_frame_free(&copy); // the mapping has its own reference
	return ok;
}

pl_swapchain D3D11Backend::createSwapchain(HWND window, const QSize &size, QString *state)
{
	DXGI_SWAP_CHAIN_DESC1 desc = {};
	desc.Width = static_cast<UINT>(qMax(1, size.width()));
	desc.Height = static_cast<UINT>(qMax(1, size.height()));
	// What libplacebo picks for both SDR and HDR10, so HDR can start without changing the buffers
	desc.Format = DXGI_FORMAT_R10G10B10A2_UNORM;
	desc.SampleDesc.Count = 1;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT | DXGI_USAGE_UNORDERED_ACCESS;
	desc.BufferCount = SWAPCHAIN_BUFFERS;
	desc.Scaling = DXGI_SCALING_NONE;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
	desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT
		| (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
	HRESULT hr = factory->CreateSwapChainForHwnd(dev.Get(), window, &desc, nullptr, nullptr, &dxgi_swapchain);
	if(FAILED(hr))
	{
		// Older Windows 10 versions and some drivers refuse one of the options; ask for less
		qCWarning(chiakiGui).noquote() << "[d3d11] flip-model swapchain failed, retrying with the basic one" << hresultString(hr);
		desc.Scaling = DXGI_SCALING_STRETCH;
		desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
		desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
		desc.Flags = 0;
		hr = factory->CreateSwapChainForHwnd(dev.Get(), window, &desc, nullptr, nullptr, &dxgi_swapchain);
	}
	if(FAILED(hr))
	{
		qCCritical(chiakiGui).noquote() << "[d3d11] failed to create the swapchain" << hresultString(hr);
		return nullptr;
	}
	// Otherwise DXGI answers Alt+Enter with its own exclusive fullscreen
	factory->MakeWindowAssociation(window, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);

	ComPtr<IDXGISwapChain2> swapchain2;
	if((desc.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) && SUCCEEDED(dxgi_swapchain.As(&swapchain2)))
	{
		swapchain2->SetMaximumFrameLatency(1);
		latency_waitable = swapchain2->GetFrameLatencyWaitableObject();
	}
	else
	{
		ComPtr<IDXGIDevice1> dxgi_device;
		if(SUCCEEDED(dev.As(&dxgi_device)))
			dxgi_device->SetMaximumFrameLatency(1);
	}
	latency_waited = false;

	struct pl_d3d11_swapchain_params params = {};
	params.swapchain = dxgi_swapchain.Get();
	pl_swapchain swapchain = pl_d3d11_create_swapchain(placebo, &params);
	if(!swapchain)
	{
		destroySwapchain(&swapchain);
		return nullptr;
	}
	if(state)
		*state = QStringLiteral("swap_effect=%1 tearing=%2 waitable=%3 max_latency=1 buffers=%4")
			.arg(QLatin1String(desc.SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD ? "FLIP_DISCARD" : "FLIP_SEQUENTIAL"))
			.arg((desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) ? 1 : 0)
			.arg(latency_waitable ? 1 : 0)
			.arg(desc.BufferCount);
	return swapchain;
}

void D3D11Backend::destroySwapchain(pl_swapchain *swapchain)
{
	pl_swapchain_destroy(swapchain);
	if(latency_waitable)
	{
		CloseHandle(latency_waitable);
		latency_waitable = nullptr;
	}
	dxgi_swapchain.Reset();
	// A window can only have one flip-model swapchain, and D3D11 destroys the old one when the
	// context flushes
	releaseBackBuffers();
}

void D3D11Backend::releaseBackBuffers()
{
	ctx->ClearState();
	ctx->Flush();
}

int D3D11Backend::displayHdr(HWND window)
{
	// With a new factory, because the outputs of an older one keep telling how the display was then
	ComPtr<IDXGIFactory1> current;
	if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&current))))
		return -1;
	const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
	ComPtr<IDXGIAdapter1> adapter;
	for(UINT i = 0; SUCCEEDED(current->EnumAdapters1(i, &adapter)); i++)
	{
		ComPtr<IDXGIOutput> output;
		for(UINT j = 0; SUCCEEDED(adapter->EnumOutputs(j, &output)); j++)
		{
			ComPtr<IDXGIOutput6> output6;
			DXGI_OUTPUT_DESC1 desc;
			if(SUCCEEDED(output.As(&output6)) && SUCCEEDED(output6->GetDesc1(&desc)) && desc.Monitor == monitor)
				return desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 ? 1 : 0;
		}
	}
	return -1;
}

void D3D11Backend::waitForDisplay()
{
	if(!latency_waitable)
		return;
	// Only FIFO queues frames. In the other modes a new frame replaces the one waiting for the
	// refresh, and waiting for it to be shown would only make the new one late.
	const DWORD timeout = presentMode() == PresentMode::Fifo ? DISPLAY_WAIT_TIMEOUT_MS : 0;
	if(!latency_waited)
		latency_waited = WaitForSingleObjectEx(latency_waitable, timeout, FALSE) == WAIT_OBJECT_0;
	// The object counts the frames shown. Drop what the other modes left behind, or FIFO would
	// queue as many extra frames.
	while(WaitForSingleObjectEx(latency_waitable, 0, FALSE) == WAIT_OBJECT_0)
		latency_waited = true;
}

HRESULT D3D11Backend::present()
{
	if(!dxgi_swapchain)
		return DXGI_ERROR_INVALID_CALL;
	const PresentMode mode = presentMode();
	const UINT sync_interval = mode == PresentMode::Fifo ? 1 : 0;
	const UINT flags = mode == PresentMode::Immediate && tearing && latency_waitable ? DXGI_PRESENT_ALLOW_TEARING : 0;
	const HRESULT hr = dxgi_swapchain->Present(sync_interval, flags);
	latency_waited = false;
	return hr;
}

const char *D3D11Backend::composition() const
{
	ComPtr<IDXGISwapChainMedia> media;
	DXGI_FRAME_STATISTICS_MEDIA statistics = {};
	// It fails once after a change in the display. Asking again right away would work, but with a
	// wrong answer.
	if(!dxgi_swapchain || FAILED(dxgi_swapchain.As(&media)) || FAILED(media->GetFrameStatisticsMedia(&statistics)))
		return nullptr;
	switch(statistics.CompositionMode)
	{
		case DXGI_FRAME_PRESENTATION_MODE_COMPOSED: return "composed";
		case DXGI_FRAME_PRESENTATION_MODE_OVERLAY: return "overlay";
		case DXGI_FRAME_PRESENTATION_MODE_NONE: return "none";
		case DXGI_FRAME_PRESENTATION_MODE_COMPOSITION_FAILURE: return "failed";
	}
	return nullptr;
}

pl_tex D3D11Backend::createQuickTexture(const QSize &size)
{
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = static_cast<UINT>(size.width());
	desc.Height = static_cast<UINT>(size.height());
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = quickTextureFormat();
	desc.SampleDesc.Count = 1;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	ComPtr<ID3D11Texture2D> texture;
	HRESULT hr = dev->CreateTexture2D(&desc, nullptr, &texture);
	if(FAILED(hr))
	{
		qCCritical(chiakiGui).noquote() << "[d3d11] failed to create the interface texture" << hresultString(hr);
		return nullptr;
	}
	// It can be shown before Qt Quick draws into it for the first time
	ComPtr<ID3D11RenderTargetView> view;
	if(SUCCEEDED(dev->CreateRenderTargetView(texture.Get(), nullptr, &view)))
	{
		const FLOAT transparent[4] = {};
		ctx->ClearRenderTargetView(view.Get(), transparent);
	}

	struct pl_d3d11_wrap_params params = {};
	params.tex = texture.Get();
	pl_tex tex = pl_d3d11_wrap(gpu(), &params);
	if(!tex)
	{
		qCCritical(chiakiGui) << "[d3d11] failed to wrap the interface texture";
		return nullptr;
	}
	quick_texture = texture;
	return tex;
}

void D3D11Backend::destroyQuickTexture(pl_tex *tex)
{
	pl_tex_destroy(gpu(), tex);
	quick_texture.Reset();
}

void D3D11Backend::releaseQuickTarget()
{
	ctx->OMSetRenderTargets(0, nullptr, nullptr);
}

#endif // Q_OS_WIN
