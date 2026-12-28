// reaction_counter.hpp: do orders leave right after something happens in their
// stock? Compares the withdrawals just after each event with those just before
// it. A busy market raises both by the same amount, but a reaction can only
// come after.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <vector>

namespace itch {

class ReactionCounter {
public:
    // Upper ends in nanoseconds: 10 us, 100 us, 1 ms, 10 ms and 100 ms.
    static constexpr std::array<std::uint64_t, 5> kLimits{10'000, 100'000, 1'000'000, 10'000'000, 100'000'000};
    using Bands = std::array<std::uint64_t, kLimits.size()>;
    struct Stock {
        std::uint64_t withdrawals = 0, events = 0;
        Bands after{}, before{};  // by the time to the nearest event on that side
    };

    ReactionCounter(std::uint64_t start, std::uint64_t stop)
        : start_(start), stop_(stop), stocks_(1 << 16), recent_(1 << 16) {}

    // is_event: this withdrawal causes an event, so call on_event next. It is
    // then neither before nor after that one.
    void on_withdrawal(std::uint64_t now, std::uint16_t locate, bool is_event) {
        if (now < start_ || now >= stop_) { return; }
        ++stocks_[locate].withdrawals;
        Recent& r = recent_[locate];
        if (r.any_event) { count(stocks_[locate].after, now - r.event); }
        while (!r.withdrawals.empty() && now - r.withdrawals.front() >= kLimits.back()) { r.withdrawals.pop_front(); }
        if (!is_event) { r.withdrawals.push_back(now); }
    }
    void on_event(std::uint64_t now, std::uint16_t locate) {
        Recent& r = recent_[locate];
        for (const std::uint64_t w : r.withdrawals) { count(stocks_[locate].before, now - w); }
        r.withdrawals.clear();
        r.event = now;
        r.any_event = true;
        stocks_[locate].events += now >= start_ && now < stop_;
    }

    const std::vector<Stock>& stocks() const { return stocks_; }  // by locate

private:
    struct Recent {
        std::uint64_t event = 0;
        bool any_event = false;
        std::deque<std::uint64_t> withdrawals;  // since the last event
    };
    static void count(Bands& bands, std::uint64_t distance) {
        const auto at = std::upper_bound(kLimits.begin(), kLimits.end(), distance);
        if (at != kLimits.end()) { ++bands[static_cast<std::size_t>(at - kLimits.begin())]; }
    }

    std::uint64_t start_, stop_;
    std::vector<Stock> stocks_;
    std::vector<Recent> recent_;
};

}  // namespace itch
