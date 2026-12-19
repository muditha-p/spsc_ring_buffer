#include "matching_engine.h"

static void continual_push(lf_spsc_ring_buffer<Outbound_Message>&r, const Outbound_Message& v) {
    while (!r.push(v)) {}
}

const Order_Book& Matching_Engine::book() const { return order_book; }

void Matching_Engine::run(lf_spsc_ring_buffer<Inbound_Message>& inbound_queue, lf_spsc_ring_buffer<Outbound_Message>& outbound_queue) {
    // Pop off inbound queue.


    // Figure out what kind of inbound message it is. Push onto outbound queue.

    while (true) {
        std::optional<Inbound_Message> message = inbound_queue.pop();

        if (!message.has_value()) continue;

        // Order
        if (Order* o = std::get_if<Order>(&message.value())) {
            fill_events.clear();

            Fill_Status order_status = order_book.process_order(*o, fill_events);

            for (const Fill_Event& e : fill_events) {
                continual_push(outbound_queue, e);
            }

            continual_push(outbound_queue, Order_Result{o->ID,  o->qty, order_status, o->timestamp});
        } 
        // Cancel_Request
        else if (Cancel_Request* c = std::get_if<Cancel_Request>(&message.value())) {
            bool cancel_succeeded = order_book.cancel(c->order_id);

            continual_push(outbound_queue, Cancel_Result{c->order_id, cancel_succeeded, c->timestamp});
        } 
        // End
        else if (End* e = std::get_if<End>(&message.value())) {
            continual_push(outbound_queue, End{});
            break;
        }
    }

    
}