
#ifndef AUDIO_ENCODER_H
#define AUDIO_ENCODER_H

#include "ringbuffer.h"
#include "queue.h"
#include <atomic>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/frame.h>
#include "sonic.h"
}

class AudioEncoder {
public:
    AudioEncoder(RingBuffer1* ringBuffer, 
                SafeQueue<AVPacket*>& packetQueue,
                int sample_rate, 
                int channels, 
                int bit_rate,
                float speed =3.0f);
    ~AudioEncoder();
    
    void run();
    AVCodecContext* getCodecContext() const { return codecCtx; }

private:
    RingBuffer1* ringBuffer;
    SafeQueue<AVPacket*>& packetQueue;
    AVCodecContext* codecCtx = nullptr;
    const AVCodec* codec = nullptr;
    sonicStream sonic = nullptr;
    float speed;
    int buffer_needed = 0;

    void processBuffer(uint8_t* input_data, AVFrame* frame, int64_t& pts);
    void flushEncoder();

    AudioEncoder(const AudioEncoder&) = delete;
    AudioEncoder& operator=(const AudioEncoder&) = delete;
};

#endif // AUDIO_ENCODER_H



