#pragma once

#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace zuoya::core {

// ---------------------------------------------------------------------------
// ErrorCode
//
// Common set of error codes for the entire core layer. Transport, protocol,
// and services must map their specific errors onto these categories so that
// the UI/ViewModel layer can react uniformly without knowing HID details.
// ---------------------------------------------------------------------------
enum class ErrorCode {
    Unknown,
    NotImplemented,

    // Transport-level
    DeviceNotFound,
    DeviceAlreadyOpen,
    DeviceNotOpen,
    OpenFailed,
    WriteFailed,
    ReadFailed,
    Timeout,
    PermissionDenied,

    // Protocol-level
    InvalidResponse,
    ChecksumMismatch,
    UnsupportedCommand,
    UnsupportedFeature,
    MalformedPacket,

    // Command queue
    QueueFull,
    Cancelled,
};

[[nodiscard]] constexpr const char* toString(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::Unknown:            return "Unknown";
        case ErrorCode::NotImplemented:      return "NotImplemented";
        case ErrorCode::DeviceNotFound:      return "DeviceNotFound";
        case ErrorCode::DeviceAlreadyOpen:   return "DeviceAlreadyOpen";
        case ErrorCode::DeviceNotOpen:       return "DeviceNotOpen";
        case ErrorCode::OpenFailed:          return "OpenFailed";
        case ErrorCode::WriteFailed:         return "WriteFailed";
        case ErrorCode::ReadFailed:          return "ReadFailed";
        case ErrorCode::Timeout:             return "Timeout";
        case ErrorCode::PermissionDenied:    return "PermissionDenied";
        case ErrorCode::InvalidResponse:     return "InvalidResponse";
        case ErrorCode::ChecksumMismatch:    return "ChecksumMismatch";
        case ErrorCode::UnsupportedCommand:  return "UnsupportedCommand";
        case ErrorCode::UnsupportedFeature:  return "UnsupportedFeature";
        case ErrorCode::MalformedPacket:     return "MalformedPacket";
        case ErrorCode::QueueFull:           return "QueueFull";
        case ErrorCode::Cancelled:           return "Cancelled";
    }
    return "Unrecognized";
}

// ---------------------------------------------------------------------------
// Error
//
// Code + human-readable message (for logs/diagnostics). Not intended
// to be shown to the user "as is" — the UI layer should localize on top
// of ErrorCode.
// ---------------------------------------------------------------------------
struct Error {
    ErrorCode code = ErrorCode::Unknown;
    std::string message;

    Error() = default;
    Error(ErrorCode c, std::string msg) : code(c), message(std::move(msg)) {}

    [[nodiscard]] std::string toLogString() const {
        return std::string(toString(code)) + (message.empty() ? "" : ": " + message);
    }
};

// ---------------------------------------------------------------------------
// Result<T>
//
// A lightweight substitute for std::expected (until the whole toolchain
// stack guarantees C++23 <expected>). All I/O operations in the core layer
// must return Result<T> instead of throwing exceptions — HID errors are
// a normal, expected part of working with the device, not an exceptional
// situation.
// ---------------------------------------------------------------------------
template <typename T>
class Result {
public:
    Result(T value) : storage_(std::move(value)) {}          // NOLINT implicit
    Result(Error error) : storage_(std::move(error)) {}       // NOLINT implicit

    [[nodiscard]] bool hasValue() const noexcept {
        return std::holds_alternative<T>(storage_);
    }
    [[nodiscard]] bool hasError() const noexcept { return !hasValue(); }
    explicit operator bool() const noexcept { return hasValue(); }

    [[nodiscard]] const T& value() const& { return std::get<T>(storage_); }
    [[nodiscard]] T& value() & { return std::get<T>(storage_); }
    [[nodiscard]] T&& value() && { return std::get<T>(std::move(storage_)); }

    [[nodiscard]] const Error& error() const& { return std::get<Error>(storage_); }
    [[nodiscard]] Error&& error() && { return std::get<Error>(std::move(storage_)); }

    [[nodiscard]] T valueOr(T fallback) const& {
        return hasValue() ? value() : std::move(fallback);
    }

private:
    std::variant<T, Error> storage_;
};

// Specialization for operations with no useful value (e.g. write()).
template <>
class Result<void> {
public:
    Result() = default;                                        // success
    Result(Error error) : error_(std::move(error)) {}          // NOLINT implicit

    [[nodiscard]] bool hasValue() const noexcept { return !error_.has_value(); }
    [[nodiscard]] bool hasError() const noexcept { return error_.has_value(); }
    explicit operator bool() const noexcept { return hasValue(); }

    [[nodiscard]] const Error& error() const& { return *error_; }

private:
    std::optional<Error> error_;
};

} // namespace zuoya::core
