// itch_decode_check.cpp: decodes every order message in a file and reports
// how many of each type were understood and how many were malformed.
#include <array>
#include <cstdio>
#include "itch/message_reader.hpp"
#include "itch/order_events.hpp"

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]);
        return 1;
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (f == nullptr) { std::perror("fopen"); return 1; }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);

    std::array<std::uint64_t, 256> good{};
    std::uint64_t bad = 0;
    itch::MessageReader reader(f);
    while (const auto next = reader.next()) {
        const itch::Bytes m = *next;
        bool ok = false;
        switch (m[0]) {
            case 'A': case 'F': ok = itch::parse_add_order(m).has_value(); break;
            case 'E': case 'C': ok = itch::parse_order_executed(m).has_value(); break;
            case 'X': ok = itch::parse_order_cancel(m).has_value(); break;
            case 'D': ok = itch::parse_order_delete(m).has_value(); break;
            case 'U': ok = itch::parse_order_replace(m).has_value(); break;
            default: continue;
        }
        if (ok) { ++good[m[0]]; } else { ++bad; }
    }
    std::fclose(f);
    for (const unsigned char t : {'A', 'F', 'E', 'C', 'X', 'D', 'U'}) {
        std::printf("%c  %12llu\n", t, static_cast<unsigned long long>(good[t]));
    }
    std::printf("malformed: %llu\n", static_cast<unsigned long long>(bad));
    std::printf("input: %s\n", itch::describe(reader.end()));
    return bad == 0 && reader.end() == itch::ReadEnd::Clean ? 0 : 1;
}
