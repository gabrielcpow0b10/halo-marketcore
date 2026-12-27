#include <gtest/gtest.h>
#include "itch/queue_probe.hpp"

namespace {

// One stock, bid 100.00 and ask 100.01. The imaginary orders are placed at
// time 1000, wait up to 100 and are judged 10 after a fill.
class QueueProbe : public ::testing::Test {
protected:
    static constexpr std::uint32_t kBid = 1'000'000, kAsk = 1'000'100;

    QueueProbe() {
        add(1, 1, 'B', kBid, 300);
        add(2, 2, 'S', kAsk, 500);
        add(1060, 3, 'B', kBid, 50);  // after the placement: behind it
    }
    void at(std::uint64_t now) {
        probes.advance(now, 0, market, [this](const itch::ProbeResult& r) { results.push_back(r); });
    }
    void add(std::uint64_t now, std::uint64_t ref, char side, std::uint32_t price, std::uint32_t shares) {
        at(now);
        probes.on_add(now, 0, side == 'B', price);
        market.add({0, now, ref, side, shares, "TEST", price});
    }
    void execute(std::uint64_t now, std::uint64_t ref, std::uint32_t shares) {
        at(now);
        probes.on_execution(now, *market.execute({now, ref, shares}), market);
    }
    void remove(std::uint64_t now, std::uint64_t ref) { at(now); market.remove({now, ref}); }

    itch::Market market;
    itch::QueueProbes probes{{1000, 1050, 100, 10, 100, false}};
    std::vector<itch::ProbeResult> results;
};

TEST_F(QueueProbe, NotFilledWhileSomebodyAheadIsServed) {
    execute(1070, 1, 300);  // everybody ahead bought, nobody reached the imaginary order
    at(1100);
    ASSERT_EQ(results.size(), 2u);
    EXPECT_FALSE(results[0].filled);
    EXPECT_FALSE(results[1].filled);
    EXPECT_EQ(results[1].ahead, 300u);     // the buy
    EXPECT_EQ(results[1].opposite, 500u);
    EXPECT_EQ(results[1].outcome, 0);
}

TEST_F(QueueProbe, GenerousRuleFillsWhenTheLineInFrontRunsOut) {
    // Placed at 1061, behind orders 1 and 3. Nobody ever arrives behind it.
    itch::QueueProbes strict{{1061, 1062, 100, 10, 100, false}};
    itch::QueueProbes generous{{1061, 1062, 100, 10, 100, true}};
    std::vector<itch::ProbeResult> strict_seen, generous_seen;
    const auto advance = [&](std::uint64_t now) {
        strict.advance(now, 0, market, [&](const itch::ProbeResult& r) { strict_seen.push_back(r); });
        generous.advance(now, 0, market, [&](const itch::ProbeResult& r) { generous_seen.push_back(r); });
    };
    const auto trade = [&](std::uint64_t now, std::uint64_t ref, std::uint32_t shares) {
        advance(now);
        const auto x = market.execute({now, ref, shares});
        strict.on_execution(now, *x, market);
        generous.on_execution(now, *x, market);
    };
    add(1061, 9, 'B', kBid - 100, 10);
    trade(1062, 1, 300);  // order 3 is still in front
    advance(1080);
    EXPECT_TRUE(generous_seen.empty());
    trade(1081, 3, 50);   // nobody in front
    advance(1091);
    EXPECT_TRUE(strict_seen.empty());
    ASSERT_EQ(generous_seen.size(), 1u);
    EXPECT_TRUE(generous_seen[0].filled);
    EXPECT_EQ(generous_seen[0].ahead, 350u);
}

TEST_F(QueueProbe, LeavesAfterTheOnesInFront) {
    // Behind 350 shares. Half is 175, and it needs 5 to get out.
    itch::QueueProbes::Plan plan{1061, 1062, 100, 10, 100};
    plan.leavers = 50;
    plan.delay = 5;
    for (const bool in_time : {true, false}) {
        itch::Market m;
        m.add({0, 1, 1, 'B', 300, "TEST", kBid});
        m.add({0, 2, 2, 'S', 500, "TEST", kAsk});
        m.add({0, 3, 3, 'B', 50, "TEST", kBid});
        itch::QueueProbes probe{plan};
        std::vector<itch::ProbeResult> seen;
        const auto keep = [&seen](const itch::ProbeResult& r) { seen.push_back(r); };
        probe.advance(1061, 0, m, keep);
        m.add({0, 1062, 4, 'B', 10, "TEST", kBid});
        m.add({0, 1062, 5, 'B', 90, "TEST", kBid - 100});
        probe.on_withdrawal(1063, *m.order(4), 10);   // behind: means nothing
        probe.on_withdrawal(1063, *m.order(5), 90);   // another price: nothing
        probe.on_withdrawal(1064, *m.order(1), 170);  // not yet half
        m.cancel({1064, 1, 170});
        probe.on_withdrawal(1070, *m.order(1), 130);  // over half: out at 1075
        m.remove({1070, 1});
        const std::uint64_t t = in_time ? 1075 : 1074;
        probe.on_hidden_trade(t, 0, kBid);
        probe.advance(1200, 0, m, keep);
        ASSERT_EQ(seen.size(), 2u);
        EXPECT_FALSE(seen[0].filled);
        EXPECT_EQ(seen[1].filled, !in_time);
    }
}

TEST_F(QueueProbe, LeavesWhenTheLineIsEatenFast) {
    // Behind 350 shares. Leaves 5 after half of them, 175, is executed within 20.
    itch::QueueProbes::Plan plan{1061, 1062, 100, 10, 100};
    plan.eaten = 50;
    plan.window = 20;
    plan.delay = 5;
    struct Case { std::uint64_t second; std::uint32_t shares; std::uint64_t hit; bool filled; };
    for (const Case c : {Case{1089, 75, 1094, false}, Case{1089, 75, 1093, true},  // inside the window
                         Case{1090, 75, 1099, true},                               // the first one is too old
                         Case{1089, 74, 1099, true}}) {                            // one share short
        itch::Market m;
        m.add({0, 1, 1, 'B', 300, "TEST", kBid});
        m.add({0, 2, 2, 'S', 500, "TEST", kAsk});
        m.add({0, 3, 3, 'B', 50, "TEST", kBid});
        itch::QueueProbes probe{plan};
        std::vector<itch::ProbeResult> seen;
        const auto keep = [&seen](const itch::ProbeResult& r) { seen.push_back(r); };
        probe.advance(1061, 0, m, keep);
        probe.on_execution(1070, *m.execute({1070, 1, 100}), m);
        probe.on_execution(c.second, *m.execute({c.second, 1, c.shares}), m);
        probe.on_hidden_trade(c.hit, 0, kBid);
        probe.advance(1200, 0, m, keep);
        ASSERT_EQ(seen.size(), 2u);
        EXPECT_EQ(seen[0].filled || seen[1].filled, c.filled);
    }
}

TEST_F(QueueProbe, TimerLeavesWithoutLooking) {
    itch::QueueProbes::Plan plan{1061, 1062, 100, 10, 100};
    plan.timer = 20;
    itch::QueueProbes probe{plan};
    std::vector<itch::ProbeResult> seen;
    const auto keep = [&seen](const itch::ProbeResult& r) { seen.push_back(r); };
    probe.advance(1061, 0, market, keep);
    probe.on_hidden_trade(1080, 0, kBid);  // one before the timer
    probe.on_hidden_trade(1081, 0, kAsk);  // too late
    probe.advance(1200, 0, market, keep);
    ASSERT_EQ(seen.size(), 2u);
    EXPECT_FALSE(seen[0].filled);
    EXPECT_TRUE(seen[1].filled);
}

TEST_F(QueueProbe, FilledWhenSomebodyBehindIsServed) {
    remove(1065, 1);
    execute(1070, 3, 10);
    at(1079);
    EXPECT_TRUE(results.empty());
    at(1080);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results[0].filled);
    EXPECT_EQ(results[0].outcome, 100);    // half a cent below the middle price
}

TEST_F(QueueProbe, RegretWhenThePriceKeepsFalling) {
    add(1061, 4, 'B', kBid - 100, 10);
    remove(1065, 1);
    execute(1070, 3, 50);                  // the bid is now one cent lower
    remove(1071, 2);
    add(1072, 5, 'S', kBid - 50, 10);
    at(1080);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results[0].filled);
    EXPECT_EQ(results[0].outcome, -150);   // three quarters of a cent
}

TEST_F(QueueProbe, FilledByATradeAtAWorsePrice) {
    add(1061, 4, 'B', kBid - 100, 10);
    remove(1065, 1);
    remove(1066, 3);
    execute(1070, 4, 10);
    add(1071, 6, 'B', kBid - 100, 10);
    at(1080);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results[0].filled);
}

TEST_F(QueueProbe, FilledByASellerWhoWouldHaveMetIt) {
    add(1061, 4, 'B', kBid - 100, 10);
    remove(1065, 1);
    remove(1066, 3);
    add(1070, 5, 'S', kBid, 10);
    at(1080);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results[0].filled);
}

TEST_F(QueueProbe, HiddenTradesFillOnlyTheSideTheyReach) {
    probes.on_hidden_trade(1070, 0, kBid + 50);  // between the two prices: nobody
    at(1080);
    EXPECT_TRUE(results.empty());
    probes.on_hidden_trade(1081, 0, kAsk);
    at(1091);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results[0].filled);
    EXPECT_EQ(results[0].ahead, 500u);           // the sell
    EXPECT_EQ(results[0].outcome, 100);
}

}  // namespace
