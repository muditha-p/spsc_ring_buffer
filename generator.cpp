#include "generator.h"
#include <chrono>

Generator::Generator(int seed, int midpoint, int spread, uint64_t count, int interval) : midpoint(midpoint), rand(seed), spread(spread), count(count), pick_price(midpoint - spread, midpoint + spread), generation_interval(interval) {}

void Generator::run_engine(lf_spsc_ring_buffer<Inbound_Message>& inbound_queue) {
    
    using clock = std::chrono::steady_clock;

    const auto interval = std::chrono::nanoseconds(generation_interval); 
    const auto start = clock::now();                        

    for (uint64_t i = 0; i < count; ++i) {
        const auto target = start + i * interval;    
        while (clock::now() < target) {} 

         bool is_cancel_ = is_cancel(rand);
        
        if (is_cancel_ && next_order_id > 1000) {
            // Create a cancel order
            std::uniform_int_distribution<uint64_t> pick_cancel_id(next_order_id-1-1000, next_order_id-1);    
            uint64_t id = pick_cancel_id(rand);

            uint64_t timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now().time_since_epoch()).count();
            
            
            continual_push(inbound_queue, Cancel_Request{id, timestamp});
        } else {
            // Create a normal order
            int price = pick_price(rand);
            Side side = is_buy(rand) ? Side::buy : Side::sell; 
            int qty = pick_qty(rand);

            uint64_t timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now().time_since_epoch()).count();
            
            continual_push(inbound_queue, Order{next_order_id, price, qty, side, Book_Status::valid, timestamp});
            next_order_id++;
        }
        messages_sent++;

    }


    continual_push(inbound_queue, End{});
}