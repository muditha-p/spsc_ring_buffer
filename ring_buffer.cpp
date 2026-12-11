// Producer at Tail, Consumer at Head


// An acquire load guarantees that every read and write after it stays after it. 
// A release store guarantees that every read and write before it in that thread stays before it. 

// When one thread does a release store to a variable and another thread does an acquire load that reads that value, everything the first thread did before the store is guaranteed to be seen by the second thread after the load.

// Release/acquire lets one thread publish its earlier writes to another thread. When an acquire load sees the value from a release store, every write made before that store is visible after that load.

#include <vector>
#include <atomic>
#include <optional>
#include <new>

class spsc_ring_buffer {
    std::vector<int> buffer;
    const size_t mask;

    alignas(std::hardware_destructive_interference_size) std::atomic<size_t> head{0};
    alignas(std::hardware_destructive_interference_size) std::atomic<size_t> tail{0};

public:
    explicit spsc_ring_buffer(int n) : buffer(static_cast<size_t>(1) << n), mask((static_cast<size_t>(1) << n) - 1) {}

    bool push(int val) {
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

    std::optional<int> pop() {
        const size_t head_ = head.load(std::memory_order_relaxed);

        const size_t tail_ = tail.load(std::memory_order_acquire);
        
        if (head_ == tail_) return std::nullopt;
        
        const size_t next_head = (head_ + 1) & mask;
        
        int currHeadVal = buffer[head_];

        head.store(next_head, std::memory_order_release);

        return currHeadVal;
    }
};
