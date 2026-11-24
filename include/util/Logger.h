#pragma once

#include <filesystem>
#include <string>

namespace util {

/**
 * Minimal console logger that decorates std::cout output with a timestamp,
 * a level tag and an optional category tag.
 *
 *   [12:34:56][INFO] [Chat] Hello world
 *
 * Levels below the configured minimum are dropped. ANSI colors are used when
 * the terminal supports them (they are harmless elsewhere).
 */
class Logger {
public:
    enum class Level { Debug = 0, Info, Warn, Error };

    static void setMinLevel(Level level) { minLevel_ = level; }
    static Level minLevel() { return minLevel_; }

    // Mirror log output to a file (created on first write). The parent
    // directory is created if needed. Pass an empty path to disable.
    static void setLogFile(const std::filesystem::path& path);

    static void log(Level level, const std::string& tag, const std::string& message);

    static void debug(const std::string& tag, const std::string& message);
    static void info(const std::string& tag, const std::string& message);
    static void warn(const std::string& tag, const std::string& message);
    static void error(const std::string& tag, const std::string& message);

    // Convenience overloads without a category tag.
    static void debug(const std::string& message) { debug("", message); }
    static void info(const std::string& message) { info("", message); }
    static void warn(const std::string& message) { warn("", message); }
    static void error(const std::string& message) { error("", message); }

private:
    static const char* levelTag(Level level);
    static const char* levelColor(Level level);

    static Level minLevel_;
    static std::filesystem::path logPath_;
    static bool logFileFailed_;
};

} // namespace util
