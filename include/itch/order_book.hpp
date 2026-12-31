// order_book.hpp: rebuilds the displayed order book of every stock.
// Each price keeps its orders in the sequence they arrived, so the book also
// knows which order is first in line.
#pragma once
#include <functional>
#include <map>
#include <unordered_map>
#include <vector>
#include "itch/order_events.hpp"

namespace itch {

struct RestingOrder {
    std::uint32_t price;
    std::uint32_t shares;
    std::uint16_t locate;
    bool buy;
    std::uint64_t arrival = 0;       // 1 for the first order of the day, then 2, 3...
    std::uint64_t time = 0;          // when it arrived
    RestingOrder* ahead = nullptr;   // next to be executed before this one
    RestingOrder* behind = nullptr;
};

struct Level {                       // all orders waiting at one price
    std::uint64_t shares = 0;
    std::uint32_t orders = 0;
    RestingOrder* first = nullptr;
    RestingOrder* last = nullptr;
};

struct Book {                        // the best price of each side comes first
    std::map<std::uint32_t, Level, std::greater<>> bids;
    std::map<std::uint32_t, Level> asks;

    bool two_sided() const { return !bids.empty() && !asks.empty(); }
    // Only valid when two_sided(). Zero or negative if the book is locked or crossed.
    std::int64_t spread() const {
        return std::int64_t{asks.begin()->first} - std::int64_t{bids.begin()->first};
    }
};

// Where an order stood when it was executed.
struct Execution {
    std::uint16_t locate;
    bool buy;
    std::uint32_t price;
    std::uint64_t arrival;
    bool best_price;     // no better price was waiting on its side
    bool first_in_line;  // no earlier order was waiting at its price
    std::uint32_t shares;
};

class Market {
public:
    struct Errors {
        std::uint64_t unknown_ref = 0;      // event for an order never seen
        std::uint64_t duplicate_ref = 0;    // two births with the same reference
        std::uint64_t too_many_shares = 0;  // removed more shares than were left
        std::uint64_t out_of_order = 0;     // event earlier than the one before it

        std::uint64_t total() const { return unknown_ref + duplicate_ref + too_many_shares + out_of_order; }
    };

    explicit Market(std::size_t expected_live = 0) : books_(1 << 16) { orders_.reserve(expected_live); }
    Market(const Market&) = delete;  // the levels point into orders_
    Market& operator=(const Market&) = delete;

    // A bad event is counted in errors() and changes nothing else.
    void add(const AddOrder& a) {
        if (!in_order(a.timestamp)) { return; }
        insert(a.timestamp, a.order_ref, a.price, a.shares, a.locate, a.side == 'B');
    }

    std::optional<Execution> execute(const OrderExecuted& e) {
        if (!in_order(e.timestamp)) { return std::nullopt; }
        const auto it = find(e.order_ref, e.shares);
        if (it == orders_.end()) { return std::nullopt; }
        const RestingOrder& o = it->second;
        const Book& b = books_[o.locate];
        const std::uint32_t best = o.buy ? b.bids.begin()->first : b.asks.begin()->first;
        const Execution result{o.locate, o.buy, o.price, o.arrival, o.price == best, o.ahead == nullptr,
                               e.shares};
        take(it, e.shares);
        return result;
    }
    void cancel(const OrderCancel& x) {
        if (!in_order(x.timestamp)) { return; }
        const auto it = find(x.order_ref, x.shares);
        if (it != orders_.end()) { take(it, x.shares); }
    }
    void remove(const OrderDelete& d) {
        if (!in_order(d.timestamp)) { return; }
        const auto it = find(d.order_ref, 0);
        if (it != orders_.end()) { take(it, it->second.shares); }
    }
    // The new order goes to the back of the line, even at the same price.
    void replace(const OrderReplace& u) {
        if (!in_order(u.timestamp)) { return; }
        if (orders_.contains(u.new_ref)) { ++errors_.duplicate_ref; return; }
        const auto it = find(u.old_ref, 0);
        if (it == orders_.end()) { return; }
        const std::uint16_t locate = it->second.locate;
        const bool buy = it->second.buy;
        take(it, it->second.shares);
        insert(u.timestamp, u.new_ref, u.price, u.shares, locate, buy);
    }

    // A waiting order, or nullptr. Valid until the next change to the market.
    const RestingOrder* order(std::uint64_t ref) const {
        const auto it = orders_.find(ref);
        return it == orders_.end() ? nullptr : &it->second;
    }

    const Book& book(std::uint16_t locate) const { return books_[locate]; }
    std::uint64_t arrivals() const { return arrivals_; }  // orders added so far
    std::size_t live() const { return orders_.size(); }
    const Errors& errors() const { return errors_; }

private:
    using Orders = std::unordered_map<std::uint64_t, RestingOrder>;

    bool in_order(std::uint64_t time) {
        if (time < now_) { ++errors_.out_of_order; return false; }
        now_ = time;
        return true;
    }

    Orders::iterator find(std::uint64_t ref, std::uint32_t shares) {
        const auto it = orders_.find(ref);
        if (it == orders_.end()) { ++errors_.unknown_ref; return it; }
        if (shares > it->second.shares) { ++errors_.too_many_shares; return orders_.end(); }
        return it;
    }

    void insert(std::uint64_t time, std::uint64_t ref, std::uint32_t price, std::uint32_t shares,
                std::uint16_t locate, bool buy) {
        const auto [it, is_new] = orders_.try_emplace(ref, RestingOrder{price, shares, locate, buy});
        if (!is_new) { ++errors_.duplicate_ref; return; }
        RestingOrder& o = it->second;
        Level& level = buy ? books_[locate].bids[price] : books_[locate].asks[price];
        o.arrival = ++arrivals_;
        o.time = time;
        o.ahead = level.last;
        (level.last ? level.last->behind : level.first) = &o;
        level.last = &o;
        level.shares += shares;
        ++level.orders;
    }

    // Removes shares. The order leaves the line when none are left, and the
    // price leaves the book when nobody is waiting there.
    void take(Orders::iterator it, std::uint32_t shares) {
        RestingOrder& o = it->second;
        Book& b = books_[o.locate];
        o.buy ? take(b.bids, o, shares) : take(b.asks, o, shares);
        if (o.shares == 0) { orders_.erase(it); }
    }

    template <class Side>
    static void take(Side& side, RestingOrder& o, std::uint32_t shares) {
        const auto at = side.find(o.price);
        Level& level = at->second;
        level.shares -= shares;
        o.shares -= shares;
        if (o.shares != 0) { return; }
        (o.ahead ? o.ahead->behind : level.first) = o.behind;
        (o.behind ? o.behind->ahead : level.last) = o.ahead;
        if (--level.orders == 0) { side.erase(at); }
    }

    Orders orders_;            // its elements never move in memory
    std::vector<Book> books_;  // one per stock locate
    std::uint64_t arrivals_ = 0;
    std::uint64_t now_ = 0;    // time of the last event
    Errors errors_;
};

}  // namespace itch
