#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "itch/message_reader.hpp"

namespace {

using itch::MessageReader;
using itch::ReadEnd;

struct Result { int messages; ReadEnd end; std::string text; };

Result read_all(const std::string& bytes, std::size_t chunk = 1 << 20) {
    std::FILE* f = std::tmpfile();
    if (f == nullptr) { ADD_FAILURE() << "tmpfile failed"; return {-1, ReadEnd::IoError, ""}; }
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::rewind(f);
    MessageReader r(f, chunk);
    std::string text;
    int n = 0;
    while (const auto m = r.next()) {
        text += std::string(m->begin(), m->end()) + '|';
        ++n;
    }
    std::fclose(f);
    return {n, r.end(), text};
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

TEST(MessageReader, EmptyMessagesAreSkipped) {
    const auto r = read_all(std::string(2, '\0') + kTwo + std::string(4, '\0'));
    EXPECT_EQ(r.text, "Sab|D|");
    EXPECT_EQ(r.end, ReadEnd::Clean);
}

TEST(MessageReader, TheSizeOfTheChunksDoesNotMatter) {
    // Messages of 0 to 9 bytes. Every cut of the file, read in chunks of every size.
    std::string file;
    std::vector<std::string> expected{""};  // the text after each number of whole messages
    std::vector<std::size_t> ends{0};       // and where the last of them ends
    for (std::size_t len = 0; len < 10; ++len) {
        const std::string message(len, static_cast<char>('a' + len));
        file += std::string{'\0', static_cast<char>(len)} + message;
        expected.push_back(expected.back() + (len == 0 ? "" : message + '|'));
        ends.push_back(file.size());
    }
    for (std::size_t cut = 0; cut <= file.size(); ++cut) {
        std::size_t whole = 0;
        while (whole + 1 < ends.size() && ends[whole + 1] <= cut) { ++whole; }
        for (std::size_t chunk = 1; chunk <= file.size() + 1; ++chunk) {
            const auto r = read_all(file.substr(0, cut), chunk);
            ASSERT_EQ(r.text, expected[whole]) << "cut at " << cut << ", chunks of " << chunk;
            ASSERT_EQ(r.end, ends[whole] == cut ? ReadEnd::Clean : ReadEnd::Truncated)
                << "cut at " << cut << ", chunks of " << chunk;
        }
    }
}

TEST(MessageReader, TheLongestMessage) {
    const std::string longest(0xFFFF, 'x');
    const std::string file = kTwo + "\xFF\xFF" + longest + kTwo;
    for (const std::size_t chunk : {1000u, 65'536u, 65'537u, 1u << 20}) {
        const auto r = read_all(file, chunk);
        EXPECT_EQ(r.text, "Sab|D|" + longest + "|Sab|D|") << "chunks of " << chunk;
        EXPECT_EQ(r.end, ReadEnd::Clean);
    }
}

TEST(MessageReader, ReadError) {
    std::FILE* f = std::fopen("/", "rb");  // a folder opens but cannot be read
    if (f == nullptr) { GTEST_SKIP() << "cannot open a folder here"; }
    MessageReader r(f);
    EXPECT_FALSE(r.next());
    EXPECT_EQ(r.end(), ReadEnd::IoError);
    std::fclose(f);
}

}  // namespace
