
#include "audio_encoder.h"
#include <iostream>
#include <cstring>
#include <thread>

AudioEncoder::AudioEncoder(RingBuffer1* ringBuffer, 
                          SafeQueue<AVPacket*>& packetQueue,
                          int sample_rate, 
                          int channels, 
                          int bit_rate,
                          float speed)
    : ringBuffer(ringBuffer), 
      packetQueue(packetQueue),
      speed(speed) 
{
    // 初始化编码器
    codec = avcodec_find_encoder(AV_CODEC_ID_AC3);
    if (!codec) {
        std::cerr << "[错误] AC3编码器未找到" << std::endl;
        return;
    }

    codecCtx = avcodec_alloc_context3(codec);
    codecCtx->bit_rate = bit_rate;
    codecCtx->sample_rate = sample_rate;
    codecCtx->channels = channels;
    codecCtx->channel_layout = av_get_default_channel_layout(channels);
    codecCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
    codecCtx->time_base = {1, sample_rate};

    // 验证采样格式
    const enum AVSampleFormat* p = codec->sample_fmts;
    while (p && *p != AV_SAMPLE_FMT_NONE) {
        if (*p == codecCtx->sample_fmt) break;
        p++;
    }
    if (!p || *p == AV_SAMPLE_FMT_NONE) {
        std::cerr << "[错误] 编码器不支持FLTP格式" << std::endl;
        avcodec_free_context(&codecCtx);
        return;
    }

    if (avcodec_open2(codecCtx, codec, nullptr) < 0) {
        std::cerr << "[错误] 无法打开编码器" << std::endl;
        avcodec_free_context(&codecCtx);
        return;
    }

    // 初始化Sonic流
    sonic = sonicCreateStream(sample_rate, channels);
    if (!sonic) {
        std::cerr << "[错误] 无法创建Sonic流" << std::endl;
        avcodec_free_context(&codecCtx);
        return;
    }
    sonicSetSpeed(sonic, speed);
    sonicSetPitch(sonic, 1.0f);
}

AudioEncoder::~AudioEncoder() {
    if (codecCtx) avcodec_free_context(&codecCtx);
    if (sonic) sonicDestroyStream(sonic);
}

void AudioEncoder::processBuffer(uint8_t* input_data, AVFrame* frame, int64_t& pts) {
    // 写入Sonic处理流
    const int samples = buffer_needed / (codecCtx->channels * sizeof(int16_t));
    if (sonicWriteShortToStream(sonic, reinterpret_cast<int16_t*>(input_data), samples) != 1) {
        std::cerr << "[警告] Sonic写入失败" << std::endl;
        return;
    }

    // 读取变速后数据
    int processed = sonicReadShortFromStream(sonic, 
        reinterpret_cast<int16_t*>(input_data), samples);
    
    if (processed <= 0) {
        std::cerr << "[警告] Sonic读取失败" << std::endl;
        return;
    }

    // 转换到FLTP格式
    int16_t* s16_data = reinterpret_cast<int16_t*>(input_data);
    float** fltp_data = reinterpret_cast<float**>(frame->extended_data);
    for (int ch = 0; ch < codecCtx->channels; ++ch) {
        for (int i = 0; i < frame->nb_samples; ++i) {
            fltp_data[ch][i] = s16_data[i * codecCtx->channels + ch] / 32768.0f;
        }
    }

    // 设置时间戳
    frame->pts = pts;
    pts += frame->nb_samples / speed;  // 变速调整

    // 发送到编码器
    if (avcodec_send_frame(codecCtx, frame) < 0) {
        std::cerr << "[错误] 发送帧失败" << std::endl;
    }
}

void AudioEncoder::flushEncoder() {
    // 发送空帧刷新编码器
    avcodec_send_frame(codecCtx, nullptr);
    
    // 接收所有残留包
    while (true) {
        AVPacket* pkt = av_packet_alloc();
        const int ret = avcodec_receive_packet(codecCtx, pkt);
        if (ret == AVERROR_EOF || ret == AVERROR(EAGAIN)) {
            av_packet_free(&pkt);
            break;
        } else if (ret < 0) {
            char err_buf[AV_ERROR_MAX_STRING_SIZE];
            av_strerror(ret, err_buf, sizeof(err_buf));
            std::cerr << "[错误] 接收包失败: " << err_buf << std::endl;
            av_packet_free(&pkt);
            break;
        }
        // 时间基转换
        pkt->pts = av_rescale_q(pkt->pts, codecCtx->time_base, {1, codecCtx->sample_rate});
        pkt->dts = pkt->pts;
        packetQueue.push(pkt);
    }
}

void AudioEncoder::run() {
    if (!codecCtx || !sonic) return;

    // 初始化音频帧
    AVFrame* frame = av_frame_alloc();
    const int frame_size = codecCtx->frame_size;
    frame->nb_samples = frame_size;
    frame->format = codecCtx->sample_fmt;
    frame->channel_layout = codecCtx->channel_layout;
    
    if (av_frame_get_buffer(frame, 0) < 0) {
        std::cerr << "[错误] 无法分配音频帧缓冲" << std::endl;
        av_frame_free(&frame);
        return;
    }

    // 计算缓冲区需求
    const int bytes_per_sample = av_get_bytes_per_sample(AV_SAMPLE_FMT_S16);
    buffer_needed = frame_size * codecCtx->channels * bytes_per_sample;
    uint8_t* input_buffer = new uint8_t[buffer_needed];
    int64_t pts = 0;

    // 主处理循环
    while (true) {
        size_t bytes_read = ringBuffer->read(input_buffer, buffer_needed);
        
        // 处理结束条件
        if (bytes_read == 0) {
            if (ringBuffer->isFinished()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        // 静音填充最后不完整帧
        if (bytes_read < buffer_needed && ringBuffer->isFinished()) {
            std::memset(input_buffer + bytes_read, 0, buffer_needed - bytes_read);
            std::cout << "[信息] 填充静音数据: " 
                      << (buffer_needed - bytes_read) << " 字节" << std::endl;
        }

        // 处理当前缓冲区
        processBuffer(input_buffer, frame, pts);

        // 接收编码包
        while (true) {
            AVPacket* pkt = av_packet_alloc();
            int ret = avcodec_receive_packet(codecCtx, pkt);
            if (ret == AVERROR(EAGAIN)) break;
            if (ret < 0) {
                av_packet_free(&pkt);
                break;
            }
            packetQueue.push(pkt);
        }
    }

    // 刷新编码器
    flushEncoder();

    // 清理资源
    delete[] input_buffer;
    av_frame_free(&frame);
    packetQueue.setFinished();
    std::cout << "[信息] 音频编码完成，共处理 " << pts << " 个样本" << std::endl;
}
