#ifndef RINGBUFFER_H
#define RINGBUFFER_H

#include <vector>
#include <mutex>
#include <condition_variable>
#include <cstdint>
#include <cstddef>

class RingBuffer1 {
public:
    explicit RingBuffer1(size_t capacity);
    // 写数据到环形缓冲区，返回 true 表示写入成功
    bool write(const uint8_t* data, size_t size);
    // 从环形缓冲区读数据，返回实际读取的字节数
    size_t read(uint8_t* data, size_t size);
    // 获取当前可用数据字节数
    size_t available();
    // 标记不再写入数据
    void setFinished();
    // 判断是否写入结束且缓冲区已空
    bool isFinished();

private:
    std::vector<uint8_t> buffer;
    size_t capacity;
    size_t readIndex;
    size_t writeIndex;
    size_t dataSize;
    bool finished;
    std::mutex mtx;
    std::condition_variable cv;
};

#endif // RINGBUFFER_H
