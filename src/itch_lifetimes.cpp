// itch_lifetimes.cpp: how long do orders live? Follows every order of the day,
// checks that every birth is accounted for, and prints how many ended quickly.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
#include "itch/lifetime_tracker.hpp"
#include "itch/message_reader.hpp"

namespace {

struct Limit { const char* name; std::uint64_t ns; };
constexpr std::array<Limit, 8> kLimits{{
    {"10 us", 10'000}, {"100 us", 100'000}, {"1 ms", 1'000'000}, {"10 ms", 10'000'000},
    {"100 ms", 100'000'000}, {"1 s", 1'000'000'000}, {"2 s", 2'000'000'000},
    {"1 min", 60'000'000'000},
}};

// How many orders ended within each limit, split by how they ended.
struct Table {
    std::array<std::uint64_t, kLimits.size()> withdrawn{};
    std::array<std::uint64_t, kLimits.size()> executed{};

    void count(std::uint64_t life, bool was_executed) {
        for (std::size_t i = 0; i < kLimits.size(); ++i) {
            if (life < kLimits[i].ns) { ++(was_executed ? executed : withdrawn)[i]; }
        }
    }
    void print(const char* title, std::uint64_t orders) const {
        const double pct = 100.0 / static_cast<double>(orders);
        std::printf("\n%s (%llu orders)\n", title, static_cast<unsigned long long>(orders));
        std::printf("%-10s %12s %12s %12s\n", "less than", "withdrawn", "executed", "total");
        for (std::size_t i = 0; i < kLimits.size(); ++i) {
            const double w = static_cast<double>(withdrawn[i]) * pct;
            const double e = static_cast<double>(executed[i]) * pct;
            std::printf("%-10s %11.2f%% %11.2f%% %11.2f%%\n", kLimits[i].name, w, e, w + e);
        }
    }
};

unsigned long long ull(std::uint64_t v) { return v; }

// Lifetimes in bins of equal width on a log scale: one bin below 1 us, then
// 20 per factor of ten, up to 10^14 ns (longer than a day).
class Histogram {
public:
    Histogram() {
        edges_.push_back(0);
        for (int i = 0; i <= 220; ++i) {
            edges_.push_back(static_cast<std::uint64_t>(std::llround(std::pow(10.0, 3 + i / 20.0))));
        }
        withdrawn_.resize(edges_.size() - 1);
        executed_.resize(edges_.size() - 1);
    }
    void count(std::uint64_t life, bool was_executed) {
        const auto it = std::upper_bound(edges_.begin(), edges_.end() - 1, life);
        const auto bin = static_cast<std::size_t>(it - edges_.begin()) - 1;
        ++(was_executed ? executed_ : withdrawn_)[bin];
    }
    bool write_csv(const char* path) const {
        std::FILE* out = std::fopen(path, "w");
        if (out == nullptr) { return false; }
        std::fprintf(out, "from_ns,to_ns,withdrawn,executed\n");
        for (std::size_t i = 0; i < withdrawn_.size(); ++i) {
            std::fprintf(out, "%llu,%llu,%llu,%llu\n", ull(edges_[i]), ull(edges_[i + 1]),
                         ull(withdrawn_[i]), ull(executed_[i]));
        }
        return std::fclose(out) == 0;
    }

private:
    std::vector<std::uint64_t> edges_, withdrawn_, executed_;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) {
        std::fprintf(stderr, "usage: %s <itch-file> [histogram.csv]\n", argv[0]);
        return 1;
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (f == nullptr) { std::perror("fopen"); return 1; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);

    itch::LifetimeTracker tracker(8'000'000);
    std::array<std::uint64_t, 4> ends{};
    std::size_t peak = 0;
    Table by_ref;    // every reference is an order; a replace ends it
    Table by_chain;  // a replaced order is still the same order
    Histogram histogram;  // same definition as by_chain

    std::uint64_t malformed = 0;  // an order message of the wrong size
    itch::MessageReader reader(f);
    while (const auto next = reader.next()) {
        const itch::Bytes m = *next;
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
            default: continue;  // not about an order
        }
        if (!decoded) { ++malformed; }
        if (tracker.live() > peak) { peak = tracker.live(); }
        if (!ended) { continue; }
        ++ends[static_cast<std::size_t>(ended->how)];
        const bool executed = ended->how == itch::End::Executed;
        by_ref.count(ended->death - ended->birth, executed);
        if (ended->how != itch::End::Replaced) {
            by_chain.count(ended->death - ended->first_birth, executed);
            histogram.count(ended->death - ended->first_birth, executed);
        }
    }
    std::fclose(f);

    const std::uint64_t replaces = ends[static_cast<std::size_t>(itch::End::Replaced)];
    const std::uint64_t total = ends[0] + ends[1] + ends[2] + ends[3] + tracker.live();
    const auto& err = tracker.errors();
    std::printf("born               %12llu\n", ull(tracker.born()));
    std::printf("  executed         %12llu\n", ull(ends[0]));
    std::printf("  cancelled        %12llu\n", ull(ends[1]));
    std::printf("  deleted          %12llu\n", ull(ends[2]));
    std::printf("  replaced         %12llu\n", ull(ends[3]));
    std::printf("  alive at the end %12llu\n", ull(tracker.live()));
    std::printf("most alive at once %12llu\n", ull(peak));
    std::printf("errors: %llu unknown, %llu duplicate, %llu too many shares, "
                "%llu out of order, %llu malformed\n",
                ull(err.unknown_ref), ull(err.duplicate_ref), ull(err.too_many_shares),
                ull(err.out_of_order), ull(malformed));
    std::printf("input: %s\n", itch::describe(reader.end()));
    const bool ok = total == tracker.born() && err.total() == 0 && malformed == 0;
    std::printf("accounting: %s\n", ok ? "OK" : "DOES NOT ADD UP");
    if (!ok || tracker.live() != 0 || reader.end() != itch::ReadEnd::Clean) {
        std::fprintf(stderr, "error: bad or incomplete input, no results written\n");
        return 1;
    }
    if (tracker.born() == replaces) { return 0; }

    by_ref.print("Each reference is an order", tracker.born());
    by_chain.print("A replaced order is the same order", tracker.born() - replaces);
    if (argc == 3) {
        if (!histogram.write_csv(argv[2])) { std::perror(argv[2]); return 1; }
        std::printf("\nhistogram written to %s\n", argv[2]);
    }
    return 0;
}
