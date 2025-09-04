#ifndef AUDIO_DECODER_H
#define AUDIO_DECODER_H

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}

#include "queue.h"
#include "ringbuffer.h"

class AudioDecoder {
public:
    AudioDecoder(SafeQueue<AVPacket*>& queue, AVCodecContext* codecCtx, RingBuffer1* ringBuffer);
    void run();

private:
    SafeQueue<AVPacket*>& packetQueue;
    AVCodecContext* codecCtx;
    RingBuffer1* ringBuffer; // 将解码后的 PCM 数据写入该环形缓冲区
};

#endif // AUDIO_DECODER_H
