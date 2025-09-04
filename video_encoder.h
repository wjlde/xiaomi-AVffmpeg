#ifndef VIDEO_ENCODER_H
#define VIDEO_ENCODER_H

extern "C" {
    #include <libavcodec/avcodec.h>
    #include <libavformat/avformat.h>
    #include <libavutil/opt.h>
    #include <libavutil/imgutils.h>
    #include <libavutil/time.h>
    #include <libavutil/rational.h>
    #include <libavutil/pixdesc.h>
    #include <libavfilter/avfilter.h>
    #include <libavfilter/buffersrc.h>
    #include <libavfilter/buffersink.h>
}

#include "ringbuffer1.h"
#include "queue.h"

// YUV 视频帧数据结构

// 视频编码类
class VideoEncoder {
public:
    VideoEncoder(int width, int height, 
                 RingBuffer<YUVFrame*>& ringBuffer, 
                 SafeQueue<AVPacket*>& packetQueue, 
                 AVRational time_base);
    ~VideoEncoder();

    void run(); // 启动编码线程
    AVCodecContext* getEncoderContext() const;

private:
    int width;
    int height;
    AVCodecContext* encoderCtx;
    AVRational time_base;
    RingBuffer<YUVFrame*>& ringBuffer;
    SafeQueue<AVPacket*>& packetQueue;

    // FFmpeg 滤镜处理相关
    AVFilterGraph* filterGraph;
    AVFilterContext* bufferSrcCtx;
    AVFilterContext* bufferSinkCtx;
    
    bool initFilters(); // 初始化滤镜
};

#endif // VIDEO_ENCODER_H
