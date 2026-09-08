#include "core/Logging/Logger.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace zuoya::core {

namespace {

std::string currentTimestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto time = system_clock::to_time_t(now);
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;

    std::tm tmBuf{};
#if defined(_WIN32)
    localtime_s(&tmBuf, &time);
#else
    localtime_r(&time, &tmBuf);
#endif

    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return oss.str();
}

std::string formatEntry(const LogEntry& entry) {
    std::ostringstream oss;
    oss << '[' << entry.timestamp << "] "
        << '[' << toString(entry.level) << "] "
        << '[' << entry.category << "] "
        << entry.message;
    return oss.str();
}

} // namespace

// ---------------------------------------------------------------------------
// ConsoleLogSink
// ---------------------------------------------------------------------------
void ConsoleLogSink::write(const LogEntry& entry) {
    const std::string line = formatEntry(entry);
    if (entry.level >= LogLevel::Error) {
        std::cerr << line << '\n';
    } else {
        std::cout << line << '\n';
    }
}

// ---------------------------------------------------------------------------
// FileLogSink
// ---------------------------------------------------------------------------
struct FileLogSink::Impl {
    std::ofstream stream;
};

FileLogSink::FileLogSink(std::string path) : impl_(std::make_unique<Impl>()) {
    impl_->stream.open(path, std::ios::out | std::ios::app);
}

FileLogSink::~FileLogSink() = default;

void FileLogSink::write(const LogEntry& entry) {
    if (!impl_->stream.is_open()) {
        return;
    }
    impl_->stream << formatEntry(entry) << '\n';
}

void FileLogSink::flush() {
    if (impl_->stream.is_open()) {
        impl_->stream.flush();
    }
}

// ---------------------------------------------------------------------------
// Logger
// ---------------------------------------------------------------------------
Logger::Logger() = default;
Logger::~Logger() = default;

void Logger::addSink(std::unique_ptr<ILogSink> sink) {
    std::lock_guard lock(mutex_);
    sinks_.push_back(std::move(sink));
}

void Logger::setMinLevel(LogLevel level) noexcept {
    minLevel_ = level;
}

LogLevel Logger::minLevel() const noexcept {
    return minLevel_;
}

void Logger::log(LogLevel level, std::string_view category, std::string_view message) {
    if (level < minLevel_) {
        return;
    }

    LogEntry entry{
        .level = level,
        .category = std::string(category),
        .message = std::string(message),
        .timestamp = currentTimestamp(),
    };

    std::lock_guard lock(mutex_);
    for (auto& sink : sinks_) {
        sink->write(entry);
    }
}

void Logger::flush() {
    std::lock_guard lock(mutex_);
    for (auto& sink : sinks_) {
        sink->flush();
    }
}

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

std::string toHexString(const std::vector<uint8_t>& data) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < data.size(); ++i) {
        if (i != 0) {
            oss << ' ';
        }
        oss << std::setw(2) << static_cast<int>(data[i]);
    }
    return oss.str();
}

} // namespace zuoya::core
