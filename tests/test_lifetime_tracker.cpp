#include <gtest/gtest.h>
#include "itch/lifetime_tracker.hpp"

namespace {

using itch::End;
using itch::LifetimeTracker;

itch::AddOrder add(std::uint64_t ref, std::uint64_t time, std::uint32_t shares) {
    return {1, time, ref, 'B', shares, "AAPL", 1'632'500};
}

TEST(LifetimeTracker, DeletedOrder) {
    LifetimeTracker t;
    t.add(add(500, 100, 10));
    const auto e = t.remove({350, 500});
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->death - e->birth, 250u);
    EXPECT_EQ(e->how, End::Deleted);
    EXPECT_EQ(t.live(), 0u);
}

TEST(LifetimeTracker, PartialExecutionKeepsOrderAlive) {
    LifetimeTracker t;
    t.add(add(1, 100, 100));
    EXPECT_FALSE(t.execute({200, 1, 60}).has_value());
    EXPECT_EQ(t.live(), 1u);
    const auto e = t.execute({300, 1, 40});
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->death - e->birth, 200u);
    EXPECT_EQ(e->how, End::Executed);
}

TEST(LifetimeTracker, LastEventDecidesHowItEnded) {
    LifetimeTracker t;
    t.add(add(1, 100, 100));
    EXPECT_FALSE(t.execute({200, 1, 60}).has_value());
    const auto e = t.cancel({300, 1, 40});
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->how, End::Cancelled);
}

TEST(LifetimeTracker, ReplaceChainRemembersFirstBirth) {
    LifetimeTracker t;
    t.add(add(1, 100, 10));
    const auto first = t.replace({200, 1, 2, 10, 1'632'600});
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->how, End::Replaced);
    ASSERT_TRUE(t.replace({300, 2, 3, 10, 1'632'700}).has_value());
    const auto e = t.remove({450, 3});
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->birth, 300u);
    EXPECT_EQ(e->first_birth, 100u);
    EXPECT_EQ(t.born(), 3u);
}

TEST(LifetimeTracker, CountsBadEvents) {
    LifetimeTracker t;
    t.add(add(1, 100, 10));
    t.add(add(1, 110, 10));
    EXPECT_FALSE(t.remove({200, 99}).has_value());
    EXPECT_FALSE(t.execute({200, 1, 11}).has_value());
    EXPECT_EQ(t.errors().duplicate_ref, 1u);
    EXPECT_EQ(t.errors().unknown_ref, 1u);
    EXPECT_EQ(t.errors().too_many_shares, 1u);
    EXPECT_EQ(t.live(), 1u);
}

TEST(LifetimeTracker, RejectsEventsBeforeBirth) {
    LifetimeTracker t;
    t.add(add(1, 100, 10));
    EXPECT_FALSE(t.remove({50, 1}).has_value());
    EXPECT_FALSE(t.execute({50, 1, 4}).has_value());
    EXPECT_FALSE(t.replace({50, 1, 2, 10, 1'632'600}).has_value());
    EXPECT_EQ(t.errors().out_of_order, 3u);
    EXPECT_EQ(t.live(), 1u);
    EXPECT_TRUE(t.execute({200, 1, 10}).has_value());  // still has all its shares
}

TEST(LifetimeTracker, BadReplaceChangesNothing) {
    LifetimeTracker t;
    t.add(add(1, 100, 10));
    t.add(add(2, 110, 10));
    EXPECT_FALSE(t.replace({200, 99, 3, 10, 1'632'600}).has_value());  // unknown old
    EXPECT_FALSE(t.replace({200, 1, 2, 10, 1'632'600}).has_value());   // new one taken
    EXPECT_EQ(t.errors().unknown_ref, 1u);
    EXPECT_EQ(t.errors().duplicate_ref, 1u);
    EXPECT_EQ(t.born(), 2u);
    EXPECT_EQ(t.live(), 2u);
}

}  // namespace
