#include "lf_ring_buffer.h"
#include <thread>
#include <functional>
#include <iostream>
#include <chrono>

#include "order_book.h"

template<typename T>
T instantiate(int cntr);

template<>
Order instantiate<Order>(int cntr) {
    Order order = Order{static_cast<uint64_t>(cntr), cntr * 2};

    return order;
}


template<typename T>
void push_rep(lf_spsc_ring_buffer<T>& r, int sz, std::atomic<bool>& start) {
    int cntr = 0;

    while (!start.load(std::memory_order_relaxed)) {}

    while (cntr < sz) {
        auto item = instantiate<T>(cntr);

        if (r.push(item)) {
            cntr++;
        }
    }
}

template<typename T>
bool validate(const T& item, int cntr);

template<>
bool validate<Order>(const Order& order, int cntr) {
    return (order.ID == cntr && order.price == cntr * 2);
}

template<typename T>
void pop_rep(lf_spsc_ring_buffer<T>& r, int sz, int& errors, std::atomic<bool>& start) {
    int cntr = 0;

    while (!start.load(std::memory_order_relaxed)) {}

    while (cntr < sz) {
        auto item = r.pop();

        if (item.has_value()) {
            if (!validate<T>(*item, cntr)) errors++;
            cntr++;
        }
    }
}


int main() {
    int n{4};

    const int push_qty = 100'000'000;

    int errors{0};

    std::atomic<bool> start{false};
    
    lf_spsc_ring_buffer<Order> spsc_rb(n);
    
    std::thread p(push_rep<Order>, std::ref(spsc_rb), push_qty, std::ref(start)), c(pop_rep<Order>, std::ref(spsc_rb), push_qty, std::ref(errors), std::ref(start));
    
    auto t1 = std::chrono::steady_clock::now();

    start.store(true, std::memory_order_relaxed);

    if (p.joinable()) {
        p.join();
    }

    if (c.joinable()) {
        c.join();
    }

    auto t2 = std::chrono::steady_clock::now();

    const auto double_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count() * 1.0 / push_qty;

    std::cout << "ns/item: " << double_ns << " ns\n";
    if (errors) std::cout << "Status: failed.\n";
    else std::cout << "Status: passed.\n";

    return 0;
}