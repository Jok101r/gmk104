#include "platform/windows/WindowsDeviceDiscovery.h"

namespace zuoya::platform::windows {

core::Result<std::vector<core::DeviceInfo>> WindowsDeviceDiscovery::listDevices() const {
    return core::Error{core::ErrorCode::NotImplemented,
                        "WindowsDeviceDiscovery is scaffolding only (Phase 12) — real "
                        "SetupAPI/hid.dll enumeration has not been implemented or tested on "
                        "real Windows hardware yet. See header comment for the intended API."};
}

} // namespace zuoya::platform::windows
