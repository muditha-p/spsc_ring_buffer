#include "order_book.h"
#include "lf_ring_buffer.h"


class Matching_Engine {
    Order_Book order_book;
    std::vector<Fill_Event> fill_events;

public:
    const Order_Book& book() const;

    void run(lf_spsc_ring_buffer<Inbound_Message>& inbound_queue, lf_spsc_ring_buffer<Outbound_Message>& outbound_queue);
    
};