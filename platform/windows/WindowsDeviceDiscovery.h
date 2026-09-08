#pragma once

#include "core/DeviceDiscovery/IDeviceDiscovery.h"

namespace zuoya::platform::windows {

// ---------------------------------------------------------------------------
// WindowsDeviceDiscovery (Phase 12 — scaffolding, NOT implemented).
//
// This compilation unit is only compiled under WIN32 (see
// platform/CMakeLists.txt) — the current (macOS) development machine has no
// way to build and, most importantly, RUN and verify real Win32 HID code,
// so there is deliberately NO attempt here to write "probably correct"
// HID code without the ability to test it (the same principle as the ban
// on inventing the device protocol — spec, section 48: don't pretend
// something has been verified when it hasn't).
//
// listDevices() currently returns Error{NotImplemented}. Once access to a
// real Windows machine is available, the implementation should mirror the
// contract of MacDeviceDiscovery (platform/macos/MacDeviceDiscovery.*):
// enumerate ALL HID devices in the system without filtering by Zuoya
// (filtering happens at the core::DeviceFilter level), populating
// DeviceInfo::{vendorId, productId, manufacturer, product, interfacePath,
// usagePage, usage, reportInputLength/OutputLength/FeatureLength}.
//
// Expected API set (the standard path for user-mode HID enumeration on Windows):
//   - SetupDiGetClassDevs(&GUID_DEVINTERFACE_HID, ..., DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)
//   - SetupDiEnumDeviceInterfaces / SetupDiGetDeviceInterfaceDetail -> path \\?\HID#...
//   - CreateFile(path, ...) -> HANDLE
//   - HidD_GetAttributes(handle, &HIDD_ATTRIBUTES) -> VendorID/ProductID
//   - HidD_GetManufacturerString / HidD_GetProductString -> manufacturer/product
//   - HidD_GetPreparsedData + HidP_GetCaps -> usage/usagePage/report lengths
//   - CloseHandle(handle)
// (headers: <windows.h>, <setupapi.h>, <hidsdi.h>, <hidpi.h>;
//  link against: setupapi.lib, hid.lib — see TODO in platform/windows/CMakeLists.txt)
// ---------------------------------------------------------------------------
class WindowsDeviceDiscovery final : public core::IDeviceDiscovery {
public:
    [[nodiscard]] core::Result<std::vector<core::DeviceInfo>> listDevices() const override;
};

} // namespace zuoya::platform::windows
