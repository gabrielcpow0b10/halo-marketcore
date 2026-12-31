// itch_book.cpp: rebuilds the order book of every stock and checks it against
// the rules of the exchange. With a symbol, it also shows that stock's book.
#include <algorithm>
#include <cstdio>
#include <string>
#include "itch/message_reader.hpp"
#include "itch/order_book.hpp"
#include "itch/times.hpp"
#include "itch/trading_status.hpp"

namespace {

using itch::kClose, itch::kMinute, itch::kOpen, itch::kSecond;
constexpr std::uint64_t kStep = 30 * kMinute;   // between rows of the table
constexpr std::uint64_t kNoon = 12 * 60 * kMinute;
constexpr int kDepth = 5;

unsigned long long ull(std::uint64_t v) { return v; }
double dollars(std::int64_t price) { return static_cast<double>(price) / 10'000.0; }

struct Checks {
    std::uint64_t executions = 0, best_price = 0, first_in_line = 0;
    std::uint64_t events = 0, crossed = 0;  // events that left a stock with bid >= ask

    void print(const char* title) const {
        const auto row = [](const char* what, std::uint64_t part, std::uint64_t all) {
            const double pct = all == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(all);
            std::printf("  %-28s %12llu of %12llu  %9.4f%%\n", what, ull(part), ull(all), pct);
        };
        std::printf("\n%s\n", title);
        row("executed at the best price", best_price, executions);
        row("and first in line", first_in_line, executions);
        row("book locked or crossed", crossed, events);
    }
};

// Follows one stock: a row every half hour, the full top at noon, and the
// average spread, where each spread counts for as long as it lasted.
class Watcher {
public:
    explicit Watcher(std::string symbol) : symbol_(std::move(symbol)) {}

    void learn(const itch::AddOrder& a) {
        if (!known_ && a.stock == symbol_) { known_ = true; locate_ = a.locate; }
    }
    bool known() const { return known_; }

    // Call with the time of each message before the message changes the book.
    void advance(std::uint64_t now, const itch::Market& market) {
        for (; next_ <= kClose && now >= next_; next_ += kStep) {
            measure(next_, market);
            row(next_, market.book(locate_));
            if (next_ == kNoon) { noon_ = top(market.book(locate_)); }
        }
    }
    void before_change(std::uint64_t now, std::uint16_t locate, const itch::Market& market) {
        if (known_ && locate == locate_) { measure(now, market); }
    }
    void print() const {
        std::printf("\n%s\n%-6s %12s %10s %12s %10s %9s\n%s", symbol_.c_str(), "time", "bid", "shares",
                    "ask", "shares", "spread", rows_.c_str());
        if (seconds_ > 0) {
            std::printf("average spread: $%.4f, weighted by time\n", dollar_seconds_ / seconds_);
        }
        std::printf("\n%s at 12:00\n%s", symbol_.c_str(), noon_.c_str());
    }

private:
    void measure(std::uint64_t now, const itch::Market& market) {
        const itch::Book& b = market.book(locate_);
        const std::uint64_t to = std::min(now, kClose);
        if (known_ && to > since_ && b.two_sided() && b.spread() > 0) {
            const double seconds = static_cast<double>(to - since_) / static_cast<double>(kSecond);
            seconds_ += seconds;
            dollar_seconds_ += seconds * dollars(b.spread());
        }
        since_ = std::max(since_, to);
    }
    void row(std::uint64_t time, const itch::Book& b) {
        char line[128];
        const auto minutes = static_cast<int>(time / kMinute);
        if (known_ && b.two_sided()) {
            const auto& [bid, buyers] = *b.bids.begin();
            const auto& [ask, sellers] = *b.asks.begin();
            std::snprintf(line, sizeof line, "%02d:%02d  %12.4f %10llu %12.4f %10llu %9.4f\n", minutes / 60,
                          minutes % 60, dollars(bid), ull(buyers.shares), dollars(ask), ull(sellers.shares),
                          dollars(b.spread()));
        } else {
            std::snprintf(line, sizeof line, "%02d:%02d  one side or both are empty\n", minutes / 60, minutes % 60);
        }
        rows_ += line;
    }
    static std::string top(const itch::Book& b) {
        std::string asks, bids;
        char line[96];
        const auto text = [&line](const char* side, const auto& level) {
            std::snprintf(line, sizeof line, "  %-5s %12.4f %10llu shares in %4u orders\n", side,
                          dollars(level.first), ull(level.second.shares), level.second.orders);
            return std::string(line);
        };
        int n = 0;
        for (const auto& level : b.asks) { if (n++ == kDepth) { break; } asks = text("sell", level) + asks; }
        n = 0;
        for (const auto& level : b.bids) { if (n++ == kDepth) { break; } bids += text("buy", level); }
        return asks + "  -----\n" + bids;
    }

    std::string symbol_, rows_, noon_;
    bool known_ = false;
    std::uint16_t locate_ = 0;
    std::uint64_t next_ = kOpen, since_ = kOpen;
    double seconds_ = 0, dollar_seconds_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) {
        std::fprintf(stderr, "usage: %s <itch-file> [symbol]\n", argv[0]);
        return 1;
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (f == nullptr) { std::perror(argv[1]); return 1; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);

    itch::Market market(8'000'000);
    Watcher watcher(argc == 3 ? argv[2] : "");
    itch::TradingStatus status;
    Checks open, stopped;  // the rules of the exchange hold for a stock that is open
    std::uint64_t malformed = 0;
    itch::MessageReader reader(f);
    while (const auto next = reader.next()) {
        const itch::Bytes m = *next;
        if (m.size() < 11) { ++malformed; continue; }  // too short to hold a time
        const auto locate = static_cast<std::uint16_t>(itch::read_be<2>(m.data() + 1));
        const std::uint64_t now = itch::read_be<6>(m.data() + 5);
        const bool session = now >= kOpen && now < kClose;
        Checks& checks = status.open(locate) ? open : stopped;
        watcher.advance(now, market);
        watcher.before_change(now, locate, market);
        bool decoded = false;
        switch (m[0]) {
            case 'A': case 'F':
                if (const auto a = itch::parse_add_order(m)) { decoded = true; watcher.learn(*a); market.add(*a); }
                break;
            case 'E': case 'C':
                if (const auto e = itch::parse_order_executed(m)) {
                    decoded = true;
                    const auto x = market.execute(*e);
                    // 'C' has its own price, as in the opening and closing auctions.
                    if (x && session && m[0] == 'E') {
                        ++checks.executions;
                        checks.best_price += x->best_price;
                        checks.first_in_line += x->best_price && x->first_in_line;
                    }
                }
                break;
            case 'X':
                if (const auto x = itch::parse_order_cancel(m)) { decoded = true; market.cancel(*x); }
                break;
            case 'D':
                if (const auto d = itch::parse_order_delete(m)) { decoded = true; market.remove(*d); }
                break;
            case 'U':
                if (const auto u = itch::parse_order_replace(m)) { decoded = true; market.replace(*u); }
                break;
            case 'H':
                if (m.size() == 25) { status.on_action(locate, static_cast<char>(m[19])); } else { ++malformed; }
                continue;
            default: continue;  // not about an order
        }
        if (!decoded) { ++malformed; }
        const itch::Book& b = market.book(locate);
        const bool crossed = b.two_sided() && b.spread() <= 0;
        if (session) { ++checks.events; checks.crossed += crossed; }
        status.on_book(locate, crossed);
    }
    watcher.advance(kClose, market);  // in case the file ends early
    std::fclose(f);

    const auto& err = market.errors();
    std::printf("orders left at the end: %llu\n", ull(market.live()));
    std::printf("errors: %llu unknown, %llu duplicate, %llu too many shares, %llu out of order, %llu malformed\n",
                ull(err.unknown_ref), ull(err.duplicate_ref), ull(err.too_many_shares), ull(err.out_of_order),
                ull(malformed));
    std::printf("input: %s\n", itch::describe(reader.end()));
    if (err.total() != 0 || malformed != 0 || market.live() != 0 || reader.end() != itch::ReadEnd::Clean) {
        std::fprintf(stderr, "error: bad or incomplete input, no results written\n");
        return 1;
    }
    open.print("checks, 9:30 to 16:00, stocks open for trading");
    stopped.print("the same for stocks that are stopped, or opening again with a crossed book");
    if (argc == 3) {
        if (!watcher.known()) { std::fprintf(stderr, "error: no orders for %s\n", argv[2]); return 1; }
        watcher.print();
    }
    return 0;
}
