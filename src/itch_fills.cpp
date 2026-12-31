// itch_fills.cpp: if I join the line at the best price, will my order be
// filled within a minute, and will I regret it? Uses imaginary orders on every
// stock whose spread is one cent.
#include <algorithm>
#include <cstdio>
#include "itch/probe_replay.hpp"

namespace {

constexpr itch::QueueProbes::Plan kPlan = itch::kOneMinutePlan;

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
    Row all;
    std::array<Row, 5> by_ahead, by_balance;
    const auto count = [&](const itch::ProbeResult& r) {
        all.count(r);
        by_ahead[r.ahead <= 100 ? 0 : r.ahead <= 500 ? 1 : r.ahead <= 2'000 ? 2 : r.ahead <= 10'000 ? 3 : 4].count(r);
        const std::uint64_t both = r.ahead + r.opposite;
        by_balance[std::min<std::uint64_t>(4, 5 * r.ahead / both)].count(r);
    };

    Row all_generous;
    itch::QueueProbes::Plan generous_plan = kPlan;
    generous_plan.generous = true;
    const auto on_result = [&](std::size_t plan, std::uint16_t, const itch::ProbeResult& r) {
        if (plan == 0) { count(r); } else { all_generous.count(r); }
    };
    if (!itch::replay(argv[1], {kPlan, generous_plan}, on_result)) { return 1; }

    std::printf("Imaginary orders at the best price, spread of one cent, up to one minute in line.\n"
                "after fill:    middle price 10 s after the fill against the price paid, cents per share\n"
                "regretted:     filled, and 10 s later the middle price was worse than the price paid\n"
                "if not filled: how far the price ran away in that minute, cents per share\n"
                "generous rule: also filled whenever the line in front runs out by executions\n");
    print("shares ahead",
          std::array{"up to 100", "101 to 500", "501 to 2000", "2001 to 10000", "over 10000"}, by_ahead);
    print("my side of the top",
          std::array{"under 20%", "20% to 40%", "40% to 60%", "60% to 80%", "over 80%"}, by_balance);
    std::printf("\n");
    all.print("all");
    all_generous.print("generous rule");
    return 0;
}
