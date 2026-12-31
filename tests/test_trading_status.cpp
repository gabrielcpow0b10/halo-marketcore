#include <gtest/gtest.h>
#include "itch/trading_status.hpp"

namespace {

TEST(TradingStatus, AStoppedStockIsOpenOnceItsBookIsInOrder) {
    itch::TradingStatus s;
    s.on_action(1, 'T');  // sent for every stock in the morning
    EXPECT_TRUE(s.open(1));
    for (const char action : {'P', 'H', 'Q'}) {
        s.on_action(1, action);
        s.on_book(1, false);
        EXPECT_FALSE(s.open(1)) << action;
    }
    EXPECT_TRUE(s.open(2));  // another stock
    s.on_action(1, 'T');
    s.on_book(1, true);
    EXPECT_FALSE(s.open(1));  // the auction is still being printed
    s.on_book(2, false);
    EXPECT_FALSE(s.open(1));
    s.on_book(1, false);
    EXPECT_TRUE(s.open(1));
    s.on_book(1, true);  // an open stock stays open, and this is an error to count
    EXPECT_TRUE(s.open(1));
}

}  // namespace
