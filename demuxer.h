#ifndef DEMUXER_H
#define DEMUXER_H

extern "C" {
#include <libavformat/avformat.h>
}

#include "queue.h"

class Demuxer {
public:
    Demuxer(AVFormatContext* fmtCtx,
            SafeQueue<AVPacket*>& videoQueue,
            SafeQueue<AVPacket*>& audioQueue,
            int videoStreamIndex,
            int audioStreamIndex);

    void run();

private:
    AVFormatContext* fmtCtx;
    SafeQueue<AVPacket*>& videoQueue;
    SafeQueue<AVPacket*>& audioQueue;
    int videoStreamIndex;
    int audioStreamIndex;
};

#endif // DEMUXER_H
