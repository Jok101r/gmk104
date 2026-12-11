#pragma once
#include "core/DeviceDiscovery/IDeviceDiscovery.h"
#include <vector>

namespace zuoya::platform::windows {

class WindowsDeviceDiscovery final : public core::IDeviceDiscovery {
public:
    [[nodiscard]] core::Result<std::vector<core::DeviceInfo>> listDevices() const override;
};

} // namespace zuoya::platform::windows