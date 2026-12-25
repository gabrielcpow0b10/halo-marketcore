// itch_count.cpp: first pass over a NASDAQ TotalView-ITCH 5.0 file.
// Reads the BinaryFILE format from stdin: each message is preceded by a
// 2-byte big-endian length, and its first byte is the message type.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

int main() {
    std::setvbuf(stdin, nullptr, _IOFBF, 1 << 20);

    std::array<std::uint64_t, 256> counts{};
    std::uint64_t total = 0;
    std::vector<unsigned char> msg(1 << 16);
    unsigned char hdr[2];
    bool truncated = false;

    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        const std::size_t got = std::fread(hdr, 1, 2, stdin);
        if (got != 2) { truncated = got != 0; break; }
        const std::size_t len = (static_cast<std::size_t>(hdr[0]) << 8) | hdr[1];
        if (len == 0) {
            continue;
        }
        if (std::fread(msg.data(), 1, len, stdin) != len) {
            truncated = true;
            break;
        }
        ++counts[msg[0]];
        ++total;
    }
    if (std::ferror(stdin)) { std::perror("fread"); return 1; }
    const double secs = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();

    for (int t = 0; t < 256; ++t) {
        if (counts[t] != 0) {
            std::printf("%c  %12llu\n", t, static_cast<unsigned long long>(counts[t]));
        }
    }
    std::printf("total  %llu messages in %.2f s (%.1f M msg/s)\n",
                static_cast<unsigned long long>(total), secs, total / secs / 1e6);
    if (truncated) {
        std::fprintf(stderr, "error: input ended inside a message\n");
        return 1;
    }
    return 0;
}
