// message_reader.hpp: reads a BinaryFILE stream one message at a time and
// remembers whether it ended cleanly or in the middle of a message.
#pragma once
#include <cstdio>
#include <vector>
#include "itch/messages.hpp"

namespace itch {

enum class ReadEnd { Clean, Truncated, IoError };

class MessageReader {
public:
    explicit MessageReader(std::FILE* f) : f_(f), buf_(1 << 16) {}

    // The next message, or nothing at the end. The bytes, and any string_view
    // decoded from them, are valid only until the next call.
    std::optional<Bytes> next() {
        for (;;) {
            unsigned char hdr[2];
            const std::size_t got = std::fread(hdr, 1, 2, f_);
            if (got != 2) { return stop(got == 0); }
            const std::size_t len = read_be<2>(hdr);
            if (len == 0) { continue; }
            if (std::fread(buf_.data(), 1, len, f_) != len) { return stop(false); }
            return Bytes{buf_.data(), len};
        }
    }

    // Meaningful once next() has returned nothing.
    ReadEnd end() const { return end_; }

private:
    std::optional<Bytes> stop(bool at_boundary) {
        end_ = std::ferror(f_) ? ReadEnd::IoError
                               : (at_boundary ? ReadEnd::Clean : ReadEnd::Truncated);
        return std::nullopt;
    }

    std::FILE* f_;
    std::vector<unsigned char> buf_;
    ReadEnd end_ = ReadEnd::Clean;
};

inline const char* describe(ReadEnd e) {
    switch (e) {
        case ReadEnd::Clean: return "complete";
        case ReadEnd::Truncated: return "TRUNCATED";
        case ReadEnd::IoError: return "READ ERROR";
    }
    return "?";
}

}  // namespace itch
