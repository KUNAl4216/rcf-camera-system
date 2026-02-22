#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <vector>
#include <mutex>
#include <condition_variable>
#include <chrono>

/**
 * @brief Thread-safe ring buffer for stream distribution
 *
 * Used to pass encoded frames from the encoder thread
 * to consumer threads (RTSP server, recording, etc.).
 *
 * When full, oldest items are overwritten (drop-oldest policy)
 * to prevent blocking the encoder.
 */
template<typename T>
class RingBuffer {
public:
    explicit RingBuffer(size_t capacity)
        : m_buffer(capacity), m_capacity(capacity),
          m_head(0), m_tail(0), m_count(0) {
    }

    ~RingBuffer() = default;

    // Non-copyable
    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;

    /**
     * @brief Push item into buffer (producer side)
     *
     * If buffer is full, overwrites oldest item.
     * Never blocks the producer.
     */
    void push(const T& item) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_buffer[m_head] = item;
        m_head = (m_head + 1) % m_capacity;

        if (m_count == m_capacity) {
            // Overwrite oldest: advance tail
            m_tail = (m_tail + 1) % m_capacity;
        } else {
            m_count++;
        }

        m_not_empty.notify_one();
    }

    /**
     * @brief Push item using move semantics
     */
    void push(T&& item) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_buffer[m_head] = std::move(item);
        m_head = (m_head + 1) % m_capacity;

        if (m_count == m_capacity) {
            m_tail = (m_tail + 1) % m_capacity;
        } else {
            m_count++;
        }

        m_not_empty.notify_one();
    }

    /**
     * @brief Pop item from buffer (consumer side)
     * @param item Output item
     * @param timeout_ms Timeout in milliseconds (0 = non-blocking)
     * @return true if item was popped, false on timeout/empty
     */
    bool pop(T& item, int timeout_ms = 0) {
        std::unique_lock<std::mutex> lock(m_mutex);

        if (timeout_ms > 0) {
            if (!m_not_empty.wait_for(lock,
                    std::chrono::milliseconds(timeout_ms),
                    [this] { return m_count > 0; })) {
                return false;
            }
        } else {
            if (m_count == 0) {
                return false;
            }
        }

        item = std::move(m_buffer[m_tail]);
        m_tail = (m_tail + 1) % m_capacity;
        m_count--;
        return true;
    }

    /**
     * @brief Read latest item without removing it
     */
    bool peek(T& item) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_count == 0) {
            return false;
        }
        // Latest item is at (m_head - 1)
        size_t latest = (m_head + m_capacity - 1) % m_capacity;
        item = m_buffer[latest];
        return true;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_count;
    }

    bool empty() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_count == 0;
    }

    bool full() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_count == m_capacity;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_head = 0;
        m_tail = 0;
        m_count = 0;
    }

private:
    std::vector<T> m_buffer;
    size_t m_capacity;
    size_t m_head;
    size_t m_tail;
    size_t m_count;
    mutable std::mutex m_mutex;
    std::condition_variable m_not_empty;
};

#endif // RING_BUFFER_H
