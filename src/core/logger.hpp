#pragma once

#include <string>
#include <vector>
#include <mutex>
#include <fstream>
#include <deque>
#include <cstdint>

namespace qfg {

enum class LogLevel : uint8_t {
    Debug = 0,
    Info  = 1,
    Warn  = 2,
    Error = 3,
    Fatal = 4
};

struct LogEntry {
    std::string timestamp;
    LogLevel level = LogLevel::Info;
    std::string subsystem;
    std::string message;
};

class Logger {
public:
    static Logger& instance();

    bool initialize(const std::string& log_file_path, LogLevel min_level = LogLevel::Info);
    void shutdown();

    void set_min_level(LogLevel level);
    LogLevel min_level() const;

    void log(LogLevel level, const std::string& subsystem, const std::string& message);
    std::vector<LogEntry> recent_entries(size_t max_count = 200) const;
    void clear_recent();

    static const char* level_to_string(LogLevel level) noexcept;

private:
    Logger() = default;
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    static std::string current_timestamp();

    mutable std::mutex mutex_;
    std::ofstream file_;
    LogLevel min_level_ = LogLevel::Info;
    std::deque<LogEntry> ring_;
    static constexpr size_t kMaxRingEntries = 1000;
};

#define QFG_LOG_DEBUG(sub, msg) ::qfg::Logger::instance().log(::qfg::LogLevel::Debug, (sub), (msg))
#define QFG_LOG_INFO(sub, msg)  ::qfg::Logger::instance().log(::qfg::LogLevel::Info,  (sub), (msg))
#define QFG_LOG_WARN(sub, msg)  ::qfg::Logger::instance().log(::qfg::LogLevel::Warn,  (sub), (msg))
#define QFG_LOG_ERROR(sub, msg) ::qfg::Logger::instance().log(::qfg::LogLevel::Error, (sub), (msg))
#define QFG_LOG_FATAL(sub, msg) ::qfg::Logger::instance().log(::qfg::LogLevel::Fatal, (sub), (msg))

} // namespace qfg
