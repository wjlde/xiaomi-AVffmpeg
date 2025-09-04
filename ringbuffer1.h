#ifndef RingBuffer_H
#define RingBuffer_H

#include <vector>
#include <mutex>
#include <condition_variable>
#include <cstdint>

// 定义 YUV 帧结构，使用 YUV420P 格式
struct YUVFrame {
    uint8_t* data[3];   // Y, U, V 数据指针
    int linesize[3];    // 每个平面的步长
    int width;
    int height;
    int64_t pts;        // 时间戳
};

//创建一个 YUVFrame，并为各个平面分配内存
inline YUVFrame* createYUVFrame(int width, int height, int64_t pts = 0) {
    YUVFrame* frame = new YUVFrame;
    frame->width = width;
    frame->height = height;
    frame->pts = pts;
    int y_size = width * height;
    int uv_size = (width / 2) * (height / 2);
    frame->data[0] = new uint8_t[y_size];
    frame->data[1] = new uint8_t[uv_size];
    frame->data[2] = new uint8_t[uv_size];
    frame->linesize[0] = width;
    frame->linesize[1] = width / 2;
    frame->linesize[2] = width / 2;
    return frame;
}

// 辅助函数：释放 YUVFrame 的内存
inline void freeYUVFrame(YUVFrame* frame) {
    if (!frame) return;
    delete[] frame->data[0];
    delete[] frame->data[1];
    delete[] frame->data[2];
    delete frame;
}

// 模板环形缓冲区（固定容量、线程安全）
template <typename T>
class RingBuffer {
public:
    RingBuffer(size_t capacity) : capacity(capacity), buffer(capacity), head(0), tail(0), count(0), finished(false) {}

    // 入队，若满则阻塞
    void push(T item) {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_notFull.wait(lock, [this]() { return count < capacity || finished; });
        if (finished) return; // 已结束，不再接收新数据
        buffer[tail] = item;
        tail = (tail + 1) % capacity;
        ++count;
        m_notEmpty.notify_one();
    }

    // 出队，若空则阻塞；若结束且空则返回 false
    bool pop(T &item) {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_notEmpty.wait(lock, [this]() { return count > 0 || finished; });
        if (count == 0) return false;
        item = buffer[head];
        head = (head + 1) % capacity;
        --count;
        m_notFull.notify_one();
        return true;
    }

    // 标记缓冲区结束，不再接收数据
    void setFinished() {
        std::unique_lock<std::mutex> lock(m_mutex);
        finished = true;
        m_notEmpty.notify_all();
        m_notFull.notify_all();
    }

private:
    size_t capacity;
    std::vector<T> buffer;
    size_t head;
    size_t tail;
    size_t count;
    bool finished;
    std::mutex m_mutex;
    std::condition_variable m_notEmpty;
    std::condition_variable m_notFull;
};

#endif // RingBuffer_H
