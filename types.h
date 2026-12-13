#pragma once
#include <variant>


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

struct End {};

struct Cancel_Request {
    uint64_t order_id{0};
};

struct Cancel_Result {
    uint64_t order_id{0};
    bool succeeded{false};
};

struct Order_Result {
    uint64_t order_id{0};
    Fill_Status fill_status{Fill_Status::not_filled};
};

//Inbound Message
using Inbound_Message = std::variant<Order, Cancel_Request, End>; 

// Outbound Message
using Outbound_Message = std::variant<Order_Result, Cancel_Result, End, Fill_Event>;