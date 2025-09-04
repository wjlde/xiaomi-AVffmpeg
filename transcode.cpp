#include <iostream>
#include <thread>
extern "C" {
    #include <libavformat/avformat.h>
    #include <libavcodec/avcodec.h>
}
#include "queue.h"            // SafeQueue 模板
#include "demuxer.h"          // Demuxer：解复用视频和音频包
#include "video_decoder.h"    // VideoDecoder：视频解码器
#include "video_encoder.h"    // VideoEncoder：视频编码器
#include "audio_decoder.h"    // AudioDecoder：音频解码器
#include "audio_encoder.h"    // AudioEncoder：音频编码器
#include "ringbuffer.h"         //音频环形缓冲区
#include "ringbuffer1.h"        // RingBuffer 模板（视频部分）
#include "muxer.h"            // Muxer：复用器，输出 MP4 文件，保证音视频同步

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " input_file output_file" << std::endl;
        return -1;
    }
    const char* inputFile  = argv[1];
    const char* outputFile = argv[2];

   

    // 打开输入文件
    AVFormatContext* fmtCtx = nullptr;
    if (avformat_open_input(&fmtCtx, inputFile, nullptr, nullptr) != 0) {
        std::cerr << "Could not open input file." << std::endl;
        return -1;
    }
    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) {
        std::cerr << "Could not find stream info." << std::endl;
        return -1;
    }

    // 查找视频和音频流索引
    int videoStreamIndex = -1;
    int audioStreamIndex = -1;
    for (unsigned int i = 0; i < fmtCtx->nb_streams; i++) {
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && videoStreamIndex < 0)
            videoStreamIndex = i;
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && audioStreamIndex < 0)
            audioStreamIndex = i;
    }
    if (videoStreamIndex == -1) {
        std::cerr << "No video stream found." << std::endl;
        return -1;
    }
    if (audioStreamIndex == -1) {
        std::cerr << "No audio stream found." << std::endl;
        return -1;
    }

   
    // 视频解码器配置
    
    AVCodecParameters* videoCodecPar = fmtCtx->streams[videoStreamIndex]->codecpar;
    AVCodec* videoDecoderCodec = avcodec_find_decoder(videoCodecPar->codec_id);
    if (!videoDecoderCodec) {
        std::cerr << "Video decoder not found." << std::endl;
        return -1;
    }
    AVCodecContext* videoDecCtx = avcodec_alloc_context3(videoDecoderCodec);
    avcodec_parameters_to_context(videoDecCtx, videoCodecPar);
    if (avcodec_open2(videoDecCtx, videoDecoderCodec, nullptr) < 0) {
        std::cerr << "Could not open video decoder." << std::endl;
        return -1;
    }

 
    // 音频解码器配置
  
    AVCodecParameters* audioCodecPar = fmtCtx->streams[audioStreamIndex]->codecpar;
    AVCodec* audioDecoderCodec = avcodec_find_decoder(audioCodecPar->codec_id);
    if (!audioDecoderCodec) {
        std::cerr << "Audio decoder not found." << std::endl;
        return -1;
    }
    AVCodecContext* audioDecCtx = avcodec_alloc_context3(audioDecoderCodec);
    avcodec_parameters_to_context(audioDecCtx, audioCodecPar);
    if (avcodec_open2(audioDecCtx, audioDecoderCodec, nullptr) < 0) {
        std::cerr << "Could not open audio decoder." << std::endl;
        return -1;
    }

    
    // 音频编码器配置
    
    AVCodec* audioEncoderCodec = avcodec_find_encoder(AV_CODEC_ID_AC3);
    if (!audioEncoderCodec) {
        std::cerr << "Audio encoder not found." << std::endl;
        return -1;
    }
    AVCodecContext* audioEncCtx = avcodec_alloc_context3(audioEncoderCodec);
    audioEncCtx->sample_rate = audioDecCtx->sample_rate;
    audioEncCtx->channel_layout = audioDecCtx->channel_layout;
    audioEncCtx->channels = av_get_channel_layout_nb_channels(audioEncCtx->channel_layout);
    // 强制使用编码器支持的采样格式，这里以 AC3 
    audioEncCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
    audioEncCtx->time_base = {1, audioEncCtx->sample_rate};
    audioEncCtx->bit_rate = 64000; 
    if (avcodec_open2(audioEncCtx, audioEncoderCodec, nullptr) < 0) {
        std::cerr << "Could not open audio encoder." << std::endl;
        return -1;
    }

   
    // 建立各个线程之间的数据通道
   
    // 视频部分
    SafeQueue<AVPacket*> videoPacketQueue;    // Demuxer → 视频解码器
    SafeQueue<AVPacket*> videoEncodedQueue;     // 视频编码器 → 复用器
    RingBuffer<YUVFrame*> videoRingBuffer(10);    // 视频解码器 → 视频编码器

    // 音频部分
    SafeQueue<AVPacket*> audioPacketQueue;      // Demuxer → 音频解码器
    SafeQueue<AVPacket*> audioEncodedQueue;       // 音频编码器 → 复用器
    size_t audioRingBufferSize = 192000;          // 根据需要调整大小（单位字节）
   
    RingBuffer1 ringBuffer1(audioRingBufferSize);


   
    // 构造各模块对象
   
    // Demuxer：同时将视频和音频包分别推入队列
    Demuxer demuxer(fmtCtx, videoPacketQueue, audioPacketQueue, videoStreamIndex, audioStreamIndex);

    VideoDecoder videoDecoder(videoPacketQueue, videoDecCtx, videoRingBuffer);
    VideoEncoder videoEncoder(videoDecCtx->width, videoDecCtx->height, videoRingBuffer,
                               videoEncodedQueue, fmtCtx->streams[videoStreamIndex]->time_base);

    
    
   
    int sample_rate = audioDecCtx->sample_rate;
    int channels = audioDecCtx->channels;
    int bit_rate = 130519; 
    AudioEncoder audioEncoder(&ringBuffer1, audioEncodedQueue, sample_rate, channels, bit_rate);
    AudioDecoder audioDecoder(audioPacketQueue, audioDecCtx, &ringBuffer1);
    
    
    
    // Muxer：同时接收视频和音频编码后的 AVPacket，并保证同步输出 MP4
    // 传入视频和音频编码器上下文，以便复制编码参数
    Muxer muxer(outputFile,
                fmtCtx->streams[videoStreamIndex]->time_base,
                fmtCtx->streams[audioStreamIndex]->time_base,
                videoEncodedQueue, audioEncodedQueue,
                videoEncoder.getEncoderContext(), audioEncoder.getCodecContext());

   
    // 启动各线程
    std::thread demuxerThread(&Demuxer::run, &demuxer);
    std::thread videoDecoderThread(&VideoDecoder::run, &videoDecoder);
    std::thread videoEncoderThread(&VideoEncoder::run, &videoEncoder);
    std::thread audioDecoderThread([&](){ audioDecoder.run(); });
    // std::thread audioEncoderThread([&](){ audioEncoder.run(); });
    std::thread audioEncoderThread([&](){ 
        std::cout << "[状态] 音频编码器启动" << std::endl;
        audioEncoder.run(); 
        std::cout << "[状态] 音频编码器退出" << std::endl;
    });

    std::thread muxerThread(&Muxer::run, &muxer);


    demuxerThread.join();
    videoDecoderThread.join();
    videoEncoderThread.join();
    audioDecoderThread.join();
    audioEncoderThread.join();
    muxerThread.join();

    // 清理资源
    avcodec_free_context(&videoDecCtx);
    avcodec_free_context(&audioDecCtx);
    // AudioEncoder 与 VideoEncoder 内部会释放各自的编码器上下文
    avformat_close_input(&fmtCtx);

    return 0;
}
