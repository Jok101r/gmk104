#include "core/DeviceDiscovery/MockDeviceDiscovery.h"

namespace zuoya::core {

Result<std::vector<DeviceInfo>> MockDeviceDiscovery::listDevices() const {
    if (failure_) {
        return *failure_;
    }
    return devices_;
}

void MockDeviceDiscovery::setDevices(std::vector<DeviceInfo> devices) {
    devices_ = std::move(devices);
}

void MockDeviceDiscovery::setFailure(Error error) {
    failure_ = std::move(error);
}

void MockDeviceDiscovery::clearFailure() {
    failure_.reset();
}

} // namespace zuoya::core
