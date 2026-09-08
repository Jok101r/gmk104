#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

#include "core/Error/Result.h"
#include "core/Transport/DeviceInfo.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// IKeyboardTransport
//
// Platform-independent interface for low-level exchange with a HID device.
// Knows nothing about the meaning of the Zuoya protocol bytes — this is a
// pure transport (open/close/read/write/feature reports). Parsing/building
// commands is done by the DeviceProtocol layer above it (see Phase 4 /
// spec section 11).
//
// Concrete implementations (Phase 1: Mock only; Phase 2+: Mac/Windows/Linux):
//   - MacKeyboardTransport      (IOKit HID Manager)
//   - WindowsKeyboardTransport  (Windows HID API / SetupAPI)
//   - LinuxKeyboardTransport    (hidraw / libhidapi / udev)
//   - MockKeyboardTransport     (in-memory, for tests and development without a device)
// ---------------------------------------------------------------------------
class IKeyboardTransport {
public:
    virtual ~IKeyboardTransport() = default;

    [[nodiscard]] virtual Result<void> open(const DeviceInfo& device) = 0;
    virtual void close() = 0;

    [[nodiscard]] virtual bool isOpen() const = 0;
    [[nodiscard]] virtual const DeviceInfo& deviceInfo() const = 0;

    // Blocking (with timeout) read of a single HID input report.
    // Returns the empty Result<void> equivalent via a zero-length vector
    // on timeout without a connection error — the calling code decides
    // whether to treat that as an error in a given context.
    [[nodiscard]] virtual Result<std::vector<uint8_t>> read(
        std::chrono::milliseconds timeout) = 0;

    // Write a HID output report.
    [[nodiscard]] virtual Result<void> write(
        const std::vector<uint8_t>& data) = 0;

    // Feature report — get/set. Many keyboard configuration protocols
    // use feature reports specifically for synchronous reading/writing
    // of settings (as opposed to asynchronous input/output reports).
    [[nodiscard]] virtual Result<std::vector<uint8_t>> getFeatureReport(
        uint8_t reportId,
        size_t size) = 0;

    [[nodiscard]] virtual Result<void> setFeatureReport(
        const std::vector<uint8_t>& data) = 0;
};

} // namespace zuoya::core
