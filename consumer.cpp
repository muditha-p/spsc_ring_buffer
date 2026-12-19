#include "lf_ring_buffer.h"

#include "consumer.h"
#include <chrono>

Consumer::Consumer(int num_orders) {
    order_latencies.reserve(num_orders);
    cancel_latencies.reserve(num_orders);
}

std::vector<uint64_t>& Consumer::get_cancel_latencies() {
    return cancel_latencies;
}

std::vector<uint64_t>& Consumer::get_order_latencies() {
    return order_latencies;
}

void Consumer::get_stats() {
    std::cout << "Orders Received: " << order_cnt << "\n";
    std::cout << "Fills: " << fill_cnt << "\n";
        std::cout << "Rejected Orders: "<< rejected_orders << "\n";
    
    int total_cancels = successful_cancels + failed_cancels;
    
    std::cout << "Cancels: " << successful_cancels * 100.0 / total_cancels << "% | " << "(" << successful_cancels << " successful | " << failed_cancels << " failed)" << "\n";
    std::cout << "Errors: "<< error_cnt << "\n";
}

void Consumer::run(lf_spsc_ring_buffer<Outbound_Message>& outbound_queue) {

    while (true) {
        std::optional<Outbound_Message> message = outbound_queue.pop();

        if (!message.has_value()) continue;

        // Order Result
        if (Order_Result* o = std::get_if<Order_Result>(&message.value())) {
            if (o->fill_status == Fill_Status::rejected) {
                rejected_orders++;
                continue;
            }

            if (!order_info.contains(o->order_id)) {
                // New Order/ Order Result

                Order_Record& rec = order_info[o->order_id];
                rec.original_qty = o->original_qty;
                rec.order_result_arrived = true;
            
            } else if (order_info[o->order_id].order_result_arrived == true) {
                // Order result already received (error)
                error_cnt++;
            } else { 
                // Order Result came after Fill Event
                Order_Record& rec = order_info[o->order_id];
                rec.original_qty = o->original_qty;
                rec.order_result_arrived = true;
                
                if (rec.qty_filled > rec.original_qty) error_cnt++;
                else if (rec.qty_filled == rec.original_qty) order_info.erase(o->order_id);
                
            }

            uint64_t curr_timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now().time_since_epoch()).count();

            order_latencies.push_back(curr_timestamp - o->timestamp);

            order_cnt++;
        } 
        
        // Cancel_Request
        else if (Cancel_Result* c = std::get_if<Cancel_Result>(&message.value())) {
            if (c->succeeded == false) {
                failed_cancels++;
            }
            else {
                order_info.erase(c->order_id);
                successful_cancels++;
            }

            uint64_t curr_timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now().time_since_epoch()).count();

            cancel_latencies.push_back(curr_timestamp - c->timestamp);
        } 

        // Fill Event
        else if (Fill_Event* f = std::get_if<Fill_Event>(&message.value())) {
            Order_Record& buy_rec = order_info[f->buy_id];
            Order_Record& sell_rec = order_info[f->sell_id];

            buy_rec.qty_filled += f->fill_qty;
            sell_rec.qty_filled += f->fill_qty;

            if (buy_rec.order_result_arrived && buy_rec.qty_filled + f->remaining_buy_qty != buy_rec.original_qty) error_cnt++;
            
            if (sell_rec.order_result_arrived && sell_rec.qty_filled + f->remaining_sell_qty != sell_rec.original_qty) error_cnt++;
        
            if (buy_rec.order_result_arrived && f->remaining_buy_qty == 0) order_info.erase(f->buy_id);
            
            if (sell_rec.order_result_arrived && f->remaining_sell_qty == 0) order_info.erase(f->sell_id);

            fill_cnt++;
        }

        // End
        else if (End* e = std::get_if<End>(&message.value())) {
            for (auto& [order_id, rec] : order_info) {
                if (!rec.order_result_arrived) error_cnt++;
            }

            break;
        }
    } 
}