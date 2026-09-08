#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace zuoya::core {

enum class LogLevel : uint8_t {
    Trace = 0,
    Debug,
    Info,
    Warning,
    Error,
    Critical,
};

[[nodiscard]] constexpr const char* toString(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Trace:    return "TRACE";
        case LogLevel::Debug:    return "DEBUG";
        case LogLevel::Info:     return "INFO";
        case LogLevel::Warning:  return "WARN";
        case LogLevel::Error:    return "ERROR";
        case LogLevel::Critical: return "CRIT";
    }
    return "?";
}

struct LogEntry {
    LogLevel level;
    std::string category;   // e.g. "Transport", "Protocol", "UI"
    std::string message;
    std::string timestamp;  // ISO-8601-like, formatted by Logger
};

// ---------------------------------------------------------------------------
// ILogSink
//
// The logger works through a set of sinks (console, file, a future in-app
// log viewer). This lets diagnostic mode (see Phase 3/5) subscribe to the
// log stream without changes to core logic.
// ---------------------------------------------------------------------------
class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void write(const LogEntry& entry) = 0;
    virtual void flush() {}
};

class ConsoleLogSink final : public ILogSink {
public:
    void write(const LogEntry& entry) override;
};

class FileLogSink final : public ILogSink {
public:
    explicit FileLogSink(std::string path);
    ~FileLogSink() override;

    void write(const LogEntry& entry) override;
    void flush() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ---------------------------------------------------------------------------
// Logger
//
// A simple, thread-safe, injectable logger (NOT a global singleton with
// hidden state — the instance is created in Application and passed
// wherever it's needed, usually as shared_ptr<Logger>). This complies
// with the constraint "do not use global variables for state".
//
// For convenience, static access is provided via Logger::instance(),
// but this is not a mandatory usage path — components for which
// testability matters should obtain the Logger via constructor/DI.
// ---------------------------------------------------------------------------
class Logger {
public:
    Logger();
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void addSink(std::unique_ptr<ILogSink> sink);
    void setMinLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel minLevel() const noexcept;

    void log(LogLevel level, std::string_view category, std::string_view message);

    void trace(std::string_view category, std::string_view message) { log(LogLevel::Trace, category, message); }
    void debug(std::string_view category, std::string_view message) { log(LogLevel::Debug, category, message); }
    void info(std::string_view category, std::string_view message) { log(LogLevel::Info, category, message); }
    void warning(std::string_view category, std::string_view message) { log(LogLevel::Warning, category, message); }
    void error(std::string_view category, std::string_view message) { log(LogLevel::Error, category, message); }
    void critical(std::string_view category, std::string_view message) { log(LogLevel::Critical, category, message); }

    void flush();

    // Process-wide default instance. Optional convenience — see class comment.
    static Logger& instance();

private:
    std::mutex mutex_;
    LogLevel minLevel_ = LogLevel::Info;
    std::vector<std::unique_ptr<ILogSink>> sinks_;
};

// ---------------------------------------------------------------------------
// Hex dump helper — used by diagnostic mode (Phase 3) for logs
// of the form "[TX] 01 02 10 00 ..." from the spec.
// ---------------------------------------------------------------------------
[[nodiscard]] std::string toHexString(const std::vector<uint8_t>& data);

} // namespace zuoya::core
