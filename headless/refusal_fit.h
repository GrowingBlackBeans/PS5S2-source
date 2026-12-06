#pragma once

#include <cstdint>
#include <cstdlib>
#include <limits>

namespace Eden::RefusalFit {

inline constexpr std::uint64_t SlotBytes = std::uint64_t{2} << 20;
inline constexpr std::uint64_t MinimumBytes = std::uint64_t{8} << 20;
inline constexpr std::uint64_t FollowUpBytes = std::uint64_t{64} << 20;

constexpr std::uint64_t RoundedAsk(std::uint64_t refused) noexcept {
    constexpr auto largest_aligned = std::numeric_limits<std::uint64_t>::max() & ~(SlotBytes - 1);
    if (refused > largest_aligned / 2) {
        return largest_aligned;
    }
    const auto twice = refused * 2;
    const auto wanted = twice < MinimumBytes ? MinimumBytes : twice;
    return (wanted + SlotBytes - 1) & ~(SlotBytes - 1);
}

inline bool Enabled() noexcept {
    static const bool enabled = [] {
        const char* value = std::getenv("EDEN_UP_PACK_REFUSAL_FIT");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return enabled;
}

struct Attempt {
    bool packed_small{};
    bool follow_up{};
};

inline thread_local Attempt* current{};

class AttemptScope {
public:
    explicit AttemptScope(Attempt& attempt) noexcept : previous{current} { current = &attempt; }
    ~AttemptScope() { current = previous; }
    AttemptScope(const AttemptScope&) = delete;
    AttemptScope& operator=(const AttemptScope&) = delete;

private:
    Attempt* previous;
};

} // namespace Eden::RefusalFit
