// itch_withdraw.cpp: when should an order leave the line? Compares orders that
// stay, orders that leave after a fixed time without looking, and orders that
// leave when the ones in front do.
#include <cmath>
#include <cstdio>
#include "itch/probe_replay.hpp"

namespace {

constexpr std::uint64_t kMs = 1'000'000;

struct Rule { const char* name; std::uint64_t timer; std::uint32_t leavers; std::uint64_t delay; };
constexpr std::array kRules{
    Rule{"stays the whole minute", 0, 0, 0},
    Rule{"timer, 0.1 s", 100 * kMs, 0, 0},
    Rule{"timer, 1 s", 1'000 * kMs, 0, 0},
    Rule{"timer, 5 s", 5'000 * kMs, 0, 0},
    Rule{"timer, 20 s", 20'000 * kMs, 0, 0},
    Rule{"25% in front left", 0, 25, kMs},
    Rule{"50% in front left", 0, 50, kMs},
    Rule{"75% in front left", 0, 75, kMs},
    Rule{"50% left, 10 ms late", 0, 50, 10 * kMs},
    Rule{"50% left, 100 ms late", 0, 50, 100 * kMs},
};

struct Sum { double cents = 0, fills = 0; };

struct Score {
    std::uint64_t orders = 0, filled = 0, regretted = 0;
    std::vector<Sum> stocks = std::vector<Sum>(1 << 16);

    void count(std::uint16_t locate, const itch::ProbeResult& r) {
        ++orders;
        if (!r.filled) { return; }
        ++filled;
        regretted += r.outcome < 0;
        stocks[locate].cents += static_cast<double>(r.outcome) / 200.0;
        stocks[locate].fills += 1;
    }
    void print(const char* name) const {
        const double n = static_cast<double>(filled);
        double cents = 0, spread = 0;
        for (const Sum& s : stocks) { cents += s.cents; }
        const double mean = filled == 0 ? 0 : cents / n;
        // Fills of one stock move together, so stocks are the units here.
        for (const Sum& s : stocks) { spread += (s.cents - mean * s.fills) * (s.cents - mean * s.fills); }
        const auto pct = [](std::uint64_t part, std::uint64_t all) {
            return all == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(all);
        };
        std::printf("%-24s %9.1f%% %11.1f%% %+13.3f  +/- %.3f\n", name, pct(filled, orders),
                    pct(regretted, filled), mean, filled == 0 ? 0.0 : 1.96 * std::sqrt(spread) / n);
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]); return 1; }
    std::vector<itch::QueueProbes::Plan> plans;
    for (const Rule& r : kRules) {
        plans.push_back(itch::kOneMinutePlan);
        plans.back().timer = r.timer;
        plans.back().leavers = r.leavers;
        plans.back().delay = r.delay;
    }
    std::vector<Score> scores(plans.size());
    const auto on_result = [&](std::size_t plan, std::uint16_t locate, const itch::ProbeResult& r) {
        scores[plan].count(locate, r);
    };
    if (!itch::replay(argv[1], plans, on_result)) { return 1; }

    std::printf("%llu imaginary orders at the best price, spread of one cent, up to one minute in line.\n"
                "after fill: middle price 10 s after the fill against the price paid, cents per share,\n"
                "            with a 95%% interval that treats each stock as one unit\n"
                "in front left: that share of the line in front was withdrawn, not executed;\n"
                "               the order is out 1 ms later unless the name says otherwise\n\n",
                static_cast<unsigned long long>(scores[0].orders));
    std::printf("%-24s %10s %12s %13s\n", "rule", "filled", "regretted", "after fill");
    for (std::size_t i = 0; i < scores.size(); ++i) { scores[i].print(kRules[i].name); }
    return 0;
}
