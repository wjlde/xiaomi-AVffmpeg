// queue.cpp
#ifndef QUEUE_CPP
#define QUEUE_CPP

#include <queue>
#include <mutex>
#include <condition_variable>

template <typename T>
class SafeQueue {
public:
    // 入队
    void push(const T& value) {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_queue.push(value);
        m_condition.notify_one();
    }
    
    // 出队，若队列为空则阻塞；若已结束且队列为空返回 false
    bool pop(T &value) {
        std::unique_lock<std::mutex> lock(m_mutex);
        while (m_queue.empty()) {
            if (m_finished)
                return false;
            m_condition.wait(lock);
        }
        value = m_queue.front();
        m_queue.pop();
        return true;
    }
    
    // 标记队列不再有数据
    void setFinished() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_finished = true;
        m_condition.notify_all();
    }
    
    bool empty() {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_queue.empty();
    }

private:
    std::queue<T> m_queue;
    std::mutex m_mutex;
    std::condition_variable m_condition;
    bool m_finished = false;
};

#endif // QUEUE_CPP
