// itch_show_adds.cpp: prints the first ten Add Orders of one stock after 09:30.
// It stops there, so damage later in the file goes unnoticed.
#include <cstdio>
#include <string_view>
#include "itch/message_reader.hpp"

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

    int shown = 0;
    itch::MessageReader reader(f);
    while (shown < 10) {
        const auto next = reader.next();
        if (!next) { break; }
        const auto a = itch::parse_add_order(*next);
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
    if (reader.end() != itch::ReadEnd::Clean) {
        std::fprintf(stderr, "error: input: %s\n", itch::describe(reader.end()));
        return 1;
    }
    return 0;
}
