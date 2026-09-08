#pragma once

#include <optional>

#include "core/DeviceDiscovery/IDeviceDiscovery.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// MockDeviceDiscovery
//
// In-memory implementation of IDeviceDiscovery controlled by tests/UI development.
// Allows testing code that depends on discovery (e.g. the future
// DeviceManager, Phase 4) without a real HID stack and without OS coupling.
// ---------------------------------------------------------------------------
class MockDeviceDiscovery final : public IDeviceDiscovery {
public:
    [[nodiscard]] Result<std::vector<DeviceInfo>> listDevices() const override;

    void setDevices(std::vector<DeviceInfo> devices);
    void setFailure(Error error);
    void clearFailure();

private:
    std::vector<DeviceInfo> devices_;
    std::optional<Error> failure_;
};

} // namespace zuoya::core
