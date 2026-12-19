#pragma once
#include "lf_ring_buffer.h"
#include "types.h"
#include <random>

static void continual_push(lf_spsc_ring_buffer<Inbound_Message>&r, const Inbound_Message& v) {
    while (!r.push(v)) {}
}


class Generator {
    int midpoint{0}, spread{0};
    uint64_t next_order_id{1};
    std::mt19937 rand;
    std::bernoulli_distribution is_cancel{0.2}, is_buy{0.5};
    std::uniform_int_distribution<int> pick_price;
    std::uniform_int_distribution<int> pick_qty{1, 10};
    int count{0}, messages_sent{0};
    int generation_interval{0};

public:
    Generator(int seed, int midpoint, int spread, uint64_t count, int interval);

    int get_messages_sent() const { return messages_sent; }
    
    void run_engine(lf_spsc_ring_buffer<Inbound_Message>& inbound_queue);
};