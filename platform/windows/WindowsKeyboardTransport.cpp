#include "platform/windows/WindowsKeyboardTransport.h"

namespace zuoya::platform::windows {

namespace {
constexpr const char* kNotImplementedMessage =
    "WindowsKeyboardTransport is scaffolding only (Phase 12) — real hid.dll/CreateFile "
    "transport has not been implemented or tested on real Windows hardware yet. See header "
    "comment for the intended API.";
}

core::Result<void> WindowsKeyboardTransport::open(const core::DeviceInfo& /*device*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

void WindowsKeyboardTransport::close() {}

bool WindowsKeyboardTransport::isOpen() const { return false; }

const core::DeviceInfo& WindowsKeyboardTransport::deviceInfo() const { return deviceInfo_; }

core::Result<std::vector<uint8_t>> WindowsKeyboardTransport::read(
    std::chrono::milliseconds /*timeout*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

core::Result<void> WindowsKeyboardTransport::write(const std::vector<uint8_t>& /*data*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

core::Result<std::vector<uint8_t>> WindowsKeyboardTransport::getFeatureReport(
    uint8_t /*reportId*/, size_t /*size*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

core::Result<void> WindowsKeyboardTransport::setFeatureReport(
    const std::vector<uint8_t>& /*data*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

} // namespace zuoya::platform::windows
