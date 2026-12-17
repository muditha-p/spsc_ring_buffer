#include <map>

#include "order_book.h"
#include <algorithm>

void Order_Book::erase_level(Side side, int price) {
    Level* lvl;

    if (side == Side::buy) {
        lvl = &bid_map[price];
    } else {
        lvl = &ask_map[price];
    }

    while (!(lvl->order_queue.empty())) {
        Order* order = lvl->order_queue.front();
        order_map.erase(order->ID);
        lvl->order_queue.pop_front();
    }
    
    if (side == Side::buy) bid_map.erase(price);
    else ask_map.erase(price);
}

std::optional<int> Order_Book::best_bid() const {
    if (bid_map.empty()) return std::nullopt;
    return bid_map.begin()->first;
}

std::optional<int> Order_Book::best_ask() const {
    if (ask_map.empty()) return std::nullopt;
    return ask_map.begin()->first;
}

bool Order_Book::add(const Order& order) {
    // Navigate to deque at this price, and push_back.
    if (order_map.contains(order.ID) || order.qty <= 0 || order.price <= 0) return false;

    Level* lvl;

    if (order.side == Side::buy) lvl = &bid_map[order.price];
    else lvl = &ask_map[order.price];

    order_map[order.ID] = order;

    lvl->order_queue.push_back(&order_map[order.ID]);
    lvl->live_qty += order.qty;

    return true;
}

bool Order_Book::cancel(uint64_t order_id) {
    if (!order_map.contains(order_id)) return false;

    Order& order = order_map[order_id];

    if (order.status == Book_Status::cancelled) return false;

    Level* lvl;

    if (order.side == Side::buy) {
        if (!bid_map.contains(order.price)) return false;
        lvl = &bid_map[order.price];
    } else {
        if (!ask_map.contains(order.price)) return false;
        lvl = &ask_map[order.price];
    }
    
    order.status = Book_Status::cancelled;
    lvl->live_qty -= order.qty;

    if (lvl->live_qty == 0) {
        erase_level(order.side, order.price);
    }

    return true;
}

int Order_Book::level_qty(int price, Side side) const {
    int lvl_qty;

    if (side == Side::buy) {
        auto it = bid_map.find(price);
        
        if (it != bid_map.end()) lvl_qty = it->second.live_qty;
        else  lvl_qty = 0;
    } else {
        auto it = ask_map.find(price);
        
        if (it != ask_map.end()) lvl_qty = it->second.live_qty;
        else  lvl_qty = 0;
    }

    return lvl_qty;
}

Fill_Status Order_Book::process_order(Order order, std::vector<Fill_Event>& fills) {
    // Check if it is valid (qty > 0 and price > 0)
    int original_qty = order.qty;

    if (order.qty <= 0 || order.price <= 0 || order_map.contains(order.ID)) {
        return Fill_Status::rejected;
    }
    
    if (order.side == Side::buy) {

        while (order.qty > 0 && best_ask().has_value() && order.price >= best_ask().value()) { 
            int ask_price = best_ask().value();
            
            Level& best_ask_order_level = ask_map[ask_price];
            std::deque<Order*>& best_ask_order_queue = best_ask_order_level.order_queue;
            Order& best_ask_order = *(best_ask_order_queue.front()); 

            if (best_ask_order.status == Book_Status::cancelled) {
                best_ask_order_queue.pop_front();
                order_map.erase(best_ask_order.ID);
                continue;
            } 

            int fill_qty = std::min(best_ask_order.qty, order.qty);

            order.qty -= fill_qty;
            best_ask_order.qty -= fill_qty;

            best_ask_order_level.live_qty -= fill_qty;

            Fill_Event event{order.ID, best_ask_order.ID, ask_price, fill_qty, order.qty, best_ask_order.qty};

            if (best_ask_order.qty <= 0) {
                best_ask_order_queue.pop_front();

                if (best_ask_order_level.live_qty == 0 || best_ask_order_queue.empty()) erase_level(Side::sell, ask_price);

                order_map.erase(best_ask_order.ID);
            }

            fills.push_back(event);
        }

    } else {

        while (order.qty > 0 && best_bid().has_value() && order.price <= best_bid().value()) { 
            int bid_price = best_bid().value();
            
            Level& best_bid_order_level = bid_map[bid_price];
            std::deque<Order*>& best_bid_order_queue = best_bid_order_level.order_queue;
            Order& best_bid_order = *(best_bid_order_queue.front()); 

            if (best_bid_order.status == Book_Status::cancelled) {
                best_bid_order_queue.pop_front();
                order_map.erase(best_bid_order.ID);
                continue;
            } 

            int fill_qty = std::min(best_bid_order.qty, order.qty);

            order.qty -= fill_qty;
            best_bid_order.qty -= fill_qty;

            best_bid_order_level.live_qty -= fill_qty;

            Fill_Event event{best_bid_order.ID, order.ID, bid_price, fill_qty, best_bid_order.qty, order.qty, Side::sell};

            if (best_bid_order.qty <= 0) {
                best_bid_order_queue.pop_front();

                if (best_bid_order_level.live_qty == 0 || best_bid_order_queue.empty()) erase_level(Side::buy, bid_price);

                order_map.erase(best_bid_order.ID);
            }

            fills.push_back(event);
        }


    }

    if (order.qty > 0) add(order);

    if (order.qty == original_qty) return Fill_Status::not_filled;
    else if (order.qty > 0) return Fill_Status::partly_filled;
    return Fill_Status::completely_filled;
}


