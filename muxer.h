#ifndef MUXER_H
#define MUXER_H

extern "C" {
#include <libavformat/avformat.h>
}
#include "queue.h"

// Muxer：负责将视频和音频编码后的 AVPacket 交错写入 MP4 文件，保证音视频同步输出
class Muxer {
public:
 
    Muxer(const char* outputFile, AVRational videoTimeBase, AVRational audioTimeBase,
          SafeQueue<AVPacket*>& videoQueue, SafeQueue<AVPacket*>& audioQueue,
          AVCodecContext* videoEncCtx, AVCodecContext* audioEncCtx);
    ~Muxer();
    void run();

private:
    const char* outputFile;
    AVRational videoTimeBase;
    AVRational audioTimeBase;
    SafeQueue<AVPacket*>& videoQueue;
    SafeQueue<AVPacket*>& audioQueue;
    AVFormatContext* fmtCtx;
    AVStream* videoStream;
    AVStream* audioStream;
};

#endif // MUXER_H
