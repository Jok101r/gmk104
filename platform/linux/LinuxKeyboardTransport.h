#pragma once

#include "core/Transport/IKeyboardTransport.h"

namespace zuoya::platform::linux_ {

// ---------------------------------------------------------------------------
// LinuxKeyboardTransport (Phase 12 — scaffolding, NOT implemented).
//
// See LinuxDeviceDiscovery.h / platform/windows/WindowsKeyboardTransport.h
// for the rationale: a deliberate stub instead of unverified HID code,
// since there's no access to a real Linux machine with the device here.
//
// Contract (see MacKeyboardTransport.* for the same behavior that needs
// to be reproduced):
//   - open() accepts DeviceInfo::interfacePath = "/dev/hidrawN" (see
//     LinuxDeviceDiscovery), open(path, O_RDWR).
//   - read(timeout): hidraw is a blocking character device; the timeout is
//     best implemented via poll()/select() on the fd before read() (unlike
//     macOS, where a separate CFRunLoop thread is needed for this — on
//     Linux, poll() with a timeout on the fd itself is simpler and doesn't
//     need a separate thread at all, though a separate thread might still
//     be convenient for consistency with the other platforms).
//   - write() -> write(fd, data, size) — an output report on hidraw usually
//     expects the report id as the first byte, even if it's 0x00 (needs to
//     be verified on the real device, as on other platforms — not
//     assumed in advance).
//   - getFeatureReport -> ioctl(fd, HIDIOCGFEATURE(size), buffer).
//   - setFeatureReport -> ioctl(fd, HIDIOCSFEATURE(size), buffer).
//   - close() -> close(fd).
// (headers: <linux/hidraw.h>, <sys/ioctl.h>, <fcntl.h>, <poll.h>, <unistd.h>)
//
// Alternative: implement both Linux classes on top of libhidapi instead of
// bare hidraw+udev — less custom code to verify, but adds an external
// dependency (see BUILDING.md, the section on future Linux work).
// The decision is left for when a real Linux implementation happens.
// ---------------------------------------------------------------------------
class LinuxKeyboardTransport final : public core::IKeyboardTransport {
public:
    [[nodiscard]] core::Result<void> open(const core::DeviceInfo& device) override;
    void close() override;

    [[nodiscard]] bool isOpen() const override;
    [[nodiscard]] const core::DeviceInfo& deviceInfo() const override;

    [[nodiscard]] core::Result<std::vector<uint8_t>> read(
        std::chrono::milliseconds timeout) override;

    [[nodiscard]] core::Result<void> write(const std::vector<uint8_t>& data) override;

    [[nodiscard]] core::Result<std::vector<uint8_t>> getFeatureReport(
        uint8_t reportId, size_t size) override;

    [[nodiscard]] core::Result<void> setFeatureReport(const std::vector<uint8_t>& data) override;

private:
    core::DeviceInfo deviceInfo_;
};

} // namespace zuoya::platform::linux_
