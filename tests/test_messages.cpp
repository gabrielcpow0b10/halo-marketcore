#include <gtest/gtest.h>
#include <array>
#include "itch/messages.hpp"

namespace {

// Hand-built message: buy 100 AAPL at $163.2500, 09:30:00.000000001.
constexpr std::array<unsigned char, 36> kAdd = {
    'A',
    0x00, 0x0D,                                      // locate = 13
    0x00, 0x00,                                      // tracking number
    0x1F, 0x1A, 0xCE, 0xD9, 0xF0, 0x01,              // 34,200 s + 1 ns
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,  // order ref = 256
    'B',
    0x00, 0x00, 0x00, 0x64,                          // 100 shares
    'A', 'A', 'P', 'L', ' ', ' ', ' ', ' ',
    0x00, 0x18, 0xE8, 0xF4,                          // 1,632,500 = $163.2500
};

TEST(ReadBe, BuildsBigEndianIntegers) {
    const unsigned char b[] = {0x00, 0x00, 0x01, 0x00};
    EXPECT_EQ(itch::read_be<4>(b), 256u);
}

TEST(AddOrder, DecodesEveryField) {
    const auto m = itch::parse_add_order(kAdd);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->locate, 13);
    EXPECT_EQ(m->timestamp, 34'200'000'000'001u);
    EXPECT_EQ(m->order_ref, 256u);
    EXPECT_EQ(m->side, 'B');
    EXPECT_EQ(m->shares, 100u);
    EXPECT_EQ(m->stock, "AAPL");
    EXPECT_EQ(m->price, 1'632'500u);
}

TEST(AddOrder, RejectsMalformedMessages) {
    auto bad = kAdd;
    EXPECT_FALSE(itch::parse_add_order({kAdd.data(), 35}).has_value());
    bad[0] = 'D';
    EXPECT_FALSE(itch::parse_add_order(bad).has_value());
    bad = kAdd;
    bad[19] = 'X';
    EXPECT_FALSE(itch::parse_add_order(bad).has_value());
    bad = kAdd;
    bad[23] = 0;  // no shares
    EXPECT_FALSE(itch::parse_add_order(bad).has_value());
}

}  // namespace
