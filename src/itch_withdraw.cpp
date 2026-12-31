// itch_withdraw.cpp: when should an order leave the line? Compares orders that
// stay, orders that leave after a fixed time without looking, orders that leave
// when the ones in front do, and orders that leave when those are bought fast.
#include <cmath>
#include <cstdio>
#include "itch/probe_replay.hpp"

namespace {

constexpr std::uint64_t kMs = 1'000'000;

struct Rule {  // the fields after the name are those of QueueProbes::Plan
    const char* name;
    std::uint64_t timer;
    std::uint32_t leavers;
    std::uint64_t delay;
    std::uint32_t eaten = 0;
    std::uint64_t window = 0;
};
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
    Rule{"25% eaten in 0.1 s", 0, 0, kMs, 25, 100 * kMs},
    Rule{"50% eaten in 0.1 s", 0, 0, kMs, 50, 100 * kMs},
    Rule{"25% eaten in 1 s", 0, 0, kMs, 25, 1'000 * kMs},
    Rule{"50% eaten in 1 s", 0, 0, kMs, 50, 1'000 * kMs},
    Rule{"50% eaten, any speed", 0, 0, kMs, 50, itch::kMinute},
    // The same rule with faster and slower reactions.
    Rule{"25% in 0.1 s, 1 us", 0, 0, kMs / 1000, 25, 100 * kMs},
    Rule{"25% in 0.1 s, 10 us", 0, 0, kMs / 100, 25, 100 * kMs},
    Rule{"25% in 0.1 s, 30 us", 0, 0, 3 * kMs / 100, 25, 100 * kMs},
    Rule{"25% in 0.1 s, 100 us", 0, 0, kMs / 10, 25, 100 * kMs},
    Rule{"25% in 0.1 s, 300 us", 0, 0, 3 * kMs / 10, 25, 100 * kMs},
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
    double mean() const {
        double cents = 0;
        for (const Sum& s : stocks) { cents += s.cents; }
        return filled == 0 ? 0 : cents / static_cast<double>(filled);
    }
    // How much one stock moves the mean. Fills of one stock move together, so
    // stocks are the units of every interval here.
    double pull(std::size_t stock, double mean) const {
        return filled == 0 ? 0 : (stocks[stock].cents - mean * stocks[stock].fills) / static_cast<double>(filled);
    }
};

// Both rules see the same orders, so the interval of the difference is
// computed stock by stock and not from the two separate intervals.
void print(const char* name, const Score& rule, const Score& stays) {
    const double mean = rule.mean(), stays_mean = stays.mean();
    double var = 0, var_saved = 0;
    for (std::size_t i = 0; i < rule.stocks.size(); ++i) {
        const double a = rule.pull(i, mean), b = stays.pull(i, stays_mean);
        var += a * a;
        var_saved += (a - b) * (a - b);
    }
    const auto pct = [](std::uint64_t part, std::uint64_t all) {
        return all == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(all);
    };
    std::printf("%-24s %6.1f%% %9.1f%% %+11.3f +/- %.3f %+9.3f +/- %.3f\n", name, pct(rule.filled, rule.orders),
                pct(rule.regretted, rule.filled), mean, 1.96 * std::sqrt(var), mean - stays_mean,
                1.96 * std::sqrt(var_saved));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]); return 1; }
    std::vector<itch::QueueProbes::Plan> plans;
    for (const Rule& r : kRules) {
        plans.push_back(itch::kOneMinutePlan);
        plans.back().timer = r.timer;
        plans.back().leavers = r.leavers;
        plans.back().delay = r.delay;
        plans.back().eaten = r.eaten;
        plans.back().window = r.window;
    }
    std::vector<Score> scores(plans.size());
    const auto on_result = [&](std::size_t plan, std::uint16_t locate, const itch::ProbeResult& r) {
        scores[plan].count(locate, r);
    };
    if (!itch::replay(argv[1], plans, on_result)) { return 1; }

    std::printf("%llu imaginary orders at the best price, spread of one cent, up to one minute in line.\n"
                "after fill: middle price 10 s after the fill against the price paid, cents per share,\n"
                "            with a 95%% interval that treats each stock as one unit\n"
                "saved: after fill compared with staying the whole minute, same kind of interval\n"
                "in front left: that share of the line in front was withdrawn, not executed\n"
                "eaten: that share of the line in front was executed within that time;\n"
                "       the order is out 1 ms later unless the name says otherwise\n\n",
                static_cast<unsigned long long>(scores[0].orders));
    std::printf("%-24s %7s %10s %21s %19s\n", "rule", "filled", "regretted", "after fill      ", "saved      ");
    for (std::size_t i = 0; i < scores.size(); ++i) { print(kRules[i].name, scores[i], scores[0]); }
    return 0;
}
