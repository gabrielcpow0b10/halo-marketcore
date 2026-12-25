// itch_count_mmap.cpp: same count as itch_count, but maps the whole file
// into memory and walks it with a pointer, with no read call per message.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]);
        return 1;
    }
    const int fd = open(argv[1], O_RDONLY);
    if (fd < 0) { std::perror("open"); return 1; }
    struct stat st{};
    if (fstat(fd, &st) != 0) { std::perror("fstat"); return 1; }
    const std::size_t size = static_cast<std::size_t>(st.st_size);
    void* map = nullptr;
    if (size != 0) {  // mmap does not accept an empty file
        map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map == MAP_FAILED) { std::perror("mmap"); return 1; }
        madvise(map, size, MADV_SEQUENTIAL);
    }
    close(fd);

    const auto* p = static_cast<const unsigned char*>(map);
    const auto* const end = p + size;
    std::array<std::uint64_t, 256> counts{};
    std::uint64_t total = 0;
    bool truncated = false;

    const auto start = std::chrono::steady_clock::now();
    while (end - p >= 2) {
        const std::size_t len = (static_cast<std::size_t>(p[0]) << 8) | p[1];
        p += 2;
        if (len == 0) { continue; }
        if (static_cast<std::size_t>(end - p) < len) {
            truncated = true;
            break;
        }
        ++counts[p[0]];
        ++total;
        p += len;
    }
    if (end - p == 1) { truncated = true; }  // half a length field
    const double secs = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();

    for (int t = 0; t < 256; ++t) {
        if (counts[t] != 0) {
            std::printf("%c  %12llu\n", t, static_cast<unsigned long long>(counts[t]));
        }
    }
    std::printf("total  %llu messages in %.2f s (%.1f M msg/s)\n",
                static_cast<unsigned long long>(total), secs, total / secs / 1e6);
    if (map != nullptr) { munmap(map, size); }
    if (truncated) {
        std::fprintf(stderr, "error: input ended inside a message\n");
        return 1;
    }
    return 0;
}
