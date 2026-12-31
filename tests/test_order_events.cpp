#include <gtest/gtest.h>
#include <cstdint>
#include <vector>
#include "itch/order_events.hpp"

namespace {

using Buffer = std::vector<unsigned char>;

// Appends the lowest n bytes of v in big-endian order.
void put(Buffer& b, std::uint64_t v, int n) {
    for (int i = n - 1; i >= 0; --i) {
        b.push_back(static_cast<unsigned char>(v >> (8 * i)));
    }
}

constexpr std::uint64_t kTime = 34'200'000'000'001;  // 09:30:00.000000001
constexpr std::uint64_t kRef = 0x0102030405060708;   // every byte is different

// Fields shared by all order messages: type, locate, tracking, time, reference.
Buffer header(char type) {
    Buffer b{static_cast<unsigned char>(type)};
    put(b, 13, 2);
    put(b, 0, 2);
    put(b, kTime, 6);
    put(b, kRef, 8);
    return b;
}

TEST(OrderDelete, Decodes) {
    const auto m = itch::parse_order_delete(header('D'));
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->timestamp, kTime);
    EXPECT_EQ(m->order_ref, kRef);
}

TEST(OrderExecuted, DecodesBothForms) {
    Buffer e = header('E');
    put(e, 70, 4);          // shares
    put(e, 999, 8);         // match number
    Buffer c = header('C');
    put(c, 70, 4);
    put(c, 999, 8);
    put(c, 'Y', 1);         // printable
    put(c, 1'632'500, 4);   // price
    for (const auto& msg : {e, c}) {
        const auto m = itch::parse_order_executed(msg);
        ASSERT_TRUE(m.has_value());
        EXPECT_EQ(m->timestamp, kTime);
        EXPECT_EQ(m->order_ref, kRef);
        EXPECT_EQ(m->shares, 70u);
    }
}

TEST(OrderCancel, Decodes) {
    Buffer x = header('X');
    put(x, 30, 4);
    const auto m = itch::parse_order_cancel(x);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->timestamp, kTime);
    EXPECT_EQ(m->order_ref, kRef);
    EXPECT_EQ(m->shares, 30u);
}

TEST(OrderReplace, Decodes) {
    Buffer u = header('U');
    put(u, kRef + 1, 8);
    put(u, 200, 4);
    put(u, 1'632'600, 4);
    const auto m = itch::parse_order_replace(u);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->timestamp, kTime);
    EXPECT_EQ(m->old_ref, kRef);
    EXPECT_EQ(m->new_ref, kRef + 1);
    EXPECT_EQ(m->shares, 200u);
    EXPECT_EQ(m->price, 1'632'600u);
}

TEST(AddOrder, AcceptsAttributedForm) {
    Buffer f = header('F');
    put(f, 'S', 1);
    put(f, 100, 4);
    for (const char ch : {'M', 'S', 'F', 'T', ' ', ' ', ' ', ' '}) { put(f, ch, 1); }
    put(f, 1'050'000, 4);
    for (const char ch : {'A', 'B', 'C', 'D'}) { put(f, ch, 1); }  // firm id
    const auto m = itch::parse_add_order(f);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->order_ref, kRef);
    EXPECT_EQ(m->stock, "MSFT");
    EXPECT_EQ(m->price, 1'050'000u);
}

TEST(OrderEvents, RejectWrongSizeOrType) {
    Buffer d = header('D');
    d.pop_back();
    EXPECT_FALSE(itch::parse_order_delete(d).has_value());
    EXPECT_FALSE(itch::parse_order_cancel(header('D')).has_value());
    EXPECT_FALSE(itch::parse_order_executed(header('E')).has_value());
    EXPECT_FALSE(itch::parse_order_replace(header('U')).has_value());
}

TEST(OrderReplace, RejectsAnOrderForNoShares) {
    Buffer u = header('U');
    put(u, kRef + 1, 8);
    put(u, 0, 4);
    put(u, 1'632'600, 4);
    EXPECT_FALSE(itch::parse_order_replace(u).has_value());
}

}  // namespace
