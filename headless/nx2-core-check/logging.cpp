// SPDX-License-Identifier: GPL-3.0-or-later
// The standalone mapping tests exercise rejected requests without starting the
// application's asynchronous logger. Keep those diagnostics visible on stderr.
#define FMT_HEADER_ONLY
#include <cstdio>
#include "common/common_types.h"
#include "common/logging.h"

namespace Common::Log {
void FmtLogMessageImpl(Class, Level, const char*, unsigned int, const char*,
                       fmt::string_view format, const fmt::format_args& args) {
    fmt::vprint(stderr, format, args);
    std::fputc('\n', stderr);
}
} // namespace Common::Log

namespace Settings {
// GrowingBlackBeans, 13 Nov 2026: the ampere lowering tests reach for the running game's id so
// per-title workarounds can apply. Standalone there is no game and the tests never set one, so 0
// ("no title", the default path) is the faithful answer and closes the link without dragging in
// the settings implementation. Same role as FmtLogMessageImpl above.
u64 GetCurrentProgramID() {
    return 0;
}
} // namespace Settings
