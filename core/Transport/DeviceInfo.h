#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace zuoya::core {

// ---------------------------------------------------------------------------
// DeviceInfo
//
// Platform-independent description of a HID device/interface, obtained at
// the discovery stage. IMPORTANT: at this stage (Phase 1) the fields are
// not tied to concrete Zuoya GMK104 VID/PID values — those will be
// determined experimentally in Phase 3 (see PROTOCOL.md after the device
// investigation).
// ---------------------------------------------------------------------------
struct DeviceInfo {
    uint16_t vendorId = 0;
    uint16_t productId = 0;

    std::string manufacturer;
    std::string product;
    std::string serialNumber;

    // Platform-specific path/handle to the concrete HID interface
    // (IOKit registry entry id on macOS, \\?\HID#... on Windows,
    // /dev/hidrawN on Linux). The transport treats this as an opaque string.
    std::string interfacePath;

    // usage / usagePage help distinguish several HID interfaces of the
    // same device from one another (regular keyboard input vs. a
    // vendor-specific configuration interface). Populated at the
    // platform level, if the platform API provides them.
    std::optional<uint16_t> usagePage;
    std::optional<uint16_t> usage;

    std::optional<uint16_t> reportInputLength;
    std::optional<uint16_t> reportOutputLength;
    std::optional<uint16_t> reportFeatureLength;

    [[nodiscard]] bool isValid() const noexcept {
        return vendorId != 0 && productId != 0 && !interfacePath.empty();
    }
};

} // namespace zuoya::core
