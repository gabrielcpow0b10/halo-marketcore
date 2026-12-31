// trading_status.hpp: which stocks are open for trading right now? A stopped
// stock still takes orders, so its buyers and sellers may cross. An auction
// opens it again, but the feed removes the orders that it matched one by one, so
// the book is still crossed for a while. It counts as open once it is not.
#pragma once
#include <vector>
#include "itch/messages.hpp"

namespace itch {

class TradingStatus {
public:
    TradingStatus() : stocks_(1 << 16, State::Open) {}

    // A Stock Trading Action ('H'): halted, paused, quotes only or trading.
    void on_action(std::uint16_t locate, char action) {
        State& s = stocks_[locate];
        if (action != 'T') { s = State::Stopped; } else if (s == State::Stopped) { s = State::Reopening; }
    }
    // Call after every change to the book of a stock.
    void on_book(std::uint16_t locate, bool crossed) {
        State& s = stocks_[locate];
        if (s == State::Reopening && !crossed) { s = State::Open; }
    }
    bool open(std::uint16_t locate) const { return stocks_[locate] == State::Open; }

private:
    enum class State : unsigned char { Open, Stopped, Reopening };
    std::vector<State> stocks_;  // by locate
};

}  // namespace itch
