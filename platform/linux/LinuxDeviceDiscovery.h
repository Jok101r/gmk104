#pragma once

#include "core/DeviceDiscovery/IDeviceDiscovery.h"

namespace zuoya::platform::linux_ {

// ---------------------------------------------------------------------------
// LinuxDeviceDiscovery (Phase 12 — scaffolding, NOT implemented).
//
// See platform/windows/WindowsDeviceDiscovery.h for the same rationale:
// without access to a real Linux machine with the device connected, this
// code cannot be verified, so it honestly returns Error{NotImplemented}
// instead of unverified HID code.
//
// Expected implementation path (see MacDeviceDiscovery.* for the same
// contract — the same set of DeviceInfo fields needs to be populated):
//   - libudev: udev_enumerate_new + udev_enumerate_add_match_subsystem("hidraw")
//     -> enumerate /dev/hidrawN nodes
//   - for each /dev/hidrawN: open() + ioctl(fd, HIDIOCGRAWINFO, &info) ->
//     vendorId/productId (linux/hidraw.h); ioctl(fd, HIDIOCGRDESCSIZE/
//     HIDIOCGRDESC) -> report descriptor -> parse usage/usagePage and
//     report lengths (or use libhidapi, which already does this
//     parsing — probably the preferred path, less custom code to
//     verify).
//   - manufacturer/product — via the device's udev properties
//     (ID_VENDOR/ID_MODEL) or HIDIOCGRAWNAME.
//   - interfacePath = the /dev/hidrawN path.
//
// IMPORTANT (Linux-specific, not present on macOS/Windows): access to
// /dev/hidrawN usually requires either root or udev rules (a udev rule with
// MODE/GROUP) — the real implementation should return
// ErrorCode::PermissionDenied with a clear message rather than silently
// failing when the rule isn't installed (see BUILDING.md — there's already
// a placeholder note about this for the future Linux section).
// ---------------------------------------------------------------------------
class LinuxDeviceDiscovery final : public core::IDeviceDiscovery {
public:
    [[nodiscard]] core::Result<std::vector<core::DeviceInfo>> listDevices() const override;
};

} // namespace zuoya::platform::linux_
