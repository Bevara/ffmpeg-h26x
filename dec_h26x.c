/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / H.261, H.263 and Sorenson H.263 decoder filter.
 *
 *  The two first video recommendations of the ITU, and the H.263 of Flash: the
 *  decoders are those of FFmpeg's libavcodec, built alone. All of them give
 *  pictures in 4:2:0 on 8 bits.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavutil/log.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

/* GPAC has no codec ID for H.261, nor for Sorenson H.263: avidmx and flvdmx give
 * these */
#define CODEC_H261 GF_4CC('h', '2', '6', '1')
#define CODEC_FLV1 GF_4CC('F', 'L', 'V', '1')

typedef struct
{
	GF_FilterPid *ipid, *opid;
	AVCodecContext *dec;
	AVPacket *pkt;
	AVFrame *frame;
	u32 width, height;
	Bool flushed;
	u32 nb_bad;
} GF_H26xCtx;

static void h26x_close(GF_H26xCtx *ctx)
{
	avcodec_free_context(&ctx->dec);
	av_packet_free(&ctx->pkt);
	av_frame_free(&ctx->frame);
}

static GF_Err h26x_open(GF_H26xCtx *ctx, u32 codecid, const GF_PropertyValue *config)
{
	const AVCodec *codec = avcodec_find_decoder((codecid == CODEC_H261) ? AV_CODEC_ID_H261 : (codecid == CODEC_FLV1) ? AV_CODEC_ID_FLV1 : AV_CODEC_ID_H263);
	h26x_close(ctx);
	ctx->dec = codec ? avcodec_alloc_context3(codec) : NULL;
	ctx->pkt = av_packet_alloc();
	ctx->frame = av_frame_alloc();
	if (!ctx->dec || !ctx->pkt || !ctx->frame)
		return codec ? GF_OUT_OF_MEM : GF_NOT_SUPPORTED;
	ctx->dec->thread_count = 1;
	ctx->dec->pkt_timebase = (AVRational){1, 1};
	if (config && config->value.data.size)
	{
		ctx->dec->extradata = av_mallocz(config->value.data.size + AV_INPUT_BUFFER_PADDING_SIZE);
		if (!ctx->dec->extradata)
			return GF_OUT_OF_MEM;
		memcpy(ctx->dec->extradata, config->value.data.ptr, config->value.data.size);
		ctx->dec->extradata_size = (int)config->value.data.size;
	}
	return (avcodec_open2(ctx->dec, codec, NULL) < 0) ? GF_NON_COMPLIANT_BITSTREAM : GF_OK;
}

static void h26x_set_size(GF_H26xCtx *ctx, u32 width, u32 height)
{
	if ((width == ctx->width) && (height == ctx->height))
		return;
	ctx->width = width;
	ctx->height = height;
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(width));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(height));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(width));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE_UV, &PROP_UINT((width + 1) / 2));
}

static GF_Err h26x_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_H26xCtx *ctx = (GF_H26xCtx *)gf_filter_get_udta(filter);
	const GF_PropertyValue *p, *w, *h;
	GF_Err e;

	if (is_remove)
	{
		if (ctx->opid)
			gf_filter_pid_remove(ctx->opid);
		ctx->opid = ctx->ipid = NULL;
		h26x_close(ctx);
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;
	w = gf_filter_pid_get_property(pid, GF_PROP_PID_WIDTH);
	h = gf_filter_pid_get_property(pid, GF_PROP_PID_HEIGHT);
	p = gf_filter_pid_get_property(pid, GF_PROP_PID_CODECID);
	if (!p)
		return GF_NOT_SUPPORTED;
	e = h26x_open(ctx, p->value.uint, gf_filter_pid_get_property(pid, GF_PROP_PID_DECODER_CONFIG));
	if (e)
		return e;
	ctx->ipid = pid;
	ctx->flushed = GF_FALSE;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);
	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);
	if (!ctx->opid)
		return GF_OUT_OF_MEM;
	gf_filter_pid_copy_properties(ctx->opid, pid);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_DECODER_CONFIG, NULL);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PROFILE_LEVEL, NULL);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_BITRATE, NULL);

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_YUV));
	ctx->width = 0;
	/* the graph is built on what the output says now: a likely size, that the pictures
	 * correct, when the file does not tell */
	h26x_set_size(ctx, (w && w->value.uint) ? w->value.uint : 352, (h && h->value.uint) ? h->value.uint : 288);
	return GF_OK;
}

static GF_Err h26x_send(GF_H26xCtx *ctx)
{
	const AVFrame *f = ctx->frame;
	GF_FilterPacket *dst;
	const u32 w = (u32)f->width, h = (u32)f->height, cw = (w + 1) / 2, ch = (h + 1) / 2;
	u32 y;
	u8 *out;
	int c;
	if (!w || !h || ((f->format != AV_PIX_FMT_YUV420P) && (f->format != AV_PIX_FMT_YUVJ420P)))
		return GF_NOT_SUPPORTED;
	h26x_set_size(ctx, w, h);
	dst = gf_filter_pck_new_alloc(ctx->opid, w * h + 2 * cw * ch, &out);
	if (!dst)
		return GF_OUT_OF_MEM;
	for (c = 0; c < 3; c++)
		for (y = 0; y < (c ? ch : h); y++, out += c ? cw : w)
			memcpy(out, f->data[c] + (ptrdiff_t)y * f->linesize[c], c ? cw : w);
	if (f->pts != AV_NOPTS_VALUE)
	{
		gf_filter_pck_set_cts(dst, (u64)f->pts);
		gf_filter_pck_set_dts(dst, (u64)f->pts);
	}
	if (f->duration > 0)
		gf_filter_pck_set_duration(dst, (u32)f->duration);
	gf_filter_pck_set_sap(dst, GF_FILTER_SAP_1);
	return gf_filter_pck_send(dst);
}

/* Every picture that is ready. */
static GF_Err h26x_receive(GF_H26xCtx *ctx)
{
	GF_Err e = GF_OK;
	while (!e && (avcodec_receive_frame(ctx->dec, ctx->frame) >= 0))
	{
		e = h26x_send(ctx);
		av_frame_unref(ctx->frame);
	}
	return e;
}

static GF_Err h26x_process(GF_Filter *filter)
{
	GF_H26xCtx *ctx = (GF_H26xCtx *)gf_filter_get_udta(filter);
	GF_FilterPacket *pck;
	const u8 *data;
	u32 size;
	GF_Err e;
	int r;

	if (!ctx->ipid || !ctx->dec)
		return GF_OK;
	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (!gf_filter_pid_is_eos(ctx->ipid))
			return GF_OK;
		if (!ctx->flushed)
		{
			ctx->flushed = GF_TRUE;
			avcodec_send_packet(ctx->dec, NULL);
			h26x_receive(ctx);
			/* ready for another sequence, after a seek */
			avcodec_flush_buffers(ctx->dec);
			if (ctx->nb_bad)
				GF_LOG(GF_LOG_WARNING, GF_LOG_CODEC, ("[H26xDec] %u damaged pictures\n", ctx->nb_bad));
			ctx->nb_bad = 0;
		}
		gf_filter_pid_set_eos(ctx->opid);
		return GF_EOS;
	}
	ctx->flushed = GF_FALSE;
	data = gf_filter_pck_get_data(pck, &size);
	if (!data || !size)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_OK;
	}
	if (av_new_packet(ctx->pkt, (int)size) < 0)
		return GF_OUT_OF_MEM;
	memcpy(ctx->pkt->data, data, size);
	ctx->pkt->pts = (gf_filter_pck_get_cts(pck) == GF_FILTER_NO_TS) ? AV_NOPTS_VALUE : (int64_t)gf_filter_pck_get_cts(pck);
	ctx->pkt->duration = gf_filter_pck_get_duration(pck);
	gf_filter_pid_drop_packet(ctx->ipid);
	/* the pictures are all taken after each packet: the decoder is never full */
	r = avcodec_send_packet(ctx->dec, ctx->pkt);
	av_packet_unref(ctx->pkt);
	if (r < 0)
		ctx->nb_bad++;
	e = h26x_receive(ctx);
	return e;
}

static GF_Err h26x_initialize(GF_Filter *filter)
{
	av_log_set_level(AV_LOG_QUIET);
	return GF_OK;
}

static void h26x_finalize(GF_Filter *filter)
{
	h26x_close((GF_H26xCtx *)gf_filter_get_udta(filter));
}

static const GF_FilterCapability H26xCaps[] = {
	CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
	CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_CODECID, GF_CODECID_H263),
	CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_CODECID, GF_CODECID_S263),
	CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_CODECID, CODEC_H261),
	CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_CODECID, CODEC_FLV1),
	CAP_BOOL(GF_CAPS_INPUT_EXCLUDED, GF_PROP_PID_UNFRAMED, GF_TRUE),
	CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
	CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister H26xRegister = {
	.name = "h26xdec",
	GF_FS_SET_DESCRIPTION("H.261, H.263 and Sorenson H.263 decoder")
	GF_FS_SET_HELP("This filter decodes ITU-T H.261 and H.263, and Sorenson H.263 as found in FLV, with the decoders of FFmpeg.")
	.private_size = sizeof(GF_H26xCtx),
	SETCAPS(H26xCaps),
	.initialize = h26x_initialize,
	.finalize = h26x_finalize,
	.configure_pid = h26x_configure_pid,
	.process = h26x_process,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE h26xdec_register(GF_FilterSession *session)
{
	return &H26xRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_h26xdec(void) {
	gf_filter_auto_register("h26xdec", h26xdec_register);
}
