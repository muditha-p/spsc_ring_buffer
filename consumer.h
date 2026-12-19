#pragma once
#include <unordered_map>
#include <cstdint>
#include "lf_ring_buffer.h"
#include "types.h"
#include <iostream>

class Consumer {
    std::unordered_map<uint64_t, Order_Record> order_info;
    std::vector<uint64_t> order_latencies, cancel_latencies;
    int order_cnt{0}, fill_cnt{0}, successful_cancels{0}, failed_cancels{0}, error_cnt{0}, rejected_orders{0};
    
public:
    Consumer(int num_orders);

    std::vector<uint64_t>& get_order_latencies();

    std::vector<uint64_t>& get_cancel_latencies();

    void get_stats(); 

    void run(lf_spsc_ring_buffer<Outbound_Message>& outbound_queue);

};