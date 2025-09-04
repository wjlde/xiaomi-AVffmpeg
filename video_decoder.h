#ifndef VIDEO_DECODER_H
#define VIDEO_DECODER_H

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
#include "queue.h"
#include "ringbuffer1.h"

class VideoDecoder {
public:
    // packetQueue 为 Demuxer 推送的 AVPacket 队列，ringBuffer 用于存放解码后的 YUVFrame
    VideoDecoder(SafeQueue<AVPacket*>& packetQueue, AVCodecContext* codecCtx, RingBuffer<YUVFrame*>& ringBuffer);
    void run();
private:
    SafeQueue<AVPacket*>& packetQueue;
    AVCodecContext* codecCtx;
    RingBuffer<YUVFrame*>& ringBuffer;
};

#endif // VIDEO_DECODER_H
