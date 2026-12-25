// itch_count_chunked.cpp: same count, but reads the file with large read()
// calls and parses messages from memory. A message cut at the end of a chunk
// is moved to the front of the buffer before the next read.
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]);
        return 1;
    }
    const int fd = open(argv[1], O_RDONLY);
    if (fd < 0) { std::perror("open"); return 1; }

    constexpr std::size_t kChunk = 8u << 20;              // 8 MiB per read()
    constexpr std::size_t kMaxCarry = 2 + 0xFFFF;         // largest partial message
    std::vector<unsigned char> buf(kChunk + kMaxCarry);
    std::size_t have = 0;                                 // valid bytes in buf

    std::array<std::uint64_t, 256> counts{};
    std::uint64_t total = 0;

    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        const ssize_t n = read(fd, buf.data() + have, kChunk);
        if (n < 0 && errno == EINTR) { continue; }
        if (n < 0) { std::perror("read"); return 1; }
        if (n == 0) { break; }
        have += static_cast<std::size_t>(n);

        std::size_t pos = 0;
        while (have - pos >= 2) {
            const std::size_t len =
                (static_cast<std::size_t>(buf[pos]) << 8) | buf[pos + 1];
            if (have - pos - 2 < len) { break; }          // rest is in the next chunk
            if (len != 0) {
                ++counts[buf[pos + 2]];
                ++total;
            }
            pos += 2 + len;
        }
        std::memmove(buf.data(), buf.data() + pos, have - pos);
        have -= pos;
    }
    const bool truncated = have != 0;
    const double secs = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    close(fd);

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
