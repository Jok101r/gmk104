#pragma once

#include <vector>

#include "core/Error/Result.h"
#include "core/Transport/DeviceInfo.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// IDeviceDiscovery
//
// Platform-independent contract for enumerating HID devices. Intentionally
// returns ALL HID devices found on the system, without filtering by
// Zuoya GMK104 — filtering is performed separately via DeviceFilter.
//
// This separation matters for diagnostic mode (spec, section 5): the tool
// must be able to "enumerate all HID devices" so the user can identify
// the right one manually while the keyboard's VID/PID are not yet confirmed.
//
// Implementations:
//   - MacDeviceDiscovery      (IOHIDManager, Phase 2)
//   - WindowsDeviceDiscovery  (SetupAPI/hid.dll, Phase 12)
//   - LinuxDeviceDiscovery    (udev/libhidapi, Phase 12)
//   - MockDeviceDiscovery     (for tests and UI development without a device)
// ---------------------------------------------------------------------------
class IDeviceDiscovery {
public:
    virtual ~IDeviceDiscovery() = default;

    [[nodiscard]] virtual Result<std::vector<DeviceInfo>> listDevices() const = 0;
};

} // namespace zuoya::core
