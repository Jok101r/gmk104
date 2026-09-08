#pragma once

#include "core/Transport/IKeyboardTransport.h"

namespace zuoya::platform::windows {

// ---------------------------------------------------------------------------
// WindowsKeyboardTransport (Phase 12 — scaffolding, NOT implemented).
//
// See WindowsDeviceDiscovery.h for the explanation of why this is a
// deliberate stub rather than an attempt at an unverified implementation:
// without access to a real Windows machine this code can neither be built
// nor (more importantly) verified against real device behavior — the same
// standard that applies to the Zuoya protocol (PROTOCOL.md) must apply to
// the platform transport as well.
//
// The contract a real implementation must reproduce — see
// MacKeyboardTransport (platform/macos/MacKeyboardTransport.*), in particular:
//   - open() accepts DeviceInfo::interfacePath (here it will be a path like
//     "\\?\HID#VID_XXXX&PID_YYYY#...", as produced by WindowsDeviceDiscovery),
//     re-opens the device via CreateFile(path, GENERIC_READ |
//     GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, ..., FILE_FLAG_OVERLAPPED, ...).
//   - read(timeout) blocks until an input report arrives or the timeout
//     expires: on Windows this is ReadFile with OVERLAPPED + WaitForSingleObject/
//     GetOverlappedResult with a timeout (unlike macOS, where a CFRunLoop on
//     a dedicated thread + condition_variable is used for this — the
//     Windows equivalent will likely be simpler: no separate run loop is
//     needed, ReadFile itself is asynchronous via OVERLAPPED).
//   - write() -> WriteFile (output report, for vendor-specific HID —
//     usually synchronous, without OVERLAPPED, since this is a
//     configuration channel, not streaming data).
//   - getFeatureReport/setFeatureReport -> HidD_GetFeature/HidD_SetFeature.
//   - close() -> CloseHandle(handle).
// (headers: <windows.h>, <hidsdi.h>; link against: hid.lib)
//
// IMPORTANT: as with MacKeyboardTransport, this class must not know the
// format of Zuoya command payloads — only raw reports (core/Protocol/
// KeyboardProtocol.h remains platform-independent and is already ready to
// be used on top of this transport without changes).
// ---------------------------------------------------------------------------
class WindowsKeyboardTransport final : public core::IKeyboardTransport {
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

} // namespace zuoya::platform::windows
