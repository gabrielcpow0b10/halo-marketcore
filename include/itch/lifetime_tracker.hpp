// lifetime_tracker.hpp: follows every order from birth to death.
// A replace ('U') ends one reference and starts another, so each order keeps
// two birth times: its own, and that of the first order in its replace chain.
#pragma once
#include <unordered_map>
#include "itch/order_events.hpp"

namespace itch {

enum class End { Executed, Cancelled, Deleted, Replaced };

struct EndedOrder {
    std::uint64_t birth;        // when this reference appeared
    std::uint64_t first_birth;  // when the first order of the chain appeared
    std::uint64_t death;
    End how;
};

class LifetimeTracker {
public:
    struct Errors {
        std::uint64_t unknown_ref = 0;      // event for an order never seen
        std::uint64_t duplicate_ref = 0;    // two births with the same reference
        std::uint64_t too_many_shares = 0;  // removed more shares than were left
        std::uint64_t out_of_order = 0;     // event earlier than the order's birth

        std::uint64_t total() const {
            return unknown_ref + duplicate_ref + too_many_shares + out_of_order;
        }
    };

    explicit LifetimeTracker(std::size_t expected_live = 0) { live_.reserve(expected_live); }

    void add(const AddOrder& a) { insert(a.order_ref, {a.timestamp, a.timestamp, a.shares}); }

    // Each call returns the order if this event ended it. A bad event is
    // counted in errors() and changes nothing else.
    std::optional<EndedOrder> execute(const OrderExecuted& e) {
        return take(e.order_ref, e.shares, e.timestamp, End::Executed);
    }
    std::optional<EndedOrder> cancel(const OrderCancel& x) {
        return take(x.order_ref, x.shares, x.timestamp, End::Cancelled);
    }
    std::optional<EndedOrder> remove(const OrderDelete& d) {
        return finish(d.order_ref, d.timestamp, End::Deleted);
    }
    std::optional<EndedOrder> replace(const OrderReplace& u) {
        if (live_.contains(u.new_ref)) { ++errors_.duplicate_ref; return std::nullopt; }
        const auto old = finish(u.old_ref, u.timestamp, End::Replaced);
        if (old) { insert(u.new_ref, {u.timestamp, old->first_birth, u.shares}); }
        return old;
    }

    std::uint64_t born() const { return born_; }
    std::size_t live() const { return live_.size(); }
    const Errors& errors() const { return errors_; }

private:
    struct Order {
        std::uint64_t birth;
        std::uint64_t first_birth;
        std::uint32_t shares;
    };

    void insert(std::uint64_t ref, const Order& o) {
        if (live_.emplace(ref, o).second) { ++born_; } else { ++errors_.duplicate_ref; }
    }

    std::optional<EndedOrder> finish(std::uint64_t ref, std::uint64_t now, End how) {
        const auto it = live_.find(ref);
        if (it == live_.end()) { ++errors_.unknown_ref; return std::nullopt; }
        if (now < it->second.birth) { ++errors_.out_of_order; return std::nullopt; }
        const EndedOrder ended{it->second.birth, it->second.first_birth, now, how};
        live_.erase(it);
        return ended;
    }

    // Removes shares; the order ends when none are left.
    std::optional<EndedOrder> take(std::uint64_t ref, std::uint32_t shares,
                                   std::uint64_t now, End how) {
        const auto it = live_.find(ref);
        if (it == live_.end()) { ++errors_.unknown_ref; return std::nullopt; }
        if (now < it->second.birth) { ++errors_.out_of_order; return std::nullopt; }
        if (shares > it->second.shares) { ++errors_.too_many_shares; return std::nullopt; }
        it->second.shares -= shares;
        if (it->second.shares != 0) { return std::nullopt; }
        return finish(ref, now, how);
    }

    std::unordered_map<std::uint64_t, Order> live_;
    std::uint64_t born_ = 0;
    Errors errors_;
};

}  // namespace itch
