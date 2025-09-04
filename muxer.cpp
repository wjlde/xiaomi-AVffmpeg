#include "muxer.h"
#include <iostream>
#include <libavutil/error.h>

Muxer::Muxer(const char* outputFile, AVRational videoTimeBase, AVRational audioTimeBase,
             SafeQueue<AVPacket*>& videoQueue, SafeQueue<AVPacket*>& audioQueue,
             AVCodecContext* videoEncCtx, AVCodecContext* audioEncCtx)
    : outputFile(outputFile), videoTimeBase(videoTimeBase), audioTimeBase(audioTimeBase),
      videoQueue(videoQueue), audioQueue(audioQueue), fmtCtx(nullptr), videoStream(nullptr), audioStream(nullptr)
{
    int ret = avformat_alloc_output_context2(&fmtCtx, nullptr, nullptr, outputFile);
    if (ret < 0 || !fmtCtx) {
        std::cerr << "Muxer: Could not allocate output format context." << std::endl;
        return;
    }
    // 新建视频流
    videoStream = avformat_new_stream(fmtCtx, nullptr);
    if (!videoStream) {
        std::cerr << "Muxer: Failed allocating video stream." << std::endl;
    }
    videoStream->time_base = videoTimeBase;
    ret = avcodec_parameters_from_context(videoStream->codecpar, videoEncCtx);
    if (ret < 0) {
        std::cerr << "Muxer: Failed to copy video encoder parameters to output stream." << std::endl;
    }
    
    // 新建音频流
    audioStream = avformat_new_stream(fmtCtx, nullptr);
    if (!audioStream) {
        std::cerr << "Muxer: Failed allocating audio stream." << std::endl;
    }
    audioStream->time_base = audioTimeBase;
    ret = avcodec_parameters_from_context(audioStream->codecpar, audioEncCtx);
    if (ret < 0) {
        std::cerr << "Muxer: Failed to copy audio encoder parameters to output stream." << std::endl;
    }
}

Muxer::~Muxer() {
    if (fmtCtx) {
        if (!(fmtCtx->oformat->flags & AVFMT_NOFILE))
            avio_closep(&fmtCtx->pb);
        avformat_free_context(fmtCtx);
    }
}

void Muxer::run() {
    if (!fmtCtx)
        return;
    // 打开输出文件
    if (!(fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&fmtCtx->pb, outputFile, AVIO_FLAG_WRITE) < 0) {
            std::cerr << "Muxer: Could not open output file." << std::endl;
            return;
        }
    }
    // 写入文件头
    if (avformat_write_header(fmtCtx, nullptr) < 0) {
        std::cerr << "Muxer: Error occurred when writing header." << std::endl;
        return;
    }
    
    AVPacket* videoPkt = nullptr;
    AVPacket* audioPkt = nullptr;
    bool videoFinished = false;
    bool audioFinished = false;
    
    // 交错写入视频和音频包，确保音视频同步
    while (!videoFinished || !audioFinished) {
        if (!videoPkt && !videoFinished) {
            if (!videoQueue.pop(videoPkt))
                videoFinished = true;
        }
        if (!audioPkt && !audioFinished) {
            if (!audioQueue.pop(audioPkt))
                audioFinished = true;
        }
        
        if (videoPkt && audioPkt) {
            // 比较时间戳，选择较早的包写入
            if (av_compare_ts(videoPkt->pts, videoTimeBase, audioPkt->pts, audioTimeBase) <= 0) {
                videoPkt->stream_index = videoStream->index;
                av_packet_rescale_ts(videoPkt, videoTimeBase, videoStream->time_base);
                if (av_interleaved_write_frame(fmtCtx, videoPkt) < 0) {
                    std::cerr << "Muxer: Error writing video packet." << std::endl;
                }
                av_packet_free(&videoPkt);
            } else {
                audioPkt->stream_index = audioStream->index;
                av_packet_rescale_ts(audioPkt, audioTimeBase, audioStream->time_base);
                if (av_interleaved_write_frame(fmtCtx, audioPkt) < 0) {
                    std::cerr << "Muxer: Error writing audio packet." << std::endl;
                }
                av_packet_free(&audioPkt);
            }
        } else if (videoPkt) {
            videoPkt->stream_index = videoStream->index;
            av_packet_rescale_ts(videoPkt, videoTimeBase, videoStream->time_base);
            if (av_interleaved_write_frame(fmtCtx, videoPkt) < 0) {
                std::cerr << "Muxer: Error writing video packet." << std::endl;
            }
            av_packet_free(&videoPkt);
        } else if (audioPkt) {
            audioPkt->stream_index = audioStream->index;
            av_packet_rescale_ts(audioPkt, audioTimeBase, audioStream->time_base);
            if (av_interleaved_write_frame(fmtCtx, audioPkt) < 0) {
                std::cerr << "Muxer: Error writing audio packet." << std::endl;
            }
            av_packet_free(&audioPkt);
        }
    }
    
    av_write_trailer(fmtCtx);
    std::cout << "Muxer: Muxing finished." << std::endl;
}
