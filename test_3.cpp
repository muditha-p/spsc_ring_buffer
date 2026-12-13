// test_3.cpp
// Tests the matching engine running on its own thread, fed and drained
// through two lf_spsc_ring_buffer queues.
//
// Test 1: a short hand-written scenario with every expected outbound message
//         written out explicitly.
// Test 2: a large deterministic stream pushed through deliberately tiny queues
//         (so they are constantly full/empty), compared message-by-message
//         against the same stream run through a single-threaded Order_Book.

#include "matching_engine.h"

#include <cstdint>
#include <iostream>
#include <thread>
#include <variant>
#include <vector>

static int failures = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            std::cerr << "FAIL  " << __func__ << " (line " << __LINE__     \
                      << "): " #cond "\n";                                 \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

// -------------------------------------------------------------------
// Helpers
// -------------------------------------------------------------------

// Field-by-field comparison of two outbound messages.
static bool same(const Outbound_Message& a, const Outbound_Message& b) {
    if (a.index() != b.index()) return false;

    if (auto* x = std::get_if<Fill_Event>(&a)) {
        auto* y = std::get_if<Fill_Event>(&b);
        return x->buy_id == y->buy_id && x->sell_id == y->sell_id &&
               x->fill_price == y->fill_price && x->fill_qty == y->fill_qty &&
               x->remaining_buy_qty == y->remaining_buy_qty &&
               x->remaining_sell_qty == y->remaining_sell_qty &&
               x->aggressor == y->aggressor;
    }
    if (auto* x = std::get_if<Order_Result>(&a)) {
        auto* y = std::get_if<Order_Result>(&b);
        return x->order_id == y->order_id && x->fill_status == y->fill_status;
    }
    if (auto* x = std::get_if<Cancel_Result>(&a)) {
        auto* y = std::get_if<Cancel_Result>(&b);
        return x->order_id == y->order_id && x->succeeded == y->succeeded;
    }
    return true;   // both End
}

static const char* type_name(const Outbound_Message& m) {
    if (std::holds_alternative<Fill_Event>(m))    return "Fill_Event";
    if (std::holds_alternative<Order_Result>(m))  return "Order_Result";
    if (std::holds_alternative<Cancel_Result>(m)) return "Cancel_Result";
    return "End";
}

// Compares two message sequences and reports the first difference.
static bool same_sequence(const std::vector<Outbound_Message>& got,
                          const std::vector<Outbound_Message>& want,
                          const char* test) {
    if (got.size() != want.size()) {
        std::cerr << "      " << test << ": got " << got.size()
                  << " outbound messages, expected " << want.size() << "\n";
    }
    std::size_t n = std::min(got.size(), want.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (!same(got[i], want[i])) {
            std::cerr << "      " << test << ": first mismatch at message " << i
                      << " (got " << type_name(got[i]) << ", expected "
                      << type_name(want[i]) << ")\n";
            return false;
        }
    }
    return got.size() == want.size();
}

// Runs the full three-thread pipeline over `inputs` and returns every
// outbound message the consumer received, in order (including the final End).
// `inputs` must end with End{}.
static std::vector<Outbound_Message> run_pipeline(const std::vector<Inbound_Message>& inputs,
                                                  int queue_exponent) {
    lf_spsc_ring_buffer<Inbound_Message>  inbound(queue_exponent);
    lf_spsc_ring_buffer<Outbound_Message> outbound(queue_exponent);
    Matching_Engine engine;
    std::vector<Outbound_Message> received;
    received.reserve(inputs.size() * 3);

    std::thread producer([&] {
        for (const Inbound_Message& m : inputs) {
            while (!inbound.push(m)) {}
        }
    });

    std::thread engine_thread([&] { engine.run(inbound, outbound); });

    std::thread consumer([&] {
        while (true) {
            auto m = outbound.pop();
            if (!m.has_value()) continue;
            received.push_back(*m);
            if (std::holds_alternative<End>(*m)) break;
        }
    });

    producer.join();
    engine_thread.join();
    consumer.join();
    return received;
}

// Single-threaded reference: what the engine *should* emit for `inputs`,
// produced by driving an Order_Book directly with no threads or queues.
static std::vector<Outbound_Message> expected_output(const std::vector<Inbound_Message>& inputs) {
    Order_Book book;
    std::vector<Fill_Event> fills;
    std::vector<Outbound_Message> out;

    for (const Inbound_Message& m : inputs) {
        if (auto* o = std::get_if<Order>(&m)) {
            fills.clear();
            Fill_Status st = book.process_order(*o, fills);
            for (const Fill_Event& f : fills) out.push_back(f);
            out.push_back(Order_Result{o->ID, st});
        } else if (auto* c = std::get_if<Cancel_Request>(&m)) {
            bool ok = book.cancel(c->order_id);
            out.push_back(Cancel_Result{c->order_id, ok});
        } else {
            out.push_back(End{});
        }
    }
    return out;
}

// -------------------------------------------------------------------
// Test 1: hand-written scenario with explicit expected output
// -------------------------------------------------------------------
void test_scripted_scenario() {
    std::vector<Inbound_Message> in = {
        Order{1, 103, 20, Side::sell},     // rests
        Order{2, 104, 40, Side::sell},     // rests
        Order{3, 105, 50, Side::buy},      // sweeps both asks
        Cancel_Request{2},                 // 10 left on order 2 -> succeeds
        Cancel_Request{2},                 // already gone -> fails
        Order{4, 0, 10, Side::buy},        // invalid price -> rejected
        End{},
    };

    std::vector<Outbound_Message> want = {
        Order_Result{1, Fill_Status::not_filled},
        Order_Result{2, Fill_Status::not_filled},
        Fill_Event{3, 1, 103, 20, 30, 0, Side::buy},
        Fill_Event{3, 2, 104, 30, 0, 10, Side::buy},
        Order_Result{3, Fill_Status::completely_filled},
        Cancel_Result{2, true},
        Cancel_Result{2, false},
        Order_Result{4, Fill_Status::rejected},
        End{},
    };

    // Run with a roomy queue and with a tiny one (forces back-pressure).
    CHECK(same_sequence(run_pipeline(in, 6), want, "scripted, 64-slot queues"));
    CHECK(same_sequence(run_pipeline(in, 1), want, "scripted, 2-slot queues"));
}

// -------------------------------------------------------------------
// Test 2: large stream, tiny queues, compared against the reference
// -------------------------------------------------------------------

// Deterministic mix of orders and cancels. Prices hover around 1000 on both
// sides so a good share of orders cross and trade, and others rest.
static std::vector<Inbound_Message> make_stream(int count) {
    std::vector<Inbound_Message> in;
    in.reserve(count + 1);

    for (int i = 1; i <= count; ++i) {
        if (i % 5 == 0 && i > 3) {
            in.push_back(Cancel_Request{static_cast<uint64_t>(i - 3)});
        } else {
            Side side  = (i % 2 == 0) ? Side::buy : Side::sell;
            int  price = 1000 + ((i * 37) % 21) - 10;   // 990..1010
            int  qty   = 1 + ((i * 13) % 50);           // 1..50
            in.push_back(Order{static_cast<uint64_t>(i), price, qty, side});
        }
    }
    in.push_back(End{});
    return in;
}

void test_stream_matches_reference() {
    const int count = 200'000;
    std::vector<Inbound_Message> in = make_stream(count);
    std::vector<Outbound_Message> want = expected_output(in);

    // Sanity check that the stream actually exercises matching.
    std::size_t fill_count = 0;
    for (const auto& m : want)
        if (std::holds_alternative<Fill_Event>(m)) ++fill_count;
    CHECK(fill_count > 0);

    // 4-slot queues: producer, engine and consumer are constantly waiting on
    // each other, which is where lost or reordered messages would show up.
    std::vector<Outbound_Message> got = run_pipeline(in, 2);
    CHECK(same_sequence(got, want, "stream, 4-slot queues"));

    // Every input produces exactly one result message (End included).
    std::size_t results = 0;
    for (const auto& m : got)
        if (!std::holds_alternative<Fill_Event>(m)) ++results;
    CHECK(results == in.size());

    CHECK(!got.empty() && std::holds_alternative<End>(got.back()));

    std::cout << "      stream: " << in.size() << " inbound, " << got.size()
              << " outbound, " << fill_count << " fills\n";
}

int main() {
    test_scripted_scenario();
    test_stream_matches_reference();

    if (failures == 0) {
        std::cout << "All tests passed.\n";
        return 0;
    }
    std::cout << failures << " check(s) failed.\n";
    return 1;
}