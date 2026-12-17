#pragma once
#include <vector>
#include <atomic>
#include <optional>
#include <new>

inline constexpr std::size_t cache_line_size = 64;

template<typename T>
class lf_spsc_ring_buffer {
    std::vector<T> buffer;
    const size_t mask;

    alignas(cache_line_size) std::atomic<size_t> head{0};
    alignas(cache_line_size) std::atomic<size_t> tail{0};

public:
    explicit lf_spsc_ring_buffer(int n)
    : buffer(static_cast<size_t>(1) << n), mask((static_cast<size_t>(1) << n) - 1) {}

    bool push(const T& val) {
        const size_t tail_ = tail.load(std::memory_order_relaxed);
        
        const size_t head_ = head.load(std::memory_order_acquire);
        
        const size_t next_tail = (tail_ + 1) & mask;
        
        if (next_tail == head_) {
            return false;
        }
        
        buffer[tail_] = val;

        tail.store(next_tail, std::memory_order_release);
        
        return true;
    }

    std::optional<T> pop() {
        const size_t head_ = head.load(std::memory_order_relaxed);

        const size_t tail_ = tail.load(std::memory_order_acquire);
        
        if (head_ == tail_) return std::nullopt;
        
        const size_t next_head = (head_ + 1) & mask;
        
        T currHeadVal = buffer[head_];

        head.store(next_head, std::memory_order_release);

        return currHeadVal;
    }
};
