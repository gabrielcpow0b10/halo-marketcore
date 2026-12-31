// itch_reactions.cpp: how many orders are withdrawn right after a trade or a
// change of the best price in their stock, compared with right before it?
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "itch/message_reader.hpp"
#include "itch/order_book.hpp"
#include "itch/reaction_counter.hpp"
#include "itch/times.hpp"

namespace {

using itch::ReactionCounter;

// Younger orders are left out: one that arrives after an event and leaves at
// once would look like a reaction to it.
constexpr std::uint64_t kMinAge = ReactionCounter::kLimits.back();

struct Best {
    std::uint32_t bid = 0, ask = 0;
    bool operator==(const Best&) const = default;
};
Best best(const itch::Book& b) {
    return {b.bids.empty() ? 0 : b.bids.begin()->first, b.asks.empty() ? 0 : b.asks.begin()->first};
}

// Withdrawals in the bands from first to last, in % of all withdrawals. The
// interval treats each stock as one unit, because its orders move together.
void print(const char* name, const ReactionCounter& counter, std::size_t first, std::size_t last) {
    double all = 0, after = 0, before = 0;
    const auto sum = [&](const ReactionCounter::Bands& bands) {
        double n = 0;
        for (std::size_t i = first; i <= last; ++i) { n += static_cast<double>(bands[i]); }
        return n;
    };
    for (const auto& s : counter.stocks()) {
        all += static_cast<double>(s.withdrawals);
        after += sum(s.after);
        before += sum(s.before);
    }
    if (all == 0) { std::printf("  %-18s no withdrawals\n", name); return; }
    const double extra = (after - before) / all;
    double var = 0;
    for (const auto& s : counter.stocks()) {
        const double pull = sum(s.after) - sum(s.before) - extra * static_cast<double>(s.withdrawals);
        var += pull * pull;
    }
    std::printf("  %-18s %8.2f%% %8.2f%% %+9.2f +/- %.2f\n", name, 100 * after / all, 100 * before / all, 100 * extra,
                196 * std::sqrt(var) / all);
}

// The same extra for every 100 events: a day with more events has more to react
// to, even if each one matters as much as before. One stock may be left out.
constexpr std::size_t kNone = 1 << 16;
using Unit = std::uint64_t ReactionCounter::Stock::*;  // what counts as one event
void print_per_event(const char* name, const ReactionCounter& counter, std::size_t left_out, Unit unit) {
    const auto& stocks = counter.stocks();
    const auto extra = [](const ReactionCounter::Stock& s) {  // from 10 us to 1 ms
        return static_cast<double>(s.after[1] + s.after[2]) - static_cast<double>(s.before[1] + s.before[2]);
    };
    double events = 0, sum = 0, var = 0;
    for (std::size_t i = 0; i < stocks.size(); ++i) {
        if (i != left_out) { events += static_cast<double>(stocks[i].*unit); sum += extra(stocks[i]); }
    }
    if (events == 0) { return; }
    for (std::size_t i = 0; i < stocks.size(); ++i) {
        const double pull = extra(stocks[i]) - sum / events * static_cast<double>(stocks[i].*unit);
        if (i != left_out) { var += pull * pull; }
    }
    std::printf("  %-38s %+9.2f +/- %.2f orders\n", name, 100 * sum / events, 196 * std::sqrt(var) / events);
}

using Symbols = std::vector<std::string>;

void print(const char* title, const ReactionCounter& counter, const Symbols& symbols) {
    unsigned long long events = 0, moments = 0, withdrawals = 0;
    for (const auto& s : counter.stocks()) { events += s.events; moments += s.moments; withdrawals += s.withdrawals; }
    std::printf("\n%s: %llu, at %llu different nanoseconds. Withdrawals: %llu\n", title, events, moments, withdrawals);
    std::printf("  %-18s %9s %9s %9s\n", "distance in time", "after", "before", "extra");
    print("under 10 us", counter, 0, 0);
    print("10 us to 100 us", counter, 1, 1);
    print("100 us to 1 ms", counter, 2, 2);
    print("1 ms to 10 ms", counter, 3, 3);
    print("10 ms to 100 ms", counter, 4, 4);
    // Without the first band: an order replaced at a price that trades at once
    // is a withdrawal just before a trade.
    print("10 us to 1 ms", counter, 1, 2);
    print_per_event("extra for every 100 of them", counter, kNone, &ReactionCounter::Stock::events);
    const auto& stocks = counter.stocks();
    const auto most = std::max_element(stocks.begin(), stocks.end(),
                                       [](const auto& a, const auto& b) { return a.events < b.events; });
    const auto at = static_cast<std::size_t>(most - stocks.begin());
    print_per_event(("the same without " + symbols[at]).c_str(), counter, at, &ReactionCounter::Stock::events);
    // One large order that takes several waiting ones is several trades at once.
    print_per_event("the same, each nanosecond counted once", counter, kNone, &ReactionCounter::Stock::moments);
    if (events != 0) {
        std::printf("  (%s has the most: %.1f%% of them)\n", symbols[at].c_str(),
                    100 * static_cast<double>(most->events) / static_cast<double>(events));
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]); return 1; }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (f == nullptr) { std::perror(argv[1]); return 1; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);

    itch::Market market(8'000'000);
    ReactionCounter trades(itch::kStart, itch::kStop), prices(itch::kStart, itch::kStop);
    Symbols symbols(1 << 16);
    std::uint64_t malformed = 0;
    itch::MessageReader reader(f);
    while (const auto next = reader.next()) {
        const itch::Bytes m = *next;
        if (m.size() < 11) { ++malformed; continue; }  // too short to hold a time
        const auto locate = static_cast<std::uint16_t>(itch::read_be<2>(m.data() + 1));
        const std::uint64_t now = itch::read_be<6>(m.data() + 5);
        const Best before = best(market.book(locate));
        bool decoded = false, trade = false, withdrawn = false;
        const auto waited = [&](std::uint64_t ref) {
            const auto* o = market.order(ref);
            return o != nullptr && now >= o->time + kMinAge;
        };
        switch (m[0]) {
            case 'A': case 'F':
                if (const auto a = itch::parse_add_order(m)) {
                    decoded = true;
                    if (symbols[a->locate].empty()) { symbols[a->locate] = a->stock; }
                    market.add(*a);
                }
                break;
            case 'E': case 'C':
                if (const auto e = itch::parse_order_executed(m)) { decoded = trade = true; market.execute(*e); }
                break;
            case 'X':  // part of the order stays, so it is not a withdrawal here
                if (const auto x = itch::parse_order_cancel(m)) { decoded = true; market.cancel(*x); }
                break;
            case 'D':
                if (const auto d = itch::parse_order_delete(m)) {
                    decoded = true;
                    withdrawn = waited(d->order_ref);
                    market.remove(*d);
                }
                break;
            case 'U':
                if (const auto u = itch::parse_order_replace(m)) {
                    decoded = true;
                    withdrawn = waited(u->old_ref);
                    market.replace(*u);
                }
                break;
            case 'P': decoded = trade = m.size() == 44; break;  // trade with a hidden order
            default: continue;  // does not change or use a displayed book
        }
        if (!decoded) { ++malformed; }
        const bool moved = best(market.book(locate)) != before;
        if (withdrawn) {
            trades.on_withdrawal(now, locate);
            // One that moves the price is the event itself, neither before nor after it.
            if (!moved) { prices.on_withdrawal(now, locate); }
        }
        if (trade) { trades.on_event(now, locate); }
        if (moved) { prices.on_event(now, locate); }
    }
    std::fclose(f);
    if (market.errors().total() != 0 || malformed != 0 || market.live() != 0 || reader.end() != itch::ReadEnd::Clean) {
        std::fprintf(stderr, "error: bad or incomplete input, no results written\n");
        return 1;
    }

    std::printf("Orders withdrawn or replaced after more than 0.1 s, 9:35 to 15:55, all stocks.\n"
                "after:  withdrawn within that time after the last event of the same stock, %% of them all\n"
                "before: withdrawn within that time before the next one, %% of them all\n"
                "extra:  after minus before, with a 95%% interval that treats each stock as one unit\n"
                "A withdrawal that moves the best price is left out of the second table.\n");
    print("trades", trades, symbols);
    print("changes of the best price", prices, symbols);
    return 0;
}
