#include "generator.h"
#include "order_book.h"
#include "matching_engine.h"
#include "consumer.h"
#include "lf_ring_buffer.h"
#include "types.h"
#include <iostream>
#include <thread>
#include <functional>

int main() {
    lf_spsc_ring_buffer<Inbound_Message> inbound_queue(10);

    lf_spsc_ring_buffer<Outbound_Message> outbound_queue(10);

    Generator generator(42, 1000, 100, 1'000'000);
    Matching_Engine matching_engine;
    Consumer consumer;

    std::thread generate_orders(&Generator::run_engine, &generator, std::ref(inbound_queue));

    std::thread match_orders(&Matching_Engine::run, &matching_engine, std::ref(inbound_queue), std::ref(outbound_queue));

    std::thread consume_orders(&Consumer::run, &consumer, std::ref(outbound_queue));

    generate_orders.join();
    match_orders.join();
    consume_orders.join();

    consumer.get_stats();

    return 0;
}