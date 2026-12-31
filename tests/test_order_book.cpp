#include <gtest/gtest.h>
#include <random>
#include "itch/order_book.hpp"

namespace {

using itch::Market;

itch::AddOrder order(std::uint64_t ref, char side, std::uint32_t price, std::uint32_t shares,
                     std::uint16_t locate = 1) {
    return {locate, 0, ref, side, shares, "AAPL", price};
}

TEST(OrderBook, FollowsASmallSession) {
    Market m;
    m.add(order(1, 'B', 100'000, 100));
    EXPECT_FALSE(m.book(1).two_sided());
    m.add(order(2, 'S', 100'500, 200));
    m.add(order(3, 'B', 100'200, 50));
    EXPECT_EQ(m.book(1).spread(), 300);
    m.execute({0, 2, 80});
    EXPECT_EQ(m.book(1).asks.begin()->second.shares, 120u);
    m.remove({0, 3});  // nobody traded, and the spread still grew
    EXPECT_EQ(m.book(1).bids.begin()->first, 100'000u);
    EXPECT_EQ(m.book(1).spread(), 500);
    EXPECT_EQ(m.errors().total(), 0u);
}

TEST(OrderBook, KnowsWhoIsFirstInLine) {
    Market m;
    m.add(order(1, 'B', 100, 10));
    m.add(order(2, 'B', 100, 10));
    m.add(order(3, 'B', 101, 10));
    auto x = m.execute({0, 2, 5});
    ASSERT_TRUE(x.has_value());
    EXPECT_FALSE(x->best_price);
    EXPECT_FALSE(x->first_in_line);
    m.remove({0, 3});
    m.remove({0, 1});
    x = m.execute({0, 2, 5});
    ASSERT_TRUE(x.has_value());
    EXPECT_TRUE(x->best_price && x->first_in_line);
    EXPECT_TRUE(m.book(1).bids.empty());
}

TEST(OrderBook, ReplaceGoesToTheBackAndCancelKeepsItsPlace) {
    Market m;
    m.add(order(1, 'S', 100, 10));
    m.add(order(2, 'S', 100, 10));
    m.cancel({0, 1, 4});
    EXPECT_TRUE(m.execute({0, 1, 1})->first_in_line);
    m.replace({0, 1, 3, 5, 100});
    EXPECT_FALSE(m.execute({0, 3, 1})->first_in_line);
    EXPECT_TRUE(m.execute({0, 2, 1})->first_in_line);
    EXPECT_EQ(m.book(1).asks.begin()->second.shares, 13u);
}

TEST(OrderBook, StocksDoNotMix) {
    Market m;
    m.add(order(1, 'B', 100, 10, 1));
    m.add(order(2, 'S', 90, 10, 2));
    EXPECT_FALSE(m.book(1).two_sided());
    EXPECT_FALSE(m.book(2).two_sided());
}

TEST(OrderBook, TimeOnlyGoesForward) {
    Market m;
    m.add({1, 50, 1, 'B', 10, "AAPL", 100});
    EXPECT_EQ(m.order(1)->time, 50u);
    m.replace({50, 1, 2, 10, 100});  // the same moment is fine
    EXPECT_EQ(m.errors().total(), 0u);
    m.add({1, 49, 3, 'B', 10, "AAPL", 100});
    m.replace({49, 2, 4, 10, 100});
    m.cancel({49, 2, 5});
    m.remove({49, 2});
    EXPECT_FALSE(m.execute({49, 2, 5}).has_value());
    EXPECT_EQ(m.errors().out_of_order, 5u);
    EXPECT_EQ(m.live(), 1u);
    EXPECT_EQ(m.order(2)->shares, 10u);
}

TEST(OrderBook, BadEventsAreCountedAndChangeNothing) {
    Market m;
    m.add(order(1, 'B', 100, 10));
    m.add(order(1, 'B', 105, 10));
    m.remove({0, 9});
    EXPECT_FALSE(m.execute({0, 1, 11}).has_value());
    m.add(order(2, 'B', 100, 10));
    m.replace({0, 1, 2, 5, 100});
    EXPECT_EQ(m.errors().duplicate_ref, 2u);
    EXPECT_EQ(m.errors().unknown_ref, 1u);
    EXPECT_EQ(m.errors().too_many_shares, 1u);
    EXPECT_EQ(m.live(), 2u);
    EXPECT_EQ(m.book(1).bids.begin()->second.shares, 20u);
}

// Random events, compared after each one with a slow book: a plain list of
// orders in arrival sequence.
TEST(OrderBook, MatchesASlowBookOnRandomEvents) {
    struct Slow { std::uint64_t ref; bool buy; std::uint32_t price, shares; };
    std::vector<Slow> slow;
    Market m;
    std::mt19937 rng(7);
    const auto pick = [&rng](std::uint32_t n) { return static_cast<std::uint32_t>(rng() % n); };
    std::uint64_t ref = 0;
    for (int step = 0; step < 20'000; ++step) {
        const std::uint32_t kind = pick(10);
        if (slow.empty() || kind < 4) {
            const Slow s{++ref, pick(2) == 0, 100 + pick(12), 1 + pick(50)};
            slow.push_back(s);
            m.add(order(s.ref, s.buy ? 'B' : 'S', s.price, s.shares));
        } else {
            const auto at = slow.begin() + pick(static_cast<std::uint32_t>(slow.size()));
            if (kind < 6) {
                const std::uint32_t n = 1 + pick(at->shares);
                bool best = true, first = true;
                for (auto s = slow.begin(); s != slow.end(); ++s) {
                    if (s->buy != at->buy) { continue; }
                    if (s->buy ? s->price > at->price : s->price < at->price) { best = false; }
                    if (s->price == at->price && s < at) { first = false; }
                }
                const auto x = m.execute({0, at->ref, n});
                ASSERT_TRUE(x.has_value());
                ASSERT_EQ(x->best_price, best);
                ASSERT_EQ(x->first_in_line, first);
                if ((at->shares -= n) == 0) { slow.erase(at); }
            } else if (kind < 7) {
                const std::uint32_t n = 1 + pick(at->shares);
                m.cancel({0, at->ref, n});
                if ((at->shares -= n) == 0) { slow.erase(at); }
            } else if (kind < 8) {
                const Slow s{++ref, at->buy, 100 + pick(12), 1 + pick(50)};
                m.replace({0, at->ref, s.ref, s.shares, s.price});
                slow.erase(at);
                slow.push_back(s);
            } else {
                m.remove({0, at->ref});
                slow.erase(at);
            }
        }
        std::map<std::uint32_t, std::pair<std::uint64_t, std::uint32_t>> want[2], got[2];
        for (const Slow& s : slow) { auto& l = want[s.buy][s.price]; l.first += s.shares; ++l.second; }
        for (const auto& [p, l] : m.book(1).asks) { got[0][p] = {l.shares, l.orders}; }
        for (const auto& [p, l] : m.book(1).bids) { got[1][p] = {l.shares, l.orders}; }
        ASSERT_EQ(got[0], want[0]);
        ASSERT_EQ(got[1], want[1]);
        ASSERT_EQ(m.live(), slow.size());
    }
    EXPECT_EQ(m.errors().total(), 0u);
}

}  // namespace
