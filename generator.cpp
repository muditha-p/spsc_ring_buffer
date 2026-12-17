#include "generator.h"

Generator::Generator(int seed, int midpoint, int spread, int count) : midpoint(midpoint), rand(seed), spread(spread), count(count), pick_price(midpoint - spread, midpoint + spread) {}

void Generator::run_engine(lf_spsc_ring_buffer<Inbound_Message>& inbound_queue) {
    
    while (next_order_id < count) {
        bool is_cancel_ = is_cancel(rand);
        
        if (is_cancel_ && next_order_id > 1000) {
            // Create a cancel order
            std::uniform_int_distribution<uint64_t> pick_cancel_id(next_order_id-1-1000, next_order_id-1);    
            uint64_t id = pick_cancel_id(rand);

            continual_push(inbound_queue, Cancel_Request{id});
        } else {
            // Create a normal order
            int price = pick_price(rand);
            Side side = is_buy(rand) ? Side::buy : Side::sell; 
            int qty = pick_qty(rand);
            
            continual_push(inbound_queue, Order{next_order_id, price, qty, side, Book_Status::valid});
            next_order_id++;
        }
    }

    continual_push(inbound_queue, End{});
}