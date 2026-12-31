// order_events.hpp: messages that change an order already in the book.
// They carry no symbol: the order reference says which order they mean.
#pragma once
#include "itch/messages.hpp"

namespace itch {

struct OrderExecuted {              // 'E', and 'C' when the price differs
    std::uint64_t timestamp;
    std::uint64_t order_ref;
    std::uint32_t shares;
};

struct OrderCancel {                // 'X': part of the order is removed
    std::uint64_t timestamp;
    std::uint64_t order_ref;
    std::uint32_t shares;
};

struct OrderDelete {                // 'D': the whole order is removed
    std::uint64_t timestamp;
    std::uint64_t order_ref;
};

struct OrderReplace {               // 'U': old order dies, a new one is born
    std::uint64_t timestamp;
    std::uint64_t old_ref;
    std::uint64_t new_ref;
    std::uint32_t shares;
    std::uint32_t price;            // fixed point: 1 unit = $0.0001
};

inline std::uint32_t read_u32(const unsigned char* p) {
    return static_cast<std::uint32_t>(read_be<4>(p));
}

inline std::optional<OrderExecuted> parse_order_executed(Bytes m) {
    const bool e = m.size() == 31 && m[0] == 'E';
    const bool c = m.size() == 36 && m[0] == 'C';
    if (!e && !c) { return std::nullopt; }
    const unsigned char* p = m.data();
    return OrderExecuted{read_be<6>(p + 5), read_be<8>(p + 11), read_u32(p + 19)};
}

inline std::optional<OrderCancel> parse_order_cancel(Bytes m) {
    if (m.size() != 23 || m[0] != 'X') { return std::nullopt; }
    const unsigned char* p = m.data();
    return OrderCancel{read_be<6>(p + 5), read_be<8>(p + 11), read_u32(p + 19)};
}

inline std::optional<OrderDelete> parse_order_delete(Bytes m) {
    if (m.size() != 19 || m[0] != 'D') { return std::nullopt; }
    const unsigned char* p = m.data();
    return OrderDelete{read_be<6>(p + 5), read_be<8>(p + 11)};
}

inline std::optional<OrderReplace> parse_order_replace(Bytes m) {
    if (m.size() != 35 || m[0] != 'U') { return std::nullopt; }
    const unsigned char* p = m.data();
    if (read_u32(p + 27) == 0) { return std::nullopt; }  // an order for no shares
    return OrderReplace{read_be<6>(p + 5), read_be<8>(p + 11), read_be<8>(p + 19),
                        read_u32(p + 27), read_u32(p + 31)};
}

}  // namespace itch
