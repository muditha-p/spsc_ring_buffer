# Lock-free SPSC Matching Engine

A C++20 matching engine pipeline connected by lock-free single-producer single-consumer ring buffers.

```
Generator ──► [queue] ──► Matching Engine ──► [queue] ──► Consumer
```

- **Generator** sends limit orders and cancels from a fixed seed, optionally at a set rate.
- **Matching Engine** runs a price-time priority order book and reports fills, order results and cancel results.
- **Consumer** checks every result (no overfills, quantities add up, one result per order).

## Results

Median of 20 runs, 1M messages per run.

| | |
|---|---|
| Order latency p50 (1M msgs/sec) | 350 ns |
| Cancel latency p50 (1M msgs/sec) | 230 ns |
| Peak throughput | ~6.1M msgs/sec |
| Validation errors | 0 |

![Latency vs send rate](results/latency_vs_rate.png)

The median stays around 350 ns until the engine is saturated. Past that point the queues fill up and orders spend their time waiting.

![Latency vs queue size](results/latency_vs_queue.png)

When saturated, latency grows with queue size and matches slots × time per message (Little's Law).

Tail latencies (p99 and above) varied a lot between runs. The benchmarks ran under WSL2, where occasional host pauses of a few milliseconds dominate the tails.

## Build and run

```bash
g++ -std=c++20 -O3 -march=native -pthread main.cpp generator.cpp matching_engine.cpp consumer.cpp order_book.cpp -o main
taskset -c 2,4,6 ./main
python3 plot_results.py
```

## Design

- Ring buffer with power-of-two capacity, acquire/release ordering, and head/tail on separate cache lines.
- Order book uses `std::map` price levels holding FIFO `std::deque`s, with lazy cancellation.
- Messages are `std::variant`s, and every push retries so nothing is dropped.
