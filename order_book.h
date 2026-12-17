#pragma once

#include <map>
#include <unordered_map>
#include <deque>
#include <cstdint>
#include <utility>
#include <functional>
#include <optional>
#include "types.h"

class Order_Book {
    std::unordered_map<uint64_t, Order> order_map;
    
    std::map<int, Level, std::greater<>> bid_map; 
    //a comparator comp(a, b) returns true if a should come before b.

    std::map<int, Level> ask_map;

    void erase_level(Side side, int price);
    
public:

    std::optional<int> best_bid() const;

    std::optional<int> best_ask() const;

    bool add(const Order& order);

    bool cancel(uint64_t order_id);

    int level_qty(int price, Side side) const;

    Fill_Status process_order(Order order, std::vector<Fill_Event>& fills);
};
