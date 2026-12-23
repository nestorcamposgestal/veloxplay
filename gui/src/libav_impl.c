#define PL_LIBAV_IMPLEMENTATION 1
#include <libplacebo/utils/libav.h>
#ifdef _WIN32
#define COBJMACROS
#include <libplacebo/d3d11.h>
#include <libavutil/hwcontext_d3d11va.h>

// pl_map_avframe_ex does not map AV_PIX_FMT_D3D11 (libplacebo merge requests 273 and 533 are still
// drafts). The planes of the decoder's texture are wrapped as they are, so nothing is copied.
// pl_unmap_avframe undoes it: it drops the wrapped planes and the reference to the frame.
bool chiaki_map_avframe_d3d11(pl_gpu gpu, struct pl_frame *out, const AVFrame *frame);

bool chiaki_map_avframe_d3d11(pl_gpu gpu, struct pl_frame *out, const AVFrame *frame)
{
	if(frame->format != AV_PIX_FMT_D3D11 || !frame->hw_frames_ctx || !frame->data[0])
		return false;

	const AVHWFramesContext *hwfc = (const AVHWFramesContext *)frame->hw_frames_ctx->data;
	DXGI_FORMAT formats[2];
	switch(hwfc->sw_format)
	{
		case AV_PIX_FMT_NV12:
			formats[0] = DXGI_FORMAT_R8_UNORM;
			formats[1] = DXGI_FORMAT_R8G8_UNORM;
			break;
		case AV_PIX_FMT_P010:
			formats[0] = DXGI_FORMAT_R16_UNORM;
			formats[1] = DXGI_FORMAT_R16G16_UNORM;
			break;
		default:
			return false;
	}

	struct pl_avframe_priv *priv = calloc(1, sizeof(*priv));
	if(!priv)
		return false;
	priv->avframe = av_frame_clone(frame);
	if(!priv->avframe)
	{
		free(priv);
		return false;
	}

	pl_frame_from_avframe(out, frame);
	out->user_data = priv;
	pl_map_hwframe_bit_encoding(&out->repr.bits, hwfc->sw_format);

	// The decoder's texture can be larger than the picture (1088 lines for 1080p); out->crop has
	// the visible part
	ID3D11Texture2D *texture = (ID3D11Texture2D *)frame->data[0];
	D3D11_TEXTURE2D_DESC desc;
	ID3D11Texture2D_GetDesc(texture, &desc);
	for(int i = 0; i < 2; i++)
	{
		struct pl_d3d11_wrap_params params = {
			.tex = (ID3D11Resource *)texture,
			.array_slice = (int)(intptr_t)frame->data[1],
			.fmt = formats[i],
			.w = i ? (desc.Width + 1) / 2 : desc.Width,
			.h = i ? (desc.Height + 1) / 2 : desc.Height,
		};
		out->planes[i].texture = pl_d3d11_wrap(gpu, &params);
		if(!out->planes[i].texture)
		{
			pl_unmap_avframe(gpu, out);
			return false;
		}
	}
	return true;
}
#endif
