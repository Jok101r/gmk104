#include "platform/linux/LinuxDeviceDiscovery.h"

namespace zuoya::platform::linux_ {

core::Result<std::vector<core::DeviceInfo>> LinuxDeviceDiscovery::listDevices() const {
    return core::Error{core::ErrorCode::NotImplemented,
                        "LinuxDeviceDiscovery is scaffolding only (Phase 12) — real "
                        "udev/hidraw enumeration has not been implemented or tested on real "
                        "Linux hardware yet. See header comment for the intended API."};
}

} // namespace zuoya::platform::linux_
