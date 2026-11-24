#include "util/Logger.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>

namespace util {

Logger::Level Logger::minLevel_ = Logger::Level::Info;
std::filesystem::path Logger::logPath_;
bool Logger::logFileFailed_ = false;
namespace {
std::mutex logFileMutex_;
std::ofstream logFile_;
}

void Logger::setLogFile(const std::filesystem::path& path) {
    std::lock_guard<std::mutex> lock(logFileMutex_);
    if (path.empty()) {
        logPath_.clear();
        if (logFile_.is_open()) logFile_.close();
        logFileFailed_ = false;
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    logPath_ = path;
    logFile_.close();
    logFile_.open(path, std::ios::out | std::ios::app);
    logFileFailed_ = !logFile_.is_open();
}

const char* Logger::levelTag(Level level) {
    switch (level) {
    case Level::Debug: return "DEBUG";
    case Level::Info:  return "INFO";
    case Level::Warn:  return "WARN";
    case Level::Error: return "ERROR";
    }
    return "INFO";
}

const char* Logger::levelColor(Level level) {
    switch (level) {
    case Level::Debug: return "\033[90m";  // bright black / gray
    case Level::Info:  return "\033[36m";  // cyan
    case Level::Warn:  return "\033[33m";  // yellow
    case Level::Error: return "\033[31m";  // red
    }
    return "";
}

void Logger::log(Level level, const std::string& tag, const std::string& message) {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    char timestamp[16];
    std::strftime(timestamp, sizeof(timestamp), "%H:%M:%S", &tm);

    // The file captures every level (including debug) so unknown-packet
    // diagnostics are available even when the console filter is stricter.
    if (!logPath_.empty()) {
        std::lock_guard<std::mutex> lock(logFileMutex_);
        if (!logFileFailed_ && logFile_.is_open()) {
            logFile_ << '[' << timestamp << "][" << levelTag(level) << ']';
            if (!tag.empty()) {
                logFile_ << " [" << tag << ']';
            }
            logFile_ << ' ' << message << '\n';
            logFile_.flush();
        }
    }

    if (static_cast<int>(level) < static_cast<int>(minLevel_)) return;

    std::cout << levelColor(level)
              << '[' << timestamp << "][" << levelTag(level) << "]\033[0m";
    if (!tag.empty()) {
        std::cout << " [" << tag << ']';
    }
    std::cout << ' ' << message << '\n';
}

void Logger::debug(const std::string& tag, const std::string& message) { log(Level::Debug, tag, message); }
void Logger::info(const std::string& tag, const std::string& message)  { log(Level::Info,  tag, message); }
void Logger::warn(const std::string& tag, const std::string& message)  { log(Level::Warn,  tag, message); }
void Logger::error(const std::string& tag, const std::string& message) { log(Level::Error, tag, message); }

} // namespace util
