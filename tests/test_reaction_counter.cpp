#include <gtest/gtest.h>
#include <random>
#include "itch/reaction_counter.hpp"

namespace {

using itch::ReactionCounter;
using Bands = ReactionCounter::Bands;
constexpr std::uint64_t kMs = 1'000'000;

TEST(ReactionCounter, MeasuresTheDistanceToTheNearestEvents) {
    ReactionCounter c(0, 10'000 * kMs);
    c.on_withdrawal(800 * kMs, 1);  // too early for every band
    c.on_withdrawal(998 * kMs, 1);  // 2 ms before
    c.on_event(1'000 * kMs, 1);
    c.on_withdrawal(1'000 * kMs + 50'000, 1);   // 50 us after
    c.on_withdrawal(1'000 * kMs + 50'000, 2);   // another stock
    c.on_withdrawal(1'000 * kMs + 100'000, 1);  // a limit belongs to the next band
    c.on_event(1'500 * kMs, 1);
    const auto& s = c.stocks()[1];
    EXPECT_EQ(s.events, 2u);
    EXPECT_EQ(s.withdrawals, 4u);
    EXPECT_EQ(s.before, (Bands{0, 0, 0, 1, 0}));
    EXPECT_EQ(s.after, (Bands{0, 1, 1, 0, 0}));
    EXPECT_EQ(c.stocks()[2].withdrawals, 1u);
    EXPECT_EQ(c.stocks()[2].after, Bands{});
}

TEST(ReactionCounter, CountsTheEventsOfOneNanosecondOnce) {
    ReactionCounter c(1'000 * kMs, 2'000 * kMs);
    c.on_event(999 * kMs, 1);  // before the session
    for (const std::uint64_t ms : {1'000u, 1'000u, 1'000u, 1'001u}) { c.on_event(ms * kMs, 1); }
    c.on_event(1'001 * kMs, 2);  // another stock
    EXPECT_EQ(c.stocks()[1].events, 4u);
    EXPECT_EQ(c.stocks()[1].moments, 2u);
    EXPECT_EQ(c.stocks()[2].moments, 1u);
}

TEST(ReactionCounter, CountsOnlyInsideTheSession) {
    ReactionCounter c(1'000 * kMs, 2'000 * kMs);
    c.on_withdrawal(998 * kMs, 1);
    c.on_event(999 * kMs, 1);
    c.on_withdrawal(1'000 * kMs, 1);  // the event before the start is remembered
    c.on_withdrawal(2'000 * kMs, 1);
    EXPECT_EQ(c.stocks()[1].events, 0u);
    EXPECT_EQ(c.stocks()[1].withdrawals, 1u);
    EXPECT_EQ(c.stocks()[1].after, (Bands{0, 0, 0, 1, 0}));
    EXPECT_EQ(c.stocks()[1].before, Bands{});
}

// The market is ten times busier in every other minute, but nobody reacts.
TEST(ReactionCounter, FindsNothingWhenNobodyReacts) {
    ReactionCounter c(0, 1'000'000'000 * kMs);
    std::mt19937_64 rng(7);
    std::uint64_t now = 0;
    for (int i = 0; i < 2'000'000; ++i) {
        const bool busy = (now / (60'000 * kMs)) % 2 == 0;
        now += rng() % (busy ? kMs / 2 : 5 * kMs);
        if (rng() % 10 == 0) { c.on_event(now, 1); } else { c.on_withdrawal(now, 1); }
    }
    const auto& s = c.stocks()[1];
    for (const std::size_t band : {2u, 3u, 4u}) {
        const auto after = static_cast<double>(s.after[band]), before = static_cast<double>(s.before[band]);
        EXPECT_GT(after, 10'000);
        EXPECT_NEAR(after / before, 1.0, 0.03) << "band " << band;
    }
}

}  // namespace
