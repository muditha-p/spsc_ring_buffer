#pragma once

#include <map>
#include <unordered_map>
#include <deque>
#include <cstdint>
#include <utility>
#include <functional>
#include <optional>

enum struct Side {
    buy,
    sell
};

enum struct Book_Status {
    cancelled,
    valid,
};

enum struct Fill_Status {
    rejected,
    not_filled,
    partly_filled,
    completely_filled
};

struct Fill_Event {
    uint64_t buy_id{0}, sell_id{0};
    int fill_price{0}, fill_qty{0};
    int remaining_buy_qty{0}, remaining_sell_qty{0};
    Side aggressor{Side::buy};
};

struct Order {
    uint64_t ID{0};
    
    int price{0}, qty{0};
    Side side{Side::buy};
    Book_Status status{Book_Status::valid};
    
};

struct Level {
    int live_qty{0};
    std::deque<Order*> order_queue;
};

class OrderBook {
    std::unordered_map<uint64_t, Order> order_map;
    
    std::map<int, Level, std::greater<>> bid_map; 
    //a comparator comp(a, b) returns true if a should come before b.

    std::map<int, Level> ask_map;

    void erase_level(Side side, int price);
    
public:

    std::optional<int> best_bid();

    std::optional<int> best_ask();

    bool add(const Order& order);

    bool cancel(uint64_t order_id);

    int level_qty(int price, Side side);

    Fill_Status process_order(Order order, std::vector<Fill_Event>& fills);
};
