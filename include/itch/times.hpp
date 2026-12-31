// times.hpp: times of the day in nanoseconds since midnight, as in the feed.
#pragma once
#include <cstdint>

namespace itch {

inline constexpr std::uint64_t kSecond = 1'000'000'000;
inline constexpr std::uint64_t kMinute = 60 * kSecond;
inline constexpr std::uint64_t kOpen = (9 * 60 + 30) * kMinute;
inline constexpr std::uint64_t kClose = 16 * 60 * kMinute;

// The first and last five minutes of the session are left out of the research.
inline constexpr std::uint64_t kStart = kOpen + 5 * kMinute;
inline constexpr std::uint64_t kStop = kClose - 5 * kMinute;

}  // namespace itch
