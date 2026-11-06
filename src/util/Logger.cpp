#include "util/Logger.h"

#include <chrono>
#include <ctime>
#include <iostream>

namespace util {

Logger::Level Logger::minLevel_ = Logger::Level::Info;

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
    if (static_cast<int>(level) < static_cast<int>(minLevel_)) return;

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
