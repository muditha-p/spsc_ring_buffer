#include "generator.h"
#include "order_book.h"
#include "matching_engine.h"
#include "consumer.h"
#include "lf_ring_buffer.h"
#include "types.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

const int seed = 42;
const int midpoint = 1000;
const int spread = 100;
const uint64_t messages_generated = 1'000'000;
const int runs = 5;

const int rate_queue_exponent = 8;
const std::vector<int> intervals_ns = {1000, 500, 250, 0};
const std::vector<int> queue_exponents = {4, 8, 10, 14};

const std::vector<double> percentiles = {0.5, 0.9, 0.99, 0.999, 1.0};
const std::vector<std::string> percentile_labels = {"p50", "p90", "p99", "p99.9", "max"};

struct Run_Result {
    double ns_per_msg{0};
    double msgs_per_sec{0};
    std::vector<double> order_latencies_us;
    std::vector<double> cancel_latencies_us;
};

static double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

static std::vector<double> get_percentiles_us(std::vector<uint64_t> latencies) {
    std::vector<double> result;

    if (latencies.empty()) return result;

    std::sort(latencies.begin(), latencies.end());

    for (double p : percentiles) {
        size_t index = static_cast<size_t>(p * (latencies.size() - 1));
        result.push_back(latencies[index] / 1000.0);
    }

    return result;
}

static Run_Result run_once(int queue_exponent, int interval_ns, bool print_stats) {
    lf_spsc_ring_buffer<Inbound_Message> inbound_queue(queue_exponent);
    lf_spsc_ring_buffer<Outbound_Message> outbound_queue(queue_exponent);

    std::atomic<bool> start{false};

    Generator generator(seed, midpoint, spread, messages_generated, interval_ns);
    Matching_Engine matching_engine;
    Consumer consumer(messages_generated);

    std::thread generate_orders([&] {
        while (!start.load(std::memory_order_relaxed)) {}
        generator.run_engine(inbound_queue);
    });

    std::thread match_orders([&] {
        while (!start.load(std::memory_order_relaxed)) {}
        matching_engine.run(inbound_queue, outbound_queue);
    });

    std::thread consume_orders([&] {
        while (!start.load(std::memory_order_relaxed)) {}
        consumer.run(outbound_queue);
    });

    auto t1 = std::chrono::steady_clock::now();
    start.store(true, std::memory_order_relaxed);

    generate_orders.join();
    match_orders.join();
    consume_orders.join();

    auto t2 = std::chrono::steady_clock::now();
    const std::chrono::duration<double> diff = t2 - t1;

    if (print_stats) consumer.get_stats();

    double messages_sent = static_cast<double>(generator.get_messages_sent());

    Run_Result result;
    result.ns_per_msg = diff.count() * 1e9 / messages_sent;
    result.msgs_per_sec = messages_sent / diff.count();
    result.order_latencies_us = get_percentiles_us(consumer.get_order_latencies());
    result.cancel_latencies_us = get_percentiles_us(consumer.get_cancel_latencies());

    return result;
}

static void print_latencies(const std::string& name, const std::vector<Run_Result>& results, bool orders) {
    std::cout << name << " Latencies (us):\n";

    for (size_t i = 0; i < percentiles.size(); i++) {
        std::vector<double> values;

        for (const Run_Result& r : results) {
            const std::vector<double>& latencies = orders ? r.order_latencies_us : r.cancel_latencies_us;
            if (!latencies.empty()) values.push_back(latencies[i]);
        }

        if (values.empty()) std::cout << percentile_labels[i] << ": n/a\n";
        else std::cout << percentile_labels[i] << ": " << median(values) << "\n";
    }
}

static void run_config(int queue_exponent, int interval_ns) {
    std::vector<Run_Result> results;

    for (int i = 0; i < runs; i++) {
        results.push_back(run_once(queue_exponent, interval_ns, i == 0));
    }

    std::vector<double> ns_per_msg, msgs_per_sec;

    for (const Run_Result& r : results) {
        ns_per_msg.push_back(r.ns_per_msg);
        msgs_per_sec.push_back(r.msgs_per_sec);
    }

    std::cout << "Throughput: " << median(msgs_per_sec) << " msgs/sec = " << median(ns_per_msg) << " ns/msg.\n";
    print_latencies("Order", results, true);
    print_latencies("Cancel", results, false);
    std::cout << "\n";
}

int main() {
    std::cout << std::fixed << std::setprecision(2);

    std::cout << "Latency vs send rate (queue size " << (1 << rate_queue_exponent) << ")\n\n";

    for (int interval : intervals_ns) {
        if (interval > 0) std::cout << "Interval: " << interval << " ns\n";
        else std::cout << "Interval: none\n";

        run_config(rate_queue_exponent, interval);
    }

    std::cout << "Latency vs queue size (no interval)\n\n";

    for (int q : queue_exponents) {
        std::cout << "Queue Size: " << (1 << q) << "\n";
        run_config(q, 0);
    }

    return 0;
}