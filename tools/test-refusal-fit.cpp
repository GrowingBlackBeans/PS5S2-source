// GrowingBlackBeans, 6 Dec 2026 (a186-gbb4): host test for the refusal fit's headers (waveydude's W-40, PR #44).
// g++ -std=c++20 -Iheadless tools/test-refusal-fit.cpp -o /tmp/t && /tmp/t        (switch unset)
// EDEN_UP_PACK_REFUSAL_FIT=1 /tmp/t on                                             (switch set)
#include "refusal_fit.h"
#include "refusal_trace.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <unistd.h>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main(int argc, char** argv) {
    using namespace Eden;
    constexpr std::uint64_t MiB = std::uint64_t{1} << 20;
    const bool on = argc > 1 && std::strcmp(argv[1], "on") == 0;
    CHECK(RefusalFit::Enabled() == on);

    // The ask: max(2 x refused, 8 MiB), rounded up to whole 2 MiB slots.
    static_assert(RefusalFit::RoundedAsk(0) == 8 * MiB);
    static_assert(RefusalFit::RoundedAsk(1) == 8 * MiB);
    static_assert(RefusalFit::RoundedAsk(4 * MiB) == 8 * MiB);
    static_assert(RefusalFit::RoundedAsk(4 * MiB + 1) == 10 * MiB);
    static_assert(RefusalFit::RoundedAsk(9 * MiB / 10) == 8 * MiB);   // a 0.9 MiB depth image
    static_assert(RefusalFit::RoundedAsk(5 * MiB) == 10 * MiB);
    static_assert(RefusalFit::RoundedAsk(33 * MiB) == 66 * MiB);
    static_assert(RefusalFit::RoundedAsk(~std::uint64_t{0}) % (2 * MiB) == 0);  // no overflow past the top

    // Unset: Refused() gives an empty record, so performance.cpp's `fit` is false and its target is the old want;
    // a Scope changes nothing and LogAttempt prints nothing.
    auto r = RefusalTrace::Refused(3 * MiB, "radv", "driver_block");
    if (!on) {
        CHECK(r.kind == nullptr && r.source == nullptr && r.refused_bytes == 0 && !r.fit_pack);
        CHECK(RefusalTrace::NowNs() == 0);
        {
            const RefusalTrace::Scope s{{"image", 0, 64, 64, 1, 1, 1, 1}};
            CHECK(RefusalTrace::CurrentKind() == nullptr);
            CHECK(RefusalTrace::active.kind == nullptr);
        }
        // stderr must stay empty: redirect and check nothing is written.
        int pipefd[2]; CHECK(pipe(pipefd) == 0);
        const int saved = dup(2); dup2(pipefd[1], 2);
        RefusalTrace::PackScan scan{}; r.scan = &scan;
        RefusalTrace::LogAttempt(r, 64 * MiB, 0, 0, 0);
        std::fflush(stderr); dup2(saved, 2); close(pipefd[1]);
        char buf[16]; CHECK(read(pipefd[0], buf, sizeof buf) == 0);
    } else {
        CHECK(r.refused_bytes == 3 * MiB && std::strcmp(r.source, "radv") == 0 && std::strcmp(r.kind, "driver_block") == 0);
        {
            const RefusalTrace::Scope outer{{"image", 0, 568, 568, 1, 126, 1, 1}};
            CHECK(std::strcmp(RefusalTrace::CurrentKind(), "image") == 0);
            auto inner = RefusalTrace::Refused(1 * MiB, "allocator", "unknown");
            CHECK(std::strcmp(inner.kind, "image") == 0 && inner.width == 568);  // the scope names the allocation
            {
                const RefusalTrace::Scope nested{{"vma_block", 2 * MiB}};
                CHECK(std::strcmp(RefusalTrace::CurrentKind(), "vma_block") == 0);
            }
            CHECK(std::strcmp(RefusalTrace::CurrentKind(), "image") == 0);  // restored on the way out
        }
        CHECK(RefusalTrace::CurrentKind() == nullptr);
        // The attempt scope: the RADV wrapper's record is visible to eden_radv_out_of_memory and cleared after.
        CHECK(RefusalFit::current == nullptr);
        {
            RefusalFit::Attempt a{};
            const RefusalFit::AttemptScope s{a};
            CHECK(RefusalFit::current == &a);
        }
        CHECK(RefusalFit::current == nullptr);
        // 200 detail lines, then summaries at most once per 10 s.
        RefusalTrace::PackScan scan{}; r.scan = &scan;
        // A temp file, not a pipe: 200 detail lines are ~80 KB, more than a pipe holds unread.
        char name[] = "/tmp/trf-XXXXXX"; const int fd = mkstemp(name); CHECK(fd >= 0);
        const int saved = dup(2); dup2(fd, 2);
        for (int i = 0; i < 205; ++i) RefusalTrace::LogAttempt(r, 8 * MiB, 8 * MiB, 0, 1'000'000LL * i);
        RefusalTrace::LogAttempt(r, 8 * MiB, 8 * MiB, 0, 20'000'000'000LL);
        std::fflush(stderr); dup2(saved, 2);
        static char out[1 << 20]; ssize_t n = 0, k;
        lseek(fd, 0, SEEK_SET);
        while ((k = read(fd, out + n, sizeof out - 1 - n)) > 0) n += k;
        out[n] = 0; close(fd); unlink(name);
        int details = 0, summaries = 0;
        for (char* p = out; (p = std::strstr(p, "EDEN_UP_PACK_REFUSAL_FIT ")); ++p) {
            if (std::strncmp(p + 25, "summary", 7) == 0) ++summaries; else ++details;
        }
        CHECK(details == 200);
        CHECK(summaries == 1);
    }
    std::printf("%s: %s\n", on ? "switch set" : "switch unset", failures ? "FAILED" : "all checks pass");
    return failures != 0;
}
