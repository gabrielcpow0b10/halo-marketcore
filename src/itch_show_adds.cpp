// itch_show_adds.cpp: prints the first Add Orders of one stock after 09:30.
#include <cstdio>
#include <string_view>
#include <vector>
#include "itch/messages.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <itch-file> <symbol>\n", argv[0]);
        return 1;
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (f == nullptr) { std::perror("fopen"); return 1; }
    const std::string_view symbol = argv[2];
    constexpr std::uint64_t kSecond = 1'000'000'000;
    constexpr std::uint64_t kOpen = 34'200 * kSecond;  // 09:30:00

    std::vector<unsigned char> msg(1 << 16);
    unsigned char hdr[2];
    int shown = 0;
    while (shown < 10 && std::fread(hdr, 1, 2, f) == 2) {
        const std::size_t len = itch::read_be<2>(hdr);
        if (std::fread(msg.data(), 1, len, f) != len) { break; }
        const auto a = itch::parse_add_order({msg.data(), len});
        if (!a || a->stock != symbol || a->timestamp < kOpen) { continue; }
        const unsigned long long s = a->timestamp / kSecond;
        std::printf("%02llu:%02llu:%02llu.%09llu  %c %6u %s @ %u.%04u  ref %llu\n",
                    s / 3600, s / 60 % 60, s % 60,
                    static_cast<unsigned long long>(a->timestamp % kSecond),
                    a->side, a->shares, argv[2], a->price / 10000, a->price % 10000,
                    static_cast<unsigned long long>(a->order_ref));
        ++shown;
    }
    std::fclose(f);
    return 0;
}
