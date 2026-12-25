#include <gtest/gtest.h>
#include <string>
#include "itch/message_reader.hpp"

namespace {

using itch::MessageReader;
using itch::ReadEnd;

struct Result { int messages; ReadEnd end; };

Result read_all(const std::string& bytes) {
    std::FILE* f = std::tmpfile();
    if (f == nullptr) { ADD_FAILURE() << "tmpfile failed"; return {-1, ReadEnd::IoError}; }
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::rewind(f);
    MessageReader r(f);
    int n = 0;
    while (r.next()) { ++n; }
    std::fclose(f);
    return {n, r.end()};
}

const std::string kTwo("\0\3Sab\0\1D", 8);  // a 3-byte message, then a 1-byte one

TEST(MessageReader, CleanEnd) {
    const auto r = read_all(kTwo);
    EXPECT_EQ(r.messages, 2);
    EXPECT_EQ(r.end, ReadEnd::Clean);
}

TEST(MessageReader, EmptyInputIsClean) {
    const auto r = read_all("");
    EXPECT_EQ(r.messages, 0);
    EXPECT_EQ(r.end, ReadEnd::Clean);
}

TEST(MessageReader, CutInsideMessage) {
    const auto r = read_all(kTwo.substr(0, 4));
    EXPECT_EQ(r.messages, 0);
    EXPECT_EQ(r.end, ReadEnd::Truncated);
}

TEST(MessageReader, CutInsideHeader) {
    const auto r = read_all(kTwo + std::string(1, '\0'));
    EXPECT_EQ(r.messages, 2);
    EXPECT_EQ(r.end, ReadEnd::Truncated);
}

}  // namespace
