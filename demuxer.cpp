#include "demuxer.h"
#include <iostream>

extern "C" {
#include <libavformat/avformat.h>
}

Demuxer::Demuxer(AVFormatContext* fmtCtx,
                 SafeQueue<AVPacket*>& videoQueue,
                 SafeQueue<AVPacket*>& audioQueue,
                 int videoStreamIndex,
                 int audioStreamIndex)
    : fmtCtx(fmtCtx),
      videoQueue(videoQueue),
      audioQueue(audioQueue),
      videoStreamIndex(videoStreamIndex),
      audioStreamIndex(audioStreamIndex) {}

void Demuxer::run() {
    AVPacket* packet = av_packet_alloc();
    while (av_read_frame(fmtCtx, packet) >= 0) {
        // 为每个包申请一个新的内存，并拷贝数据
        AVPacket* pkt = av_packet_alloc();
        if (av_packet_ref(pkt, packet) < 0) {
            av_packet_free(&pkt);
            break;
        }
        if (packet->stream_index == videoStreamIndex) {
            videoQueue.push(pkt);
        } else if (packet->stream_index == audioStreamIndex) {
            audioQueue.push(pkt);
        } else {
            av_packet_free(&pkt);
        }
        av_packet_unref(packet);
    }
    av_packet_free(&packet);
    // 标记队列结束
    videoQueue.setFinished();
    audioQueue.setFinished();
    std::cout << "Demux 完成" << std::endl;
}
