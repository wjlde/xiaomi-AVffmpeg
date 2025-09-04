// audodecoder.cpp
#include <iostream>
#include <fstream>
#include <thread>
#include "queue.cpp"  // 使用 SafeQueue
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}
class AudioDecoder {
public:
    AudioDecoder(SafeQueue<AVPacket*>& queue, AVCodecContext* codecCtx, const char* outputFile)
        : packetQueue(queue), codecCtx(codecCtx), outputFile(outputFile) {}

    void run() {
        AVFrame* frame = av_frame_alloc();
        // 配置 SwrContext，将输入转换为 AV_SAMPLE_FMT_S16
        SwrContext* swr_ctx = swr_alloc();
        av_opt_set_int(swr_ctx, "in_channel_layout", codecCtx->channel_layout, 0);
        av_opt_set_int(swr_ctx, "in_sample_rate", codecCtx->sample_rate, 0);
        av_opt_set_sample_fmt(swr_ctx, "in_sample_fmt", codecCtx->sample_fmt, 0);
        
        av_opt_set_int(swr_ctx, "out_channel_layout", codecCtx->channel_layout, 0);
        av_opt_set_int(swr_ctx, "out_sample_rate", codecCtx->sample_rate, 0);
        av_opt_set_sample_fmt(swr_ctx, "out_sample_fmt", AV_SAMPLE_FMT_S16, 0);
        swr_init(swr_ctx);
        
        std::ofstream ofs(outputFile, std::ios::out | std::ios::binary);
        if (!ofs) {
            std::cerr << "无法打开音频输出文件" << std::endl;
            return;
        }
        
        AVPacket* pkt = nullptr;
        while (packetQueue.pop(pkt)) {
            if (avcodec_send_packet(codecCtx, pkt) == 0) {
                while (avcodec_receive_frame(codecCtx, frame) == 0) {
                    // 计算转换后采样数
                    int dst_nb_samples = av_rescale_rnd(swr_get_delay(swr_ctx, codecCtx->sample_rate) + frame->nb_samples,
                                                        codecCtx->sample_rate, codecCtx->sample_rate, AV_ROUND_UP);
                    int nb_channels = av_get_channel_layout_nb_channels(codecCtx->channel_layout);
                    int buffer_size = av_samples_get_buffer_size(NULL, nb_channels, dst_nb_samples, AV_SAMPLE_FMT_S16, 1);
                    uint8_t* buffer = (uint8_t*)av_malloc(buffer_size);
                    int ret = swr_convert(swr_ctx, &buffer, dst_nb_samples,
                                          (const uint8_t**)frame->data, frame->nb_samples);
                    if (ret > 0) {
                        ofs.write(reinterpret_cast<char*>(buffer), buffer_size);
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
                ofs.write(reinterpret_cast<char*>(buffer), buffer_size);
            }
            av_free(buffer);
        }
        
        ofs.close();
        swr_free(&swr_ctx);
        av_frame_free(&frame);
        std::cout << "音频解码完成" << std::endl;
    }
    
private:
    SafeQueue<AVPacket*>& packetQueue;
    AVCodecContext* codecCtx;
    const char* outputFile;
};
