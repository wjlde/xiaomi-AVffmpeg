#include "video_decoder.h"
#include <iostream>
#include <fstream>

VideoDecoder::VideoDecoder(SafeQueue<AVPacket*>& packetQueue, AVCodecContext* codecCtx, RingBuffer<YUVFrame*>& ringBuffer)
    : packetQueue(packetQueue), codecCtx(codecCtx), ringBuffer(ringBuffer) {}

void VideoDecoder::run() {
    AVFrame* frame = av_frame_alloc();
    // 建立 sws 上下文，将解码输出转换为 YUV420P 格式
    struct SwsContext* sws_ctx = sws_getContext(codecCtx->width, codecCtx->height, codecCtx->pix_fmt,
                                                codecCtx->width, codecCtx->height, AV_PIX_FMT_YUV420P,
                                                SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws_ctx) {
        std::cerr << "Failed to create sws context" << std::endl;
        return;
    }
    

    AVPacket* pkt = nullptr;
    while (packetQueue.pop(pkt)) {
        if (avcodec_send_packet(codecCtx, pkt) < 0) {
            av_packet_free(&pkt);
            continue;
        }
        while (avcodec_receive_frame(codecCtx, frame) == 0) {
            // 为转换后的帧申请内存，并复制数据到 YUVFrame
            YUVFrame* yuvFrame = createYUVFrame(codecCtx->width, codecCtx->height, frame->pts);
            static bool dumped = false;
        if (!dumped) {
            std::ofstream dumpFile("dump.yuv", std::ios::binary);
            if(dumpFile) {
                // 写 Y
                for (int i = 0; i < codecCtx->height; i++) {
                    dumpFile.write(reinterpret_cast<char*>(yuvFrame->data[0] + i * yuvFrame->linesize[0]), codecCtx->width);
                }
                // 写 U
                for (int i = 0; i < codecCtx->height / 2; i++) {
                    dumpFile.write(reinterpret_cast<char*>(yuvFrame->data[1] + i * yuvFrame->linesize[1]), codecCtx->width / 2);
                }
                // 写 V
                for (int i = 0; i < codecCtx->height / 2; i++) {
                    dumpFile.write(reinterpret_cast<char*>(yuvFrame->data[2] + i * yuvFrame->linesize[2]), codecCtx->width / 2);
                }
                dumpFile.close();
                dumped = true;
                std::cout << "Dumped first frame to .yuvdump" << std::endl;
            }
        }

            
            // 临时 AVFrame 指向我们分配的缓冲区
            AVFrame* yuvFrameTemp = av_frame_alloc();
            yuvFrameTemp->data[0] = yuvFrame->data[0];
            yuvFrameTemp->data[1] = yuvFrame->data[1];
            yuvFrameTemp->data[2] = yuvFrame->data[2];
            yuvFrameTemp->linesize[0] = yuvFrame->linesize[0];
            yuvFrameTemp->linesize[1] = yuvFrame->linesize[1];
            yuvFrameTemp->linesize[2] = yuvFrame->linesize[2];
            yuvFrameTemp->width = codecCtx->width;
            yuvFrameTemp->height = codecCtx->height;
            sws_scale(sws_ctx, frame->data, frame->linesize, 0, codecCtx->height,
                      yuvFrameTemp->data, yuvFrameTemp->linesize);
            av_frame_free(&yuvFrameTemp);
            // 将转换后的 YUVFrame 放入环形缓冲区
            ringBuffer.push(yuvFrame);
        }

        if (!sws_ctx) {
            std::cerr << "Failed to create sws context" << std::endl;
            return;
        }
        static bool dumped = false;
       
        av_packet_free(&pkt);
    }
    // 刷新解码器
    avcodec_send_packet(codecCtx, nullptr);
    while (avcodec_receive_frame(codecCtx, frame) == 0) {
        YUVFrame* yuvFrame = createYUVFrame(codecCtx->width, codecCtx->height, frame->pts);
        AVFrame* yuvFrameTemp = av_frame_alloc();
        yuvFrameTemp->data[0] = yuvFrame->data[0];
        yuvFrameTemp->data[1] = yuvFrame->data[1];
        yuvFrameTemp->data[2] = yuvFrame->data[2];
        yuvFrameTemp->linesize[0] = yuvFrame->linesize[0];
        yuvFrameTemp->linesize[1] = yuvFrame->linesize[1];
        yuvFrameTemp->linesize[2] = yuvFrame->linesize[2];
        yuvFrameTemp->width = codecCtx->width;
        yuvFrameTemp->height = codecCtx->height;
        sws_scale(sws_ctx, frame->data, frame->linesize, 0, codecCtx->height,
                  yuvFrameTemp->data, yuvFrameTemp->linesize);
        av_frame_free(&yuvFrameTemp);
        ringBuffer.push(yuvFrame);
    }

    sws_freeContext(sws_ctx);
    av_frame_free(&frame);
    ringBuffer.setFinished();
    std::cout << "Video decoding finished." << std::endl;
}
