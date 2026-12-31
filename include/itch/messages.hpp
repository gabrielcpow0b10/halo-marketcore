// messages.hpp: decoding of NASDAQ TotalView-ITCH 5.0 messages.
// All integers on the wire are big-endian and unaligned, so they are built
// byte by byte: no out-of-bounds reads, no dependence on the host byte order.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace itch {

using Bytes = std::span<const unsigned char>;

// Reads N big-endian bytes starting at p. N = 6 covers ITCH timestamps.
template <std::size_t N>
constexpr std::uint64_t read_be(const unsigned char* p) {
    static_assert(N >= 1 && N <= 8);
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < N; ++i) {
        v = (v << 8) | p[i];
    }
    return v;
}

struct AddOrder {
    static constexpr std::size_t kSize = 36;
    std::uint16_t locate;      // per-day stock id
    std::uint64_t timestamp;   // nanoseconds since midnight
    std::uint64_t order_ref;   // unique order id for the day
    char side;                 // 'B' or 'S'
    std::uint32_t shares;
    std::string_view stock;    // trailing spaces removed; points into the buffer
    std::uint32_t price;       // fixed point: 1 unit = $0.0001
};

// Returns nullopt if the message is not a well-formed Add Order ('A' or 'F').
inline std::optional<AddOrder> parse_add_order(Bytes m) {
    const bool a = m.size() == AddOrder::kSize && m[0] == 'A';
    const bool f = m.size() == AddOrder::kSize + 4 && m[0] == 'F';  // adds a firm id
    if (!a && !f) { return std::nullopt; }
    if (m[19] != 'B' && m[19] != 'S') { return std::nullopt; }
    const unsigned char* p = m.data();
    if (read_be<4>(p + 20) == 0) { return std::nullopt; }  // an order for no shares
    std::string_view stock(reinterpret_cast<const char*>(p + 24), 8);
    stock = stock.substr(0, stock.find_last_not_of(' ') + 1);
    return AddOrder{
        static_cast<std::uint16_t>(read_be<2>(p + 1)),
        read_be<6>(p + 5),
        read_be<8>(p + 11),
        static_cast<char>(p[19]),
        static_cast<std::uint32_t>(read_be<4>(p + 20)),
        stock,
        static_cast<std::uint32_t>(read_be<4>(p + 32)),
    };
}

}  // namespace itch
