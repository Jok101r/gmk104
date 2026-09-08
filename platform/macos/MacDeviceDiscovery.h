#pragma once

#include <memory>
#include <vector>

#include "core/DeviceDiscovery/IDeviceDiscovery.h"
#include "core/Error/Result.h"
#include "core/Transport/DeviceInfo.h"

namespace zuoya::platform::macos {

// ---------------------------------------------------------------------------
// MacDeviceDiscovery
//
// Enumerates HID devices via IOHIDManager with an empty device-matching
// dictionary (i.e. literally ALL HID devices in the system — including the
// built-in macOS keyboard, mouse, etc.). Filtering for the Zuoya GMK104 is
// deliberately NOT done here — see core::DeviceFilter — so that this class
// remains usable for the diagnostic "show absolutely everything" mode (spec,
// section 5).
// ---------------------------------------------------------------------------
class MacDeviceDiscovery final : public core::IDeviceDiscovery {
public:
    MacDeviceDiscovery();
    ~MacDeviceDiscovery() override;

    [[nodiscard]] core::Result<std::vector<core::DeviceInfo>> listDevices() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace zuoya::platform::macos
