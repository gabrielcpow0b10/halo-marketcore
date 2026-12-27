// itch_fills.cpp: if I join the line at the best price, will my order be
// filled within a minute, and will I regret it? Uses imaginary orders on every
// stock whose spread is one cent.
#include <algorithm>
#include <cstdio>
#include "itch/message_reader.hpp"
#include "itch/queue_probe.hpp"

namespace {

constexpr std::uint64_t kSecond = 1'000'000'000;
constexpr std::uint64_t kMinute = 60 * kSecond;
constexpr std::uint64_t kClose = 16 * 60 * kMinute;
constexpr itch::QueueProbes::Plan kPlan{
    (9 * 60 + 35) * kMinute,   // skip the first five minutes
    (15 * 60 + 55) * kMinute,  // and the last five
    kMinute, 10 * kSecond, 100};

unsigned long long ull(std::uint64_t v) { return v; }

struct Row {
    std::uint64_t orders = 0, filled = 0, regretted = 0;
    double after_fill = 0, ran_away = 0;  // sums, in cents

    void count(const itch::ProbeResult& r) {
        const double cents = static_cast<double>(r.outcome) / 200.0;
        ++orders;
        if (r.filled) { ++filled; after_fill += cents; regretted += r.outcome < 0; } else { ran_away += cents; }
    }
    void print(const char* name) const {
        const auto per = [](double sum, std::uint64_t n) { return n == 0 ? 0.0 : sum / static_cast<double>(n); };
        std::printf("%-18s %10llu %9.1f%% %11.1f%% %+13.3f %+13.3f\n", name, ull(orders),
                    100 * per(static_cast<double>(filled), orders),
                    100 * per(static_cast<double>(regretted), filled), per(after_fill, filled),
                    per(ran_away, orders - filled));
    }
};

template <std::size_t N>
void print(const char* title, const std::array<const char*, N>& names, const std::array<Row, N>& rows) {
    std::printf("\n%-18s %10s %10s %12s %13s %13s\n", title, "orders", "filled", "regretted", "after fill",
                "if not filled");
    for (std::size_t i = 0; i < N; ++i) { rows[i].print(names[i]); }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]); return 1; }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (f == nullptr) { std::perror(argv[1]); return 1; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);

    Row all;
    std::array<Row, 5> by_ahead, by_balance;
    const auto count = [&](const itch::ProbeResult& r) {
        all.count(r);
        by_ahead[r.ahead <= 100 ? 0 : r.ahead <= 500 ? 1 : r.ahead <= 2'000 ? 2 : r.ahead <= 10'000 ? 3 : 4].count(r);
        const std::uint64_t both = r.ahead + r.opposite;
        by_balance[std::min<std::uint64_t>(4, 5 * r.ahead / both)].count(r);
    };

    itch::Market market(8'000'000);
    itch::QueueProbes probes(kPlan);
    Row all_generous;
    itch::QueueProbes::Plan generous_plan = kPlan;
    generous_plan.generous = true;
    itch::QueueProbes generous(generous_plan);
    const auto count_generous = [&](const itch::ProbeResult& r) { all_generous.count(r); };
    std::uint64_t malformed = 0;
    itch::MessageReader reader(f);
    while (const auto next = reader.next()) {
        const itch::Bytes m = *next;
        if (m.size() < 11) { ++malformed; continue; }  // too short to hold a time
        const auto locate = static_cast<std::uint16_t>(itch::read_be<2>(m.data() + 1));
        const std::uint64_t now = itch::read_be<6>(m.data() + 5);
        bool decoded = false;
        switch (m[0]) {
            case 'A': case 'F': case 'E': case 'C': case 'X': case 'D': case 'U': case 'P':
                if (now < kClose) {
                    probes.advance(now, locate, market, count);
                    generous.advance(now, locate, market, count_generous);
                }
                break;
            default: continue;  // does not change or use a displayed book
        }
        switch (m[0]) {
            case 'A': case 'F':
                if (const auto a = itch::parse_add_order(m)) {
                    decoded = true;
                    probes.on_add(now, a->locate, a->side == 'B', a->price);
                    generous.on_add(now, a->locate, a->side == 'B', a->price);
                    market.add(*a);
                }
                break;
            case 'E': case 'C':
                if (const auto e = itch::parse_order_executed(m)) {
                    decoded = true;
                    const auto x = market.execute(*e);
                    if (x && m[0] == 'E') {  // 'C' has its own price
                        probes.on_execution(now, *x, market);
                        generous.on_execution(now, *x, market);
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
                if (const auto u = itch::parse_order_replace(m)) {
                    decoded = true;
                    if (const auto buy = market.side(u->old_ref)) {
                        probes.on_add(now, locate, *buy, u->price);
                        generous.on_add(now, locate, *buy, u->price);
                    }
                    market.replace(*u);
                }
                break;
            case 'P':  // trade with a hidden order; the price sits where it does in 'A'
                if (m.size() == 44) {
                    decoded = true;
                    const std::uint32_t price = itch::read_u32(m.data() + 32);
                    probes.on_hidden_trade(now, locate, price);
                    generous.on_hidden_trade(now, locate, price);
                }
                break;
        }
        if (!decoded) { ++malformed; }
    }
    std::fclose(f);

    if (market.errors().total() != 0 || malformed != 0 || reader.end() != itch::ReadEnd::Clean) {
        std::fprintf(stderr, "error: bad or incomplete input, no results written\n");
        return 1;
    }
    std::printf("Imaginary orders at the best price, spread of one cent, up to one minute in line.\n"
                "after fill:    middle price 10 s after the fill against the price paid, cents per share\n"
                "regretted:     filled, and 10 s later the middle price was worse than the price paid\n"
                "if not filled: how far the price ran away in that minute, cents per share\n"
                "generous rule: also filled whenever the line in front runs out by executions\n");
    print("shares ahead", std::array{"up to 100", "101 to 500", "501 to 2000", "2001 to 10000", "over 10000"}, by_ahead);
    print("my side of the top", std::array{"under 20%", "20% to 40%", "40% to 60%", "60% to 80%", "over 80%"}, by_balance);
    std::printf("\n");
    all.print("all");
    all_generous.print("generous rule");
    return 0;
}
