// itch_spikes.cpp: finds lifetimes that are far more common than their
// neighbours. It searches every 0.1 ms bin from 5 ms to 30 s and is not told
// where to look. A second pass shows which stocks have orders in each spike.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "itch/lifetime_tracker.hpp"
#include "itch/message_reader.hpp"

namespace {

constexpr std::uint64_t kBin = 100'000;                    // 0.1 ms, in ns
constexpr std::size_t kBins = 30'000'000'000ull / kBin;    // up to 30 s
constexpr std::size_t kFirst = 50;                         // 5 ms: needs bins on both sides
constexpr std::size_t kSide = 100;                         // background bins on each side

struct Spike {
    std::size_t peak, from, to;  // bins; to is one past the end
    double background;           // typical count of the bins around it
    double excess;               // orders above the background
};

// Calls on_message for each message and on_withdrawn(stock locate, lifetime)
// for each withdrawn order. A replaced order is the same order.
template <class OnMessage, class OnWithdrawn>
bool walk(const char* path, std::uint64_t& orders, OnMessage on_message, OnWithdrawn on_withdrawn) {
    std::FILE* f = std::fopen(path, "rb");
    if (f == nullptr) { std::perror(path); return false; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
    itch::LifetimeTracker tracker(8'000'000);
    itch::MessageReader reader(f);
    std::uint64_t replaced = 0, malformed = 0;
    while (const auto next = reader.next()) {
        const itch::Bytes m = *next;
        on_message(m);
        std::optional<itch::EndedOrder> ended;
        bool decoded = false;
        switch (m[0]) {
            case 'A': case 'F':
                if (const auto a = itch::parse_add_order(m)) { decoded = true; tracker.add(*a); }
                break;
            case 'E': case 'C':
                if (const auto e = itch::parse_order_executed(m)) { decoded = true; ended = tracker.execute(*e); }
                break;
            case 'X':
                if (const auto x = itch::parse_order_cancel(m)) { decoded = true; ended = tracker.cancel(*x); }
                break;
            case 'D':
                if (const auto d = itch::parse_order_delete(m)) { decoded = true; ended = tracker.remove(*d); }
                break;
            case 'U':
                if (const auto u = itch::parse_order_replace(m)) { decoded = true; ended = tracker.replace(*u); }
                break;
            default: continue;
        }
        if (!decoded) { ++malformed; }
        if (!ended) { continue; }
        if (ended->how == itch::End::Replaced) { ++replaced; continue; }
        if (ended->how == itch::End::Executed) { continue; }
        on_withdrawn(static_cast<std::size_t>(itch::read_be<2>(m.data() + 1)),
                     ended->death - ended->first_birth);
    }
    std::fclose(f);
    orders = tracker.born() - replaced;
    if (tracker.errors().total() != 0 || malformed != 0 || tracker.live() != 0 ||
        reader.end() != itch::ReadEnd::Clean) {
        std::fprintf(stderr, "error: bad or incomplete input, no results written\n");
        return false;
    }
    return true;
}

// Timers drift, so what counts as "next to" a peak grows with the lifetime:
// 0.1% of it, and never less than the given number of bins.
std::size_t reach(std::size_t bin, std::size_t least) { return std::max(least, bin / 1000); }

// The higher of the medians on the two sides, so that a falling slope is not
// mistaken for a spike.
double background(const std::vector<std::uint64_t>& count, std::size_t at) {
    const std::size_t gap = reach(at, 10);
    std::vector<std::uint64_t> left, right;
    for (std::size_t d = gap + 1; d <= gap + kSide; ++d) {
        if (at >= d) { left.push_back(count[at - d]); }
        if (at + d < kBins) { right.push_back(count[at + d]); }
    }
    const auto median = [](std::vector<std::uint64_t>& v) {
        if (v.empty()) { return 0.0; }
        const auto mid = v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2);
        std::nth_element(v.begin(), mid, v.end());
        return static_cast<double>(*mid);
    };
    return std::max(median(left), median(right));
}

std::vector<Spike> find_spikes(const std::vector<std::uint64_t>& count) {
    std::vector<Spike> found;
    for (std::size_t i = kFirst; i < kBins;) {
        const double b = background(count, i);
        const auto high = [&](std::size_t j) {
            const double c = static_cast<double>(count[j]);
            return c > 2 * b && c > b + 10 * std::sqrt(b + 1);
        };
        if (!high(i)) { ++i; continue; }
        // Extend to the last high bin; short dips do not split a spike.
        Spike s{i, i, i + 1, b, 0};
        for (std::size_t j = i; j < kBins && j < s.to + reach(i, 2); ++j) {
            if (high(j)) { s.to = j + 1; }
            if (count[j] > count[s.peak]) { s.peak = j; }
        }
        for (std::size_t j = s.from; j < s.to; ++j) { s.excess += static_cast<double>(count[j]) - b; }
        found.push_back(s);
        i = s.to;
    }
    std::sort(found.begin(), found.end(),
              [](const Spike& a, const Spike& b) { return a.excess > b.excess; });
    return found;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]);
        return 1;
    }
    std::vector<std::uint64_t> count(kBins);
    std::vector<std::string> symbol(1 << 16);
    std::uint64_t orders = 0;
    const bool ok = walk(argv[1], orders,
        [&](itch::Bytes m) {
            if (m[0] == 'R' && m.size() == 39) {  // Stock Directory
                std::string s(reinterpret_cast<const char*>(m.data()) + 11, 8);
                s.erase(s.find_last_not_of(' ') + 1);
                symbol[static_cast<std::size_t>(itch::read_be<2>(m.data() + 1))] = s;
            }
        },
        [&](std::size_t, std::uint64_t life) {
            if (life / kBin < kBins) { ++count[life / kBin]; }
        });
    if (!ok) { return 1; }

    std::vector<Spike> spikes = find_spikes(count);
    const std::size_t total_found = spikes.size();
    // A peak bin touches a whole millisecond if it ends in .9 or .0: 2 of 10 bins.
    const auto whole_ms = std::count_if(spikes.begin(), spikes.end(),
        [](const Spike& s) { return s.peak % 10 == 0 || s.peak % 10 == 9; });
    if (spikes.size() > 20) { spikes.resize(20); }

    std::vector<std::vector<std::uint64_t>> by_stock(spikes.size(), std::vector<std::uint64_t>(1 << 16));
    std::vector<int> spike_of(kBins, -1);
    for (std::size_t k = 0; k < spikes.size(); ++k) {
        for (std::size_t j = spikes[k].from; j < spikes[k].to; ++j) { spike_of[j] = static_cast<int>(k); }
    }
    std::uint64_t again = 0;
    if (!walk(argv[1], again, [](itch::Bytes) {},
              [&](std::size_t stock, std::uint64_t life) {
                  if (life / kBin >= kBins) { return; }
                  const int k = spike_of[life / kBin];
                  if (k >= 0) { ++by_stock[static_cast<std::size_t>(k)][stock]; }
              })) { return 1; }

    std::printf("%llu orders, %zu spikes found\n", static_cast<unsigned long long>(orders), total_found);
    std::printf("%lld of them peak at a whole millisecond; chance alone would give about %.0f\n\n",
                static_cast<long long>(whole_ms), 0.2 * static_cast<double>(total_found));
    std::printf("%-23s %9s %9s %7s %8s  %s\n", "peak bin (ms)", "width ms", "x backgr", "excess",
                "stocks", "largest stocks, share of the spike");
    for (std::size_t k = 0; k < spikes.size(); ++k) {
        const Spike& s = spikes[k];
        std::vector<std::pair<std::uint64_t, std::size_t>> top;
        std::uint64_t in_spike = 0;
        for (std::size_t j = 0; j < by_stock[k].size(); ++j) {
            if (by_stock[k][j] != 0) { top.push_back({by_stock[k][j], j}); in_spike += by_stock[k][j]; }
        }
        std::sort(top.rbegin(), top.rend());
        std::printf("%10.1f to %-9.1f %9.1f %9.1f %6.2f%% %8zu ",
                    static_cast<double>(s.peak) / 10, static_cast<double>(s.peak + 1) / 10,
                    static_cast<double>(s.to - s.from) / 10,
                    static_cast<double>(count[s.peak]) / std::max(1.0, s.background),
                    100 * s.excess / static_cast<double>(orders), top.size());
        for (std::size_t j = 0; j < top.size() && j < 3; ++j) {
            const std::string& name = symbol[top[j].second];
            std::printf(" %s %.0f%%", name.empty() ? "?" : name.c_str(),
                        100 * static_cast<double>(top[j].first) / static_cast<double>(in_spike));
        }
        std::printf("\n");
    }
    return 0;
}
