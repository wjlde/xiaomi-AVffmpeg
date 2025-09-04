#include "audio_decoder.h"
#include <iostream>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

AudioDecoder::AudioDecoder(SafeQueue<AVPacket*>& queue, AVCodecContext* codecCtx, RingBuffer1* ringBuffer)
    : packetQueue(queue), codecCtx(codecCtx), ringBuffer(ringBuffer) {}

void AudioDecoder::run() {
    AVFrame* frame = av_frame_alloc();
    // 配置 SwrContext，将输入转换为 AV_SAMPLE_FMT_S16 格式
    SwrContext* swr_ctx = swr_alloc();
    av_opt_set_int(swr_ctx, "in_channel_layout", codecCtx->channel_layout, 0);
    av_opt_set_int(swr_ctx, "in_sample_rate", codecCtx->sample_rate, 0);
    av_opt_set_sample_fmt(swr_ctx, "in_sample_fmt", codecCtx->sample_fmt, 0);
    
    av_opt_set_int(swr_ctx, "out_channel_layout", codecCtx->channel_layout, 0);
    av_opt_set_int(swr_ctx, "out_sample_rate", codecCtx->sample_rate, 0);
    av_opt_set_sample_fmt(swr_ctx, "out_sample_fmt", AV_SAMPLE_FMT_S16, 0);
    swr_init(swr_ctx);
    
    AVPacket* pkt = nullptr;
    while (packetQueue.pop(pkt)) {
        if (avcodec_send_packet(codecCtx, pkt) == 0) {
            while (avcodec_receive_frame(codecCtx, frame) == 0) {
                int dst_nb_samples = av_rescale_rnd(swr_get_delay(swr_ctx, codecCtx->sample_rate) + frame->nb_samples,
                                                    codecCtx->sample_rate, codecCtx->sample_rate, AV_ROUND_UP);
                int nb_channels = av_get_channel_layout_nb_channels(codecCtx->channel_layout);
                int buffer_size = av_samples_get_buffer_size(NULL, nb_channels, dst_nb_samples, AV_SAMPLE_FMT_S16, 1);
                uint8_t* buffer = (uint8_t*)av_malloc(buffer_size);
                int ret = swr_convert(swr_ctx, &buffer, dst_nb_samples,
                                      (const uint8_t**)frame->data, frame->nb_samples);
                if (ret > 0) {
                    // 将转换后的 PCM 数据写入环形缓冲区
                    if (!ringBuffer->write(buffer, buffer_size)) {
                        std::cerr << "RingBuffer 写入失败" << std::endl;
                    }
                }
                av_free(buffer);
            }
        }
        av_packet_free(&pkt);
    }
    
    // 刷新解码器
    avcodec_send_packet(codecCtx, nullptr);
    while (avcodec_receive_frame(codecCtx, frame) == 0) {
        int dst_nb_samples = av_rescale_rnd(swr_get_delay(swr_ctx, codecCtx->sample_rate) + frame->nb_samples,
                                            codecCtx->sample_rate, codecCtx->sample_rate, AV_ROUND_UP);
        int nb_channels = av_get_channel_layout_nb_channels(codecCtx->channel_layout);
        int buffer_size = av_samples_get_buffer_size(NULL, nb_channels, dst_nb_samples, AV_SAMPLE_FMT_S16, 1);
        uint8_t* buffer = (uint8_t*)av_malloc(buffer_size);
        int ret = swr_convert(swr_ctx, &buffer, dst_nb_samples,
                              (const uint8_t**)frame->data, frame->nb_samples);
        if (ret > 0) {
            if (!ringBuffer->write(buffer, buffer_size)) {
                std::cerr << "RingBuffer 写入失败" << std::endl;
            }
        }
        av_free(buffer);
    }
    
    swr_free(&swr_ctx);
    av_frame_free(&frame);
    // 标记环形缓冲区结束写入
    ringBuffer->setFinished();
    std::cout << "音频解码完成，PCM 数据已写入 RingBuffer" << std::endl;
}
