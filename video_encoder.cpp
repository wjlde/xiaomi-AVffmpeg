
#include "video_encoder.h"
#include <iostream>
#include <cstring>
extern "C" {
    #include <libavfilter/avfilter.h>
    #include <libavfilter/buffersrc.h>
    #include <libavfilter/buffersink.h>
}


VideoEncoder::VideoEncoder(int width, int height, RingBuffer<YUVFrame*>& ringBuffer, SafeQueue<AVPacket*>& packetQueue, AVRational time_base)
    : width(width), height(height), ringBuffer(ringBuffer), packetQueue(packetQueue), time_base(time_base), encoderCtx(nullptr),
      filterGraph(nullptr), bufferSrcCtx(nullptr), bufferSinkCtx(nullptr)
{
    // 找到 H264 编码器
    AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!codec) {
        std::cerr << "H264 encoder not found." << std::endl;
        return;
    }
//     AVCodec* codec = avcodec_find_encoder_by_name("libx264");  // 明确指定软件编码器
// if (!codec) {
//     std::cerr << "libx264 not found. Install it with: sudo apt install libx264-dev" << std::endl;
//     return;
// }
    encoderCtx = avcodec_alloc_context3(codec);
    encoderCtx->width = width;
    encoderCtx->height = height;
    encoderCtx->time_base = time_base;
    encoderCtx->framerate = {30, 1}; 
    encoderCtx->gop_size = 12;
    encoderCtx->max_b_frames = 2;
    encoderCtx->pix_fmt = AV_PIX_FMT_YUV420P;
    // 设置编码器参数，例如 preset
    av_opt_set(encoderCtx->priv_data, "preset", "veryfast", 0);

    if (avcodec_open2(encoderCtx, codec, NULL) < 0) {
        std::cerr << "Could not open encoder." << std::endl;
    }

    
    if (!initFilters()) {
        std::cerr << "Failed to initialize filters." << std::endl;
    }
}

VideoEncoder::~VideoEncoder() {
    if (encoderCtx) {
        avcodec_free_context(&encoderCtx);
    }
    if (filterGraph) {
        avfilter_graph_free(&filterGraph);
    }
}

bool VideoEncoder::initFilters() {
    // 滤镜描述：setpts=PTS/2 实现 2 倍速播放
    const char* filterDesc = "setpts=PTS/3";
    char args[512];
    int ret = 0;

    // 创建滤镜图
    filterGraph = avfilter_graph_alloc();
    if (!filterGraph) return false;

    // 获取 buffer 源和 sink 滤镜
    const AVFilter* buffersrc = avfilter_get_by_name("buffer");
    const AVFilter* buffersink = avfilter_get_by_name("buffersink");
    if (!buffersrc || !buffersink) return false;

    // 构造 buffer 源的参数字符串
    snprintf(args, sizeof(args),
             "video_size=%dx%d:pix_fmt=%d:time_base=%d/%d:frame_rate=%d/%d",
             width, height, AV_PIX_FMT_YUV420P, time_base.num, time_base.den, 30, 1);

    // 创建 buffer 源滤镜
    ret = avfilter_graph_create_filter(&bufferSrcCtx, buffersrc, "in", args, NULL, filterGraph);
    if (ret < 0) return false;

    // 创建 buffer sink 滤镜
    ret = avfilter_graph_create_filter(&bufferSinkCtx, buffersink, "out", NULL, NULL, filterGraph);
    if (ret < 0) return false;

    // 设置输入输出节点
    AVFilterInOut* outputs = avfilter_inout_alloc();
    AVFilterInOut* inputs  = avfilter_inout_alloc();
    if (!outputs || !inputs) return false;

    outputs->name = av_strdup("in");
    outputs->filter_ctx = bufferSrcCtx;
    outputs->pad_idx = 0;
    outputs->next = NULL;

    inputs->name = av_strdup("out");
    inputs->filter_ctx = bufferSinkCtx;
    inputs->pad_idx = 0;
    inputs->next = NULL;

    // 解析滤镜描述，并将其添加到滤镜图中
    ret = avfilter_graph_parse_ptr(filterGraph, filterDesc, &inputs, &outputs, NULL);
    if (ret < 0) return false;

    ret = avfilter_graph_config(filterGraph, NULL);
    if (ret < 0) return false;

    avfilter_inout_free(&inputs);
    avfilter_inout_free(&outputs);

    return true;
}

void VideoEncoder::run() {
    AVFrame* frame = av_frame_alloc();
    frame->format = encoderCtx->pix_fmt;
    frame->width = width;
    frame->height = height;
    if (av_frame_get_buffer(frame, 32) < 0) {
        std::cerr << "Could not allocate video frame data." << std::endl;
        av_frame_free(&frame);
        return;
    }

    int frameIndex = 0;
    YUVFrame* yuvFrame = nullptr;
    while (ringBuffer.pop(yuvFrame)) {
        if (av_frame_make_writable(frame) < 0) {
            std::cerr << "Frame not writable." << std::endl;
            freeYUVFrame(yuvFrame);
            continue;
        }

        // 复制 YUV 数据
        for (int i = 0; i < height; i++) {
            memcpy(frame->data[0] + i * frame->linesize[0],
                   yuvFrame->data[0] + i * width, width);
        }
        for (int i = 0; i < height / 2; i++) {
            memcpy(frame->data[1] + i * frame->linesize[1],
                   yuvFrame->data[1] + i * (width / 2), width / 2);
            memcpy(frame->data[2] + i * frame->linesize[2],
                   yuvFrame->data[2] + i * (width / 2), width / 2);
        }

       
        frame->pts = av_rescale_q(frameIndex, (AVRational){1,24}, time_base);
        frameIndex++;

        // 将帧送入滤镜图进行倍速转换处理
        if (av_buffersrc_add_frame_flags(bufferSrcCtx, frame, AV_BUFFERSRC_FLAG_KEEP_REF) < 0) {
            std::cerr << "Error feeding frame into filter graph." << std::endl;
            freeYUVFrame(yuvFrame);
            continue;
        }

        // 从滤镜图中取出处理后的帧
        AVFrame* filteredFrame = av_frame_alloc();
        if (av_buffersink_get_frame(bufferSinkCtx, filteredFrame) < 0) {
            av_frame_free(&filteredFrame);
            freeYUVFrame(yuvFrame);
            continue;
        }

        // 将滤镜处理后的帧送入编码器
        if (avcodec_send_frame(encoderCtx, filteredFrame) < 0) {
            std::cerr << "Error sending frame to encoder." << std::endl;
        }

        // 取出编码后的数据包
        AVPacket* pkt = av_packet_alloc();
        while (avcodec_receive_packet(encoderCtx, pkt) == 0) {
            packetQueue.push(pkt);
            pkt = av_packet_alloc();
        }

        av_frame_free(&filteredFrame);
        freeYUVFrame(yuvFrame);
    }

    // 刷新编码器
    avcodec_send_frame(encoderCtx, nullptr);
    AVPacket* pkt = av_packet_alloc();
    while (avcodec_receive_packet(encoderCtx, pkt) == 0) {
        packetQueue.push(pkt);
        pkt = av_packet_alloc();
    }
    av_packet_free(&pkt);

    packetQueue.setFinished();
    av_frame_free(&frame);
    std::cout << "Video encoding finished." << std::endl;
}

AVCodecContext* VideoEncoder::getEncoderContext() const {
    return encoderCtx;
}
