#pragma once

#include <filesystem>

namespace util {

// Installs fatal-signal handlers (SIGSEGV/SIGBUS/SIGABRT/SIGFPE/SIGILL)
// that write crash-report-<timestamp>.txt into logDir before re-raising.
// Call once at startup; may be called again to redirect the report dir
// (e.g. once the client's game directory is known).
void installCrashHandlers(const std::filesystem::path& logDir);

} // namespace util
