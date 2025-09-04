#include "ringbuffer.h"
#include <algorithm>

RingBuffer1::RingBuffer1(size_t capacity)
    : capacity(capacity), readIndex(0), writeIndex(0), dataSize(0), finished(false) {
    buffer.resize(capacity);
}

bool RingBuffer1::write(const uint8_t* data, size_t size) {
    std::unique_lock<std::mutex> lock(mtx);
    // 若可写空间不足，则等待
    while (capacity - dataSize < size && !finished) {
        cv.wait(lock);
    }
    if (capacity - dataSize < size) {
        // 即使等待后空间仍不足
        return false;
    }
    // 分两段写入
    size_t firstPart = std::min(size, capacity - writeIndex);
    std::copy(data, data + firstPart, buffer.begin() + writeIndex);
    size_t secondPart = size - firstPart;
    if (secondPart > 0) {
        std::copy(data + firstPart, data + firstPart + secondPart, buffer.begin());
    }
    writeIndex = (writeIndex + size) % capacity;
    dataSize += size;
    cv.notify_all();
    return true;
}

size_t RingBuffer1::read(uint8_t* data, size_t size) {
    std::unique_lock<std::mutex> lock(mtx);
    while (dataSize == 0 && !finished) {
        cv.wait(lock);
    }
    size_t bytesToRead = std::min(size, dataSize);
    if (bytesToRead == 0) {
        return 0;
    }
    size_t firstPart = std::min(bytesToRead, capacity - readIndex);
    std::copy(buffer.begin() + readIndex, buffer.begin() + readIndex + firstPart, data);
    size_t secondPart = bytesToRead - firstPart;
    if (secondPart > 0) {
        std::copy(buffer.begin(), buffer.begin() + secondPart, data + firstPart);
    }
    readIndex = (readIndex + bytesToRead) % capacity;
    dataSize -= bytesToRead;
    cv.notify_all();
    return bytesToRead;
}

size_t RingBuffer1::available() {
    std::lock_guard<std::mutex> lock(mtx);
    return dataSize;
}

void RingBuffer1::setFinished() {
    std::lock_guard<std::mutex> lock(mtx);
    finished = true;
    cv.notify_all();
}

bool RingBuffer1::isFinished() {
    std::lock_guard<std::mutex> lock(mtx);
    return finished && dataSize == 0;
}
