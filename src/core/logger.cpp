#include "core/logger.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace qfg {

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

Logger::~Logger() {
    shutdown();
}

bool Logger::initialize(const std::string& log_file_path, LogLevel min_level) {
    std::lock_guard<std::mutex> lock(mutex_);
    min_level_ = min_level;
    if (file_.is_open()) {
        file_.close();
    }
    if (!log_file_path.empty()) {
        file_.open(log_file_path, std::ios::out | std::ios::app);
        return file_.is_open();
    }
    return true;
}

void Logger::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
}

void Logger::set_min_level(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    min_level_ = level;
}

LogLevel Logger::min_level() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return min_level_;
}

const char* Logger::level_to_string(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
    }
    return "INFO";
}

std::string Logger::current_timestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto tt  = system_clock::to_time_t(now);
    const auto ms  = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &tt);
#else
    localtime_r(&tt, &tm_buf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S")
        << '.' << std::setw(3) << std::setfill('0') << ms.count();
    return oss.str();
}

void Logger::log(LogLevel level, const std::string& subsystem, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (static_cast<uint8_t>(level) < static_cast<uint8_t>(min_level_)) {
        return;
    }
    LogEntry entry;
    entry.timestamp = current_timestamp();
    entry.level     = level;
    entry.subsystem = subsystem;
    entry.message   = message;

    if (ring_.size() >= kMaxRingEntries) {
        ring_.pop_front();
    }
    ring_.push_back(entry);

    const std::string line = "[" + entry.timestamp + "] [" + level_to_string(level) + "] [" + subsystem + "] " + message;
    if (file_.is_open()) {
        file_ << line << '\n';
        file_.flush();
    }
}

std::vector<LogEntry> Logger::recent_entries(size_t max_count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ring_.empty()) return {};
    const size_t n = std::min(max_count, ring_.size());
    return std::vector<LogEntry>(ring_.end() - static_cast<std::ptrdiff_t>(n), ring_.end());
}

void Logger::clear_recent() {
    std::lock_guard<std::mutex> lock(mutex_);
    ring_.clear();
}

} // namespace qfg
