// queue_probe.hpp: places imaginary orders at the back of the real line and
// asks two questions. Would it have been filled? And was that good news?
//
// An imaginary order is filled when somebody trades with an order that arrived
// after it at the same price, or at a price that is worse for the other side.
// That follows from price-time priority, which 99.9% of the executions respect.
// But it misses some fills: when the last order in front is executed, the other
// side may have wanted more shares, and the feed does not say. The generous rule
// counts all of those as fills. The truth is between. The order is assumed to be
// small: nobody reacts to it.
#pragma once
#include <array>
#include <limits>
#include "itch/order_book.hpp"

namespace itch {

struct ProbeResult {
    std::uint64_t ahead;      // shares in line in front of it
    std::uint64_t opposite;   // shares at the best price of the other side
    bool filled;
    // In half units of price ($0.00005). Filled: how much better the middle
    // price was some time after the fill than the price paid; negative is a
    // loss. Not filled: how far the middle price ran away while waiting.
    std::int64_t outcome;
};

class QueueProbes {
public:
    struct Plan {
        std::uint64_t start, stop;     // no order is placed at or after stop
        std::uint64_t patience;        // how long it waits in line
        std::uint64_t after;           // when to judge a fill
        std::int64_t spread;           // place only when the spread is exactly this
        bool generous = false;         // also filled when the line in front runs out
        // Three ways to withdraw early. Zero means never.
        std::uint64_t timer = 0;       // after this long, whatever happens
        std::uint32_t leavers = 0;     // when this % of the shares in front was withdrawn
        std::uint64_t delay = 0;       // from seeing that to being out of the line
        std::uint32_t eaten = 0;       // when this % of the shares in front was executed
        std::uint64_t window = 0;      // within this long
    };

    explicit QueueProbes(const Plan& plan) : plan_(plan), stocks_(1 << 16) {
        const std::uint64_t round = plan_.patience + plan_.after;
        for (std::size_t i = 0; i < stocks_.size(); ++i) {
            // Stocks start at different moments, away from round times.
            stocks_[i].next = plan_.start + (i * 1'000'003'579ull) % round;
        }
    }

    // Call before every change to a stock's book: until then the book has been
    // still, so it also shows what every earlier moment looked like.
    template <class OnResult>
    void advance(std::uint64_t now, std::uint16_t locate, const Market& market, OnResult on_result) {
        Stock& s = stocks_[locate];
        const Book& b = market.book(locate);
        for (;;) {
            for (Probe& p : s.probes) {
                if (p.state == State::Waiting && now >= p.placed + plan_.patience) {
                    if (b.two_sided()) { on_result(result(p, false, middle(b) - p.middle)); }
                    p.state = State::None;
                } else if (p.state == State::Filled && now >= p.filled + plan_.after) {
                    if (b.two_sided()) { on_result(result(p, true, middle(b) - 2 * std::int64_t{p.price})); }
                    p.state = State::None;
                }
            }
            const bool busy = s.probes[0].state != State::None || s.probes[1].state != State::None;
            if (busy || now < s.next || s.next >= plan_.stop) { return; }
            if (b.two_sided() && b.spread() == plan_.spread) { place(s, b, market.arrivals()); }
            s.next += plan_.patience + plan_.after;
        }
    }

    // Call after the market has executed the order.
    void on_execution(std::uint64_t now, const Execution& x, const Market& market) {
        Probe& p = stocks_[x.locate].probes[x.buy];
        const bool worse = x.buy ? x.price < p.price : x.price > p.price;
        const bool behind = x.price == p.price && x.arrival > p.arrival;
        const bool ran_out = plan_.generous && x.price == p.price && !anybody_ahead(p, market.book(x.locate));
        if (worse || behind || ran_out) { fill(p, now); }
        if (x.price == p.price && !behind) { count_eaten(p, now, x.shares); }
    }
    // A new order that would have met the imaginary one.
    void on_add(std::uint64_t now, std::uint16_t locate, bool buy, std::uint32_t price) {
        Probe& p = stocks_[locate].probes[!buy];
        if (buy ? price >= p.price : price <= p.price) { fill(p, now); }
    }
    // Some or all shares of a waiting order are withdrawn, not executed. Call
    // before the market changes it.
    void on_withdrawal(std::uint64_t now, const RestingOrder& o, std::uint32_t shares) {
        Probe& p = stocks_[o.locate].probes[o.buy];
        if (plan_.leavers == 0 || p.state != State::Waiting || p.leaves != kNever) { return; }
        if (o.price != p.price || o.arrival > p.arrival) { return; }
        p.gone += shares;
        if (p.gone * 100 >= p.ahead * plan_.leavers) { p.leaves = now + plan_.delay; }
    }
    // A trade with a hidden order. Displayed orders go first at the same price.
    void on_hidden_trade(std::uint64_t now, std::uint16_t locate, std::uint32_t price) {
        auto& [sell, buy] = stocks_[locate].probes;
        if (price <= buy.price) { fill(buy, now); }
        if (price >= sell.price) { fill(sell, now); }
    }

private:
    static constexpr std::uint64_t kNever = std::numeric_limits<std::uint64_t>::max();
    enum class State : std::uint8_t { None, Waiting, Filled };
    struct Trade { std::uint64_t time; std::uint32_t shares; };
    struct Probe {
        State state = State::None;
        bool buy = false;
        std::uint32_t price = 0;
        std::uint64_t arrival = 0, placed = 0, filled = 0, ahead = 0, opposite = 0;
        std::int64_t middle = 0;
        std::uint64_t gone = 0;         // shares in front that were withdrawn
        std::uint64_t leaves = kNever;  // from this time on it cannot be filled
        std::vector<Trade> trades{};    // executions in front, if the plan looks at them
        std::size_t oldest = 0;         // the first of them inside the window
        std::uint64_t eaten = 0;        // shares executed inside the window
    };
    struct Stock {
        std::array<Probe, 2> probes;  // [0] sells, [1] buys
        std::uint64_t next = 0;
    };

    static std::int64_t middle(const Book& b) {  // twice the middle price
        return std::int64_t{b.bids.begin()->first} + std::int64_t{b.asks.begin()->first};
    }
    static bool anybody_ahead(const Probe& p, const Book& b) {
        const auto waiting = [&p](const auto& side) {
            const auto level = side.find(p.price);
            return level != side.end() && level->second.first->arrival <= p.arrival;
        };
        return p.buy ? waiting(b.bids) : waiting(b.asks);
    }
    void place(Stock& s, const Book& b, std::uint64_t arrivals) const {
        const auto& [bid, buyers] = *b.bids.begin();
        const auto& [ask, sellers] = *b.asks.begin();
        const auto join = [&](bool buy, std::uint32_t price, std::uint64_t ahead, std::uint64_t opposite) {
            Probe p;
            p.state = State::Waiting;
            p.buy = buy;
            p.price = price;
            p.arrival = arrivals;
            p.placed = s.next;
            p.ahead = ahead;
            p.opposite = opposite;
            p.middle = middle(b);
            if (plan_.timer != 0) { p.leaves = s.next + plan_.timer; }
            return p;
        };
        s.probes[1] = join(true, bid, buyers.shares, sellers.shares);
        s.probes[0] = join(false, ask, sellers.shares, buyers.shares);
    }
    void count_eaten(Probe& p, std::uint64_t now, std::uint32_t shares) const {
        if (plan_.eaten == 0 || p.state != State::Waiting || p.leaves != kNever) { return; }
        p.trades.push_back({now, shares});
        p.eaten += shares;
        for (; p.trades[p.oldest].time + plan_.window <= now; ++p.oldest) { p.eaten -= p.trades[p.oldest].shares; }
        if (p.eaten * 100 >= p.ahead * plan_.eaten) { p.leaves = now + plan_.delay; }
    }
    static void fill(Probe& p, std::uint64_t now) {
        if (p.state == State::Waiting && now < p.leaves) { p.state = State::Filled; p.filled = now; }
    }
    static ProbeResult result(const Probe& p, bool filled, std::int64_t move) {
        return {p.ahead, p.opposite, filled, p.buy ? move : -move};
    }

    Plan plan_;
    std::vector<Stock> stocks_;
};

}  // namespace itch
