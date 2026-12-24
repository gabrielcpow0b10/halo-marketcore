// itch_decode_check.cpp: decodes every order message in a file and reports
// how many of each type were understood and how many were malformed.
#include <array>
#include <cstdio>
#include <vector>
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
    std::vector<unsigned char> msg(1 << 16);
    unsigned char hdr[2];
    while (std::fread(hdr, 1, 2, f) == 2) {
        const std::size_t len = itch::read_be<2>(hdr);
        if (len == 0) { continue; }
        if (std::fread(msg.data(), 1, len, f) != len) {
            std::fprintf(stderr, "warning: input ended mid-message\n");
            break;
        }
        const itch::Bytes m{msg.data(), len};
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
    return bad == 0 ? 0 : 1;
}
