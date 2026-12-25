#pragma once
#include <libavcodec/avcodec.h>

static const char *ui_decoder_name(const char *name) {
    const AVCodecDescriptor *descriptor = avcodec_descriptor_get_by_name(name);
    const AVCodec *decoder = descriptor ? avcodec_find_decoder(descriptor->id) : NULL;
    return decoder ? decoder->name : name;
}
#include <libswscale/swscale.h>

static struct SwsContext *ui_display_scaler(AVFrame *f) {
    return sws_getContext(f->width, f->height, f->format, f->width, f->height, AV_PIX_FMT_RGBA,
        SWS_BICUBIC | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, NULL, NULL, NULL);
}
static bool ui_wide(AVFrame *f) { return f->format == AV_PIX_FMT_YUV420P10LE; }
static bool ui_full(AVFrame *f) { return f->color_range == AVCOL_RANGE_JPEG; }
static bool ui_bt2020(AVFrame *f) { return f->colorspace == AVCOL_SPC_BT2020_NCL; }
static bool ui_pq(AVFrame *f) { return f->color_trc == AVCOL_TRC_SMPTE2084; }
static bool ui_hlg(AVFrame *f) { return f->color_trc == AVCOL_TRC_ARIB_STD_B67; }
static float ui_sample(AVFrame *f, int32_t plane, int32_t x, int32_t y) {
    return ((uint16_t *)(f->data[plane] + (ptrdiff_t)y * f->linesize[plane]))[x];
}
