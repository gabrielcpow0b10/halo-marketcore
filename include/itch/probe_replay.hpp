// probe_replay.hpp: runs one day through the order book and any number of
// plans for imaginary orders. All plans see the same day in one pass.
#pragma once
#include <cstdio>
#include "itch/message_reader.hpp"
#include "itch/queue_probe.hpp"

namespace itch {

inline constexpr std::uint64_t kSecond = 1'000'000'000;
inline constexpr std::uint64_t kMinute = 60 * kSecond;
inline constexpr std::uint64_t kClose = 16 * 60 * kMinute;

// One minute in line, judged 10 s after a fill, spread of one cent. The first
// and last five minutes of the session are left out.
inline constexpr QueueProbes::Plan kOneMinutePlan{
    (9 * 60 + 35) * kMinute, (15 * 60 + 55) * kMinute, kMinute, 10 * kSecond, 100};

// Calls on_result(index of the plan, stock locate, result). Returns false, with
// a message on stderr, if the input is damaged; the results are then useless.
template <class OnResult>
bool replay(const char* path, const std::vector<QueueProbes::Plan>& plans, OnResult on_result) {
    std::FILE* f = std::fopen(path, "rb");
    if (f == nullptr) { std::perror(path); return false; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);

    Market market(8'000'000);
    std::vector<QueueProbes> probes;
    probes.reserve(plans.size());
    for (const auto& plan : plans) { probes.emplace_back(plan); }

    std::uint64_t malformed = 0;
    MessageReader reader(f);
    while (const auto next = reader.next()) {
        const Bytes m = *next;
        if (m.size() < 11) { ++malformed; continue; }  // too short to hold a time
        const auto locate = static_cast<std::uint16_t>(read_be<2>(m.data() + 1));
        const std::uint64_t now = read_be<6>(m.data() + 5);
        switch (m[0]) {
            case 'A': case 'F': case 'E': case 'C': case 'X': case 'D': case 'U': case 'P':
                for (std::size_t i = 0; now < kClose && i < probes.size(); ++i) {
                    probes[i].advance(now, locate, market,
                                      [&](const ProbeResult& r) { on_result(i, locate, r); });
                }
                break;
            default: continue;  // does not change or use a displayed book
        }
        bool decoded = false;
        switch (m[0]) {
            case 'A': case 'F':
                if (const auto a = parse_add_order(m)) {
                    decoded = true;
                    for (auto& p : probes) { p.on_add(now, a->locate, a->side == 'B', a->price); }
                    market.add(*a);
                }
                break;
            case 'E': case 'C':
                if (const auto e = parse_order_executed(m)) {
                    decoded = true;
                    const auto x = market.execute(*e);
                    if (x && m[0] == 'E') {  // 'C' has its own price
                        for (auto& p : probes) { p.on_execution(now, *x, market); }
                    }
                }
                break;
            case 'X':
                if (const auto x = parse_order_cancel(m)) {
                    decoded = true;
                    if (const auto* o = market.order(x->order_ref)) {
                        for (auto& p : probes) { p.on_withdrawal(now, *o, x->shares); }
                    }
                    market.cancel(*x);
                }
                break;
            case 'D':
                if (const auto d = parse_order_delete(m)) {
                    decoded = true;
                    if (const auto* o = market.order(d->order_ref)) {
                        for (auto& p : probes) { p.on_withdrawal(now, *o, o->shares); }
                    }
                    market.remove(*d);
                }
                break;
            case 'U':
                if (const auto u = parse_order_replace(m)) {
                    decoded = true;
                    if (const auto* o = market.order(u->old_ref)) {
                        for (auto& p : probes) {
                            p.on_withdrawal(now, *o, o->shares);
                            p.on_add(now, o->locate, o->buy, u->price);
                        }
                    }
                    market.replace(*u);
                }
                break;
            case 'P':  // trade with a hidden order; the price sits where it does in 'A'
                if (m.size() == 44) {
                    decoded = true;
                    for (auto& p : probes) { p.on_hidden_trade(now, locate, read_u32(m.data() + 32)); }
                }
                break;
        }
        if (!decoded) { ++malformed; }
    }
    std::fclose(f);
    if (market.errors().total() != 0 || malformed != 0 || reader.end() != ReadEnd::Clean) {
        std::fprintf(stderr, "error: bad or incomplete input, no results written\n");
        return false;
    }
    return true;
}

}  // namespace itch
