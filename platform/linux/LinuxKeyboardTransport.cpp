#include "platform/linux/LinuxKeyboardTransport.h"

namespace zuoya::platform::linux_ {

namespace {
constexpr const char* kNotImplementedMessage =
    "LinuxKeyboardTransport is scaffolding only (Phase 12) — real hidraw/udev transport has "
    "not been implemented or tested on real Linux hardware yet. See header comment for the "
    "intended API.";
}

core::Result<void> LinuxKeyboardTransport::open(const core::DeviceInfo& /*device*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

void LinuxKeyboardTransport::close() {}

bool LinuxKeyboardTransport::isOpen() const { return false; }

const core::DeviceInfo& LinuxKeyboardTransport::deviceInfo() const { return deviceInfo_; }

core::Result<std::vector<uint8_t>> LinuxKeyboardTransport::read(
    std::chrono::milliseconds /*timeout*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

core::Result<void> LinuxKeyboardTransport::write(const std::vector<uint8_t>& /*data*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

core::Result<std::vector<uint8_t>> LinuxKeyboardTransport::getFeatureReport(uint8_t /*reportId*/,
                                                                             size_t /*size*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

core::Result<void> LinuxKeyboardTransport::setFeatureReport(const std::vector<uint8_t>& /*data*/) {
    return core::Error{core::ErrorCode::NotImplemented, kNotImplementedMessage};
}

} // namespace zuoya::platform::linux_
