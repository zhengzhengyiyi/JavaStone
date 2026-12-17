#include "util/CrashReport.h"

#if !defined(_WIN32)

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace util {
namespace {

// Crash reporting: on a fatal signal, write crash-report-<timestamp>.txt
// containing the signal, fault address and a full native backtrace —
// before re-raising so the default crash still happens. Only
// write-to-fd calls run inside the handler so it survives heap corruption.
char g_crashReportDir[4096] = "minecraft/logs";

const char* signalName(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV (segmentation fault)";
        case SIGBUS:  return "SIGBUS (bus error)";
        case SIGABRT: return "SIGABRT (abort)";
        case SIGFPE:  return "SIGFPE (floating point exception)";
        case SIGILL:  return "SIGILL (illegal instruction)";
        case SIGTRAP: return "SIGTRAP (trace/breakpoint)";
        default:      return "unknown signal";
    }
}

void writeCrashReport(int fd, int sig, siginfo_t* info) {
    char timestamp[64];
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    std::strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &tm);

    dprintf(fd, "========================================\n");
    dprintf(fd, "JavaStone crash report\n");
    dprintf(fd, "========================================\n");
    dprintf(fd, "Time:    %s\n", timestamp);
    dprintf(fd, "Signal:  %d — %s\n", sig, signalName(sig));
    dprintf(fd, "Fault:   address %p\n", info ? info->si_addr : nullptr);
    dprintf(fd, "PID:     %d\n", static_cast<int>(getpid()));
    dprintf(fd, "\n-- Backtrace (symbolicated) --\n");

    void* frames[64];
    const int count = backtrace(frames, 64);
    backtrace_symbols_fd(frames, count, fd);

    dprintf(fd, "\n-- Raw frame addresses (for atos/addr2line) --\n");
    for (int i = 0; i < count; ++i) dprintf(fd, "%p\n", frames[i]);
    dprintf(fd, "\nSee javastone.log in this directory for the last log lines.\n");
    dprintf(fd, "========================================\n");
}

void handleCrashSignal(int sig, siginfo_t* info, void*) {
    char filename[512];
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    std::snprintf(filename, sizeof(filename),
                  "%s/crash-report-%04d%02d%02d-%02d%02d%02d.txt",
                  g_crashReportDir,
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);

    const int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        writeCrashReport(fd, sig, info);
        close(fd);
    }
    // Also dump to stderr so terminal launches see it immediately.
    writeCrashReport(STDERR_FILENO, sig, info);

    signal(sig, SIG_DFL);
    raise(sig);
}

} // namespace

void installCrashHandlers(const std::filesystem::path& logDir) {
    std::strncpy(g_crashReportDir, logDir.string().c_str(), sizeof(g_crashReportDir) - 1);
    g_crashReportDir[sizeof(g_crashReportDir) - 1] = '\0';
    std::error_code ec;
    std::filesystem::create_directories(logDir, ec);
    struct sigaction sa{};
    sa.sa_sigaction = handleCrashSignal;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
    sigaction(SIGFPE, &sa, nullptr);
    sigaction(SIGILL, &sa, nullptr);
}

} // namespace util

#else // _WIN32 — no POSIX signal/backtrace support; no-op for now.
// A Windows equivalent would use SetUnhandledExceptionFilter +
// MiniDumpWriteDump (dbghelp) — not yet ported.
namespace util {
void installCrashHandlers(const std::filesystem::path&) {}
}
#endif
