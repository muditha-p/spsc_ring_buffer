#include "order_book.h"

#include <iostream>
#include <optional>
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

// Clears the fills vector, then submits the order. Mirrors how the engine
// thread will reuse one vector across many orders.
static Fill_Status submit(Order_Book& b, const Order& o, std::vector<Fill_Event>& fills) {
    fills.clear();
    return b.process_order(o, fills);
}

// ===================================================================
// Stage 3: resting orders, cancels, best prices
// ===================================================================

// 1. Best bid is the highest buy price, best ask is the lowest sell price.
void test_best_prices() {
    Order_Book b;
    CHECK(b.add(Order{1, 100, 10, Side::buy}));
    CHECK(b.add(Order{2, 101, 10, Side::buy}));
    CHECK(b.add(Order{3, 99, 10, Side::buy}));
    CHECK(b.add(Order{4, 103, 10, Side::sell}));
    CHECK(b.add(Order{5, 105, 10, Side::sell}));

    CHECK(b.best_bid() == 101);
    CHECK(b.best_ask() == 103);
}

// 2. Cancelling an order in the middle of a level reduces that level's live qty
//    and leaves the best price unchanged.
void test_cancel_middle_of_level() {
    Order_Book b;
    b.add(Order{1, 100, 10, Side::buy});
    b.add(Order{2, 100, 20, Side::buy});
    b.add(Order{3, 100, 30, Side::buy});
    CHECK(b.level_qty(100, Side::buy) == 60);

    CHECK(b.cancel(2));
    CHECK(b.level_qty(100, Side::buy) == 40);
    CHECK(b.best_bid() == 100);
}

// 3. Cancelling every order at the best level moves the best price to the next level.
void test_cancel_whole_best_level() {
    Order_Book b;
    b.add(Order{1, 101, 10, Side::buy});
    b.add(Order{2, 101, 20, Side::buy});
    b.add(Order{3, 100, 30, Side::buy});

    CHECK(b.cancel(1));
    CHECK(b.best_bid() == 101);   // order 2 still live at 101
    CHECK(b.cancel(2));
    CHECK(b.best_bid() == 100);
    CHECK(b.level_qty(101, Side::buy) == 0);

    // same thing on the ask side
    b.add(Order{4, 105, 10, Side::sell});
    b.add(Order{5, 106, 10, Side::sell});
    CHECK(b.cancel(4));
    CHECK(b.best_ask() == 106);
}

// 4. Cancelling an unknown ID or cancelling twice must fail.
void test_invalid_cancels() {
    Order_Book b;
    CHECK(!b.cancel(999));

    // order alone in its level: the first cancel erases the level
    b.add(Order{1, 100, 10, Side::buy});
    CHECK(b.cancel(1));
    CHECK(!b.cancel(1));

    // order in a level that stays alive: hits the "already cancelled" check
    b.add(Order{2, 100, 10, Side::buy});
    b.add(Order{3, 100, 10, Side::buy});
    CHECK(b.cancel(2));
    CHECK(!b.cancel(2));
    CHECK(b.level_qty(100, Side::buy) == 10);
}

// 5. Duplicate IDs and non-positive quantities are rejected.
void test_invalid_adds() {
    Order_Book b;
    CHECK(b.add(Order{1, 100, 10, Side::buy}));
    CHECK(!b.add(Order{1, 101, 10, Side::sell}));   // duplicate ID
    CHECK(!b.add(Order{2, 100, 0, Side::buy}));     // zero qty
    CHECK(!b.add(Order{3, 100, -5, Side::buy}));    // negative qty

    // rejected orders must not change the book
    CHECK(b.level_qty(100, Side::buy) == 10);
    CHECK(b.best_ask() == std::nullopt);
}

// 6. An empty side reports no best price.
void test_empty_side() {
    Order_Book b;
    CHECK(b.best_bid() == std::nullopt);
    CHECK(b.best_ask() == std::nullopt);

    b.add(Order{1, 100, 10, Side::buy});
    b.add(Order{2, 102, 10, Side::sell});
    b.cancel(1);
    b.cancel(2);
    CHECK(b.best_bid() == std::nullopt);
    CHECK(b.best_ask() == std::nullopt);
}

// 7. A price level that was erased can be used again cleanly.
void test_reuse_erased_level() {
    Order_Book b;
    b.add(Order{1, 100, 10, Side::buy});
    b.cancel(1);   // level 100 erased

    CHECK(b.add(Order{2, 100, 25, Side::buy}));
    CHECK(b.level_qty(100, Side::buy) == 25);
    CHECK(b.best_bid() == 100);
}

// ===================================================================
// Stage 4: matching
// ===================================================================

// 8. An order that doesn't cross rests in the book with no fills.
void test_match_no_cross() {
    std::vector<Fill_Event> fills;

    // buy below the best ask
    {
        Order_Book b;
        b.add(Order{1, 103, 10, Side::sell});
        CHECK(submit(b, Order{2, 101, 5, Side::buy}, fills) == Fill_Status::not_filled);
        CHECK(fills.empty());
        CHECK(b.best_bid() == 101);
        CHECK(b.best_ask() == 103);
        CHECK(b.level_qty(101, Side::buy) == 5);
    }
    // sell above the best bid
    {
        Order_Book b;
        b.add(Order{1, 100, 10, Side::buy});
        CHECK(submit(b, Order{2, 102, 5, Side::sell}, fills) == Fill_Status::not_filled);
        CHECK(fills.empty());
        CHECK(b.best_ask() == 102);
        CHECK(b.best_bid() == 100);
        CHECK(b.level_qty(102, Side::sell) == 5);
    }
}

// 9. Incoming and resting quantities are equal: both are fully filled.
void test_match_exact_fill() {
    std::vector<Fill_Event> fills;

    // buy hits an ask
    {
        Order_Book b;
        b.add(Order{1, 103, 10, Side::sell});
        CHECK(submit(b, Order{2, 103, 10, Side::buy}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) {
            const Fill_Event& f = fills[0];
            CHECK(f.buy_id == 2);
            CHECK(f.sell_id == 1);
            CHECK(f.fill_price == 103);
            CHECK(f.fill_qty == 10);
            CHECK(f.remaining_buy_qty == 0);
            CHECK(f.remaining_sell_qty == 0);
            CHECK(f.aggressor == Side::buy);
        }
        CHECK(b.best_ask() == std::nullopt);
        CHECK(b.best_bid() == std::nullopt);
        CHECK(!b.cancel(1));   // resting order is gone
    }
    // sell hits a bid
    {
        Order_Book b;
        b.add(Order{1, 100, 10, Side::buy});
        CHECK(submit(b, Order{2, 100, 10, Side::sell}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) {
            const Fill_Event& f = fills[0];
            CHECK(f.buy_id == 1);
            CHECK(f.sell_id == 2);
            CHECK(f.fill_price == 100);
            CHECK(f.fill_qty == 10);
            CHECK(f.remaining_buy_qty == 0);
            CHECK(f.remaining_sell_qty == 0);
            CHECK(f.aggressor == Side::sell);
        }
        CHECK(b.best_ask() == std::nullopt);
        CHECK(b.best_bid() == std::nullopt);
        CHECK(!b.cancel(1));
    }
}

// 10. Incoming order is larger: it takes the resting order and the rest rests.
void test_match_incoming_partial() {
    std::vector<Fill_Event> fills;

    // buy 50 vs ask 20
    {
        Order_Book b;
        b.add(Order{1, 103, 20, Side::sell});
        CHECK(submit(b, Order{2, 105, 50, Side::buy}, fills) == Fill_Status::partly_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) {
            const Fill_Event& f = fills[0];
            CHECK(f.fill_qty == 20);
            CHECK(f.fill_price == 103);
            CHECK(f.remaining_buy_qty == 30);
            CHECK(f.remaining_sell_qty == 0);
        }
        CHECK(b.best_ask() == std::nullopt);
        CHECK(b.best_bid() == 105);
        CHECK(b.level_qty(105, Side::buy) == 30);
    }
    // sell 50 vs bid 20
    {
        Order_Book b;
        b.add(Order{1, 100, 20, Side::buy});
        CHECK(submit(b, Order{2, 98, 50, Side::sell}, fills) == Fill_Status::partly_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) {
            const Fill_Event& f = fills[0];
            CHECK(f.fill_qty == 20);
            CHECK(f.fill_price == 100);
            CHECK(f.remaining_buy_qty == 0);
            CHECK(f.remaining_sell_qty == 30);
        }
        CHECK(b.best_bid() == std::nullopt);
        CHECK(b.best_ask() == 98);
        CHECK(b.level_qty(98, Side::sell) == 30);
    }
}

// 11. Resting order is larger: it stays in the book with a reduced quantity.
void test_match_resting_partial() {
    std::vector<Fill_Event> fills;

    // buy 10 vs ask 40
    {
        Order_Book b;
        b.add(Order{1, 103, 40, Side::sell});
        CHECK(submit(b, Order{2, 103, 10, Side::buy}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) {
            CHECK(fills[0].fill_qty == 10);
            CHECK(fills[0].remaining_buy_qty == 0);
            CHECK(fills[0].remaining_sell_qty == 30);
        }
        CHECK(b.best_ask() == 103);
        CHECK(b.level_qty(103, Side::sell) == 30);
        CHECK(b.best_bid() == std::nullopt);

        // cancelling the partly filled order must remove exactly its remaining 30
        CHECK(b.cancel(1));
        CHECK(b.best_ask() == std::nullopt);
    }
    // sell 10 vs bid 40
    {
        Order_Book b;
        b.add(Order{1, 100, 40, Side::buy});
        CHECK(submit(b, Order{2, 100, 10, Side::sell}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) {
            CHECK(fills[0].fill_qty == 10);
            CHECK(fills[0].remaining_buy_qty == 30);
            CHECK(fills[0].remaining_sell_qty == 0);
        }
        CHECK(b.best_bid() == 100);
        CHECK(b.level_qty(100, Side::buy) == 30);
        CHECK(b.best_ask() == std::nullopt);

        CHECK(b.cancel(1));
        CHECK(b.best_bid() == std::nullopt);
    }
}

// 12. One incoming order sweeps across several price levels.
void test_match_sweep_levels() {
    std::vector<Fill_Event> fills;

    // buy 50 @105 vs asks 20 @103 and 40 @104
    {
        Order_Book b;
        b.add(Order{1, 103, 20, Side::sell});
        b.add(Order{2, 104, 40, Side::sell});
        CHECK(submit(b, Order{3, 105, 50, Side::buy}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 2);
        if (fills.size() == 2) {
            CHECK(fills[0].sell_id == 1);
            CHECK(fills[0].fill_price == 103);
            CHECK(fills[0].fill_qty == 20);
            CHECK(fills[0].remaining_buy_qty == 30);
            CHECK(fills[0].remaining_sell_qty == 0);

            CHECK(fills[1].sell_id == 2);
            CHECK(fills[1].fill_price == 104);
            CHECK(fills[1].fill_qty == 30);
            CHECK(fills[1].remaining_buy_qty == 0);
            CHECK(fills[1].remaining_sell_qty == 10);
        }
        CHECK(b.best_ask() == 104);
        CHECK(b.level_qty(104, Side::sell) == 10);
        CHECK(b.level_qty(103, Side::sell) == 0);
        CHECK(b.best_bid() == std::nullopt);
    }
    // sell 50 @98 vs bids 20 @100 and 40 @99
    {
        Order_Book b;
        b.add(Order{1, 100, 20, Side::buy});
        b.add(Order{2, 99, 40, Side::buy});
        CHECK(submit(b, Order{3, 98, 50, Side::sell}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 2);
        if (fills.size() == 2) {
            CHECK(fills[0].buy_id == 1);
            CHECK(fills[0].fill_price == 100);
            CHECK(fills[0].fill_qty == 20);
            CHECK(fills[0].remaining_sell_qty == 30);
            CHECK(fills[0].remaining_buy_qty == 0);

            CHECK(fills[1].buy_id == 2);
            CHECK(fills[1].fill_price == 99);
            CHECK(fills[1].fill_qty == 30);
            CHECK(fills[1].remaining_sell_qty == 0);
            CHECK(fills[1].remaining_buy_qty == 10);
        }
        CHECK(b.best_bid() == 99);
        CHECK(b.level_qty(99, Side::buy) == 10);
        CHECK(b.level_qty(100, Side::buy) == 0);
        CHECK(b.best_ask() == std::nullopt);
    }
}

// 13. A cancelled order at the front of a level is skipped, not traded.
void test_match_skips_cancelled() {
    std::vector<Fill_Event> fills;

    // asks
    {
        Order_Book b;
        b.add(Order{1, 103, 10, Side::sell});
        b.add(Order{2, 103, 10, Side::sell});
        CHECK(b.cancel(1));
        CHECK(submit(b, Order{3, 103, 10, Side::buy}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) CHECK(fills[0].sell_id == 2);
        CHECK(b.best_ask() == std::nullopt);
        CHECK(!b.cancel(1));   // cleaned out of the book
    }
    // bids
    {
        Order_Book b;
        b.add(Order{1, 100, 10, Side::buy});
        b.add(Order{2, 100, 10, Side::buy});
        CHECK(b.cancel(1));
        CHECK(submit(b, Order{3, 100, 10, Side::sell}, fills) == Fill_Status::completely_filled);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) CHECK(fills[0].buy_id == 2);
        CHECK(b.best_bid() == std::nullopt);
        CHECK(!b.cancel(1));
    }
}

// 14. Invalid orders are rejected before any matching happens.
void test_match_rejects() {
    std::vector<Fill_Event> fills;
    Order_Book b;
    b.add(Order{1, 103, 10, Side::sell});

    // duplicate ID that would otherwise cross
    CHECK(submit(b, Order{1, 103, 10, Side::buy}, fills) == Fill_Status::rejected);
    CHECK(fills.empty());
    CHECK(b.level_qty(103, Side::sell) == 10);

    // bad quantity / price
    CHECK(submit(b, Order{2, 103, 0, Side::buy}, fills) == Fill_Status::rejected);
    CHECK(submit(b, Order{3, 103, -5, Side::buy}, fills) == Fill_Status::rejected);
    CHECK(submit(b, Order{4, 0, 10, Side::buy}, fills) == Fill_Status::rejected);
    CHECK(fills.empty());
    CHECK(b.level_qty(103, Side::sell) == 10);
}

// 15. Trades happen at the resting order's price, not the incoming order's.
void test_match_trade_price() {
    std::vector<Fill_Event> fills;

    {
        Order_Book b;
        b.add(Order{1, 103, 10, Side::sell});
        submit(b, Order{2, 110, 10, Side::buy}, fills);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) CHECK(fills[0].fill_price == 103);
    }
    {
        Order_Book b;
        b.add(Order{1, 100, 10, Side::buy});
        submit(b, Order{2, 90, 10, Side::sell}, fills);
        CHECK(fills.size() == 1);
        if (fills.size() == 1) CHECK(fills[0].fill_price == 100);
    }
}

int main() {
    // Stage 3
    test_best_prices();
    test_cancel_middle_of_level();
    test_cancel_whole_best_level();
    test_invalid_cancels();
    test_invalid_adds();
    test_empty_side();
    test_reuse_erased_level();

    // Stage 4
    test_match_no_cross();
    test_match_exact_fill();
    test_match_incoming_partial();
    test_match_resting_partial();
    test_match_sweep_levels();
    test_match_skips_cancelled();
    test_match_rejects();
    test_match_trade_price();

    if (failures == 0) {
        std::cout << "All tests passed.\n";
        return 0;
    }
    std::cout << failures << " check(s) failed.\n";
    return 1;
}