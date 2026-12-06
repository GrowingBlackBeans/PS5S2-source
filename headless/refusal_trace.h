#pragma once

#include "refusal_fit.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <mutex>

namespace Eden::RefusalTrace {
struct PackScan {
    std::size_t tried{};
    std::size_t went{};
    std::size_t limit{};
    unsigned reasons{};
    std::uint64_t local_failures{};
    std::uint64_t other_failures{};
    const char* stop{"no_pack"};
    std::size_t spare_uses{};
    std::size_t spare_taken{};
    std::size_t spare_refilled{};
};
struct Allocation {
    const char* kind{};
    std::uint64_t resource_bytes{};
    unsigned width{}, height{}, depth{}, format{};
    unsigned layers{}, levels{};
    std::uint64_t refused_bytes{};
    const char* source{};
    bool fit_pack{};
    bool follow_up{};
    PackScan* scan{};
};

inline thread_local Allocation active{};

class Scope {
public:
    explicit Scope(Allocation allocation) noexcept : enabled{RefusalFit::Enabled()} {
        if (enabled) {
            previous = active;
            active = allocation;
        }
    }
    ~Scope() {
        if (enabled) {
            active = previous;
        }
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    bool enabled;
    Allocation previous{};
};

inline const char* CurrentKind() noexcept {
    return RefusalFit::Enabled() ? active.kind : nullptr;
}

inline Allocation Refused(std::uint64_t bytes, const char* source, const char* fallback) noexcept {
    if (!RefusalFit::Enabled()) return {};
    auto refusal = active;
    if (!refusal.kind) {
        refusal.kind = fallback;
    }
    if (!refusal.source) {
        refusal.refused_bytes = bytes;
        refusal.source = source;
    }
    return refusal;
}
inline long long NowNs() noexcept {
    if (!RefusalFit::Enabled()) return 0;
    timespec time{};
    clock_gettime(CLOCK_MONOTONIC, &time);
    return static_cast<long long>(time.tv_sec) * 1'000'000'000 + time.tv_nsec;
}

inline void LogAttempt(const Allocation& refusal, std::uint64_t ask, std::uint64_t freed,
                       long long start_ns, long long end_ns) noexcept {
    if (!RefusalFit::Enabled()) return;

    // Both refusal paths share a process-wide budget. Summaries cover suppressed attempts
    // since the previous report, and are emitted only when another attempt arrives.
    struct Summary {
        std::uint64_t attempts{}, fallbacks{}, driver{}, asked{}, freed{}, took_us{};
    };
    constexpr unsigned detail_limit = 200;
    constexpr long long summary_interval = 10'000'000'000;
    static std::mutex log_mutex;
    static unsigned details{};
    static long long last_report_ns{};
    static Summary pending{};
    const std::lock_guard lock{log_mutex};
    const auto took_us = (end_ns - start_ns) / 1'000;
    if (details == detail_limit) {
        ++pending.attempts;
        pending.fallbacks += refusal.follow_up;
        pending.driver += std::strcmp(refusal.source, "radv") == 0;
        pending.asked += ask;
        pending.freed += freed;
        pending.took_us += static_cast<std::uint64_t>(took_us);
        if (end_ns - last_report_ns >= summary_interval) {
            std::fprintf(stderr,
                         "EDEN_UP_PACK_REFUSAL_FIT summary start_ms=%lld end_ms=%lld attempts=%llu"
                         " fallbacks=%llu driver=%llu asked=%llu freed=%llu took_us=%llu\n",
                         last_report_ns / 1'000'000, end_ns / 1'000'000,
                         static_cast<unsigned long long>(pending.attempts),
                         static_cast<unsigned long long>(pending.fallbacks),
                         static_cast<unsigned long long>(pending.driver),
                         static_cast<unsigned long long>(pending.asked),
                         static_cast<unsigned long long>(pending.freed),
                         static_cast<unsigned long long>(pending.took_us));
            last_report_ns = end_ns;
            pending = {};
        }
        return;
    }
    ++details;
    if (details == detail_limit) last_report_ns = end_ns;
    std::fprintf(stderr,
                 "EDEN_UP_PACK_REFUSAL_FIT source=%s kind=%s start_ms=%lld refused=%llu "
                 "asked=%llu freed=%llu took_us=%lld follow_up=%u tried=%zu went=%zu try_limit=%zu"
                 " failure_mask=%x local_failures=%llu other_failures=%llu stop=%s"
                 " spare_used=%u spare_takes=%zu spare_refilled=%zu"
                 " resource_bytes=%llu extent=%ux%ux%u format=%u layers=%u levels=%u\n",
                 refusal.source, refusal.kind, start_ns / 1'000'000,
                 static_cast<unsigned long long>(refusal.refused_bytes),
                 static_cast<unsigned long long>(ask), static_cast<unsigned long long>(freed),
                 took_us, unsigned(refusal.follow_up),
                 refusal.scan->tried, refusal.scan->went, refusal.scan->limit, refusal.scan->reasons,
                 static_cast<unsigned long long>(refusal.scan->local_failures),
                 static_cast<unsigned long long>(refusal.scan->other_failures), refusal.scan->stop,
                 unsigned(refusal.scan->spare_uses != 0), refusal.scan->spare_taken,
                 refusal.scan->spare_refilled, static_cast<unsigned long long>(refusal.resource_bytes),
                 refusal.width, refusal.height, refusal.depth, refusal.format, refusal.layers, refusal.levels);
}
} // namespace Eden::RefusalTrace
