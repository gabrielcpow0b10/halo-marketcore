// message_reader.hpp: reads a BinaryFILE stream one message at a time and
// remembers whether it ended cleanly or in the middle of a message. It reads
// large chunks, because two small reads per message take several times longer.
#pragma once
#include <cstdio>
#include <cstring>
#include <vector>
#include "itch/messages.hpp"

namespace itch {

enum class ReadEnd { Clean, Truncated, IoError };

class MessageReader {
public:
    explicit MessageReader(std::FILE* f, std::size_t chunk = 8u << 20)
        : f_(f), chunk_(chunk), buf_(chunk + kLongest) {}

    // The next message, or nothing at the end. The bytes, and any string_view
    // decoded from them, are valid only until the next call.
    std::optional<Bytes> next() {
        for (;;) {
            if (!have(2)) { return stop(); }
            const std::size_t len = read_be<2>(buf_.data() + pos_);
            if (!have(2 + len)) { return stop(); }
            const Bytes message{buf_.data() + pos_ + 2, len};
            pos_ += 2 + len;
            if (len != 0) { return message; }
        }
    }

    // Meaningful once next() has returned nothing.
    ReadEnd end() const { return end_; }

private:
    static constexpr std::size_t kLongest = 2 + 0xFFFF;  // a length and its message

    // Are the next n bytes in memory? Reads more if they are not. What is left
    // of the last chunk moves to the front of the buffer.
    bool have(std::size_t n) {
        while (filled_ - pos_ < n) {
            std::memmove(buf_.data(), buf_.data() + pos_, filled_ - pos_);
            filled_ -= pos_;
            pos_ = 0;
            const std::size_t got = std::fread(buf_.data() + filled_, 1, chunk_, f_);
            if (got == 0) { return false; }
            filled_ += got;
        }
        return true;
    }

    std::optional<Bytes> stop() {
        end_ = std::ferror(f_) ? ReadEnd::IoError : (pos_ == filled_ ? ReadEnd::Clean : ReadEnd::Truncated);
        return std::nullopt;
    }

    std::FILE* f_;
    std::size_t chunk_;
    std::vector<unsigned char> buf_;
    std::size_t pos_ = 0, filled_ = 0;  // the bytes not yet used are between the two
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
