#include "WindowsDeviceDiscovery.h"
#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>
#include <string>
#include <array>

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

namespace zuoya::platform::windows {

core::Result<std::vector<core::DeviceInfo>> WindowsDeviceDiscovery::listDevices() const {
    constexpr uint16_t kVendorId = 0x320F;
    constexpr std::array<uint16_t, 2> kProductIds = {0x5055, 0x5088};  // проводной и 2.4G

    const GUID hidGuid = {0x4D1E55B2, 0xF16F, 0x11CF, {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}};
    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return core::Error{core::ErrorCode::DeviceNotFound, "SetupDiGetClassDevs failed"};
    }

    std::vector<core::DeviceInfo> result;
    SP_DEVICE_INTERFACE_DATA ifData{};
    ifData.cbSize = sizeof(ifData);

    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, i, &ifData); ++i) {
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifData, nullptr, 0, &requiredSize, nullptr);
        
        std::vector<uint8_t> buf(requiredSize);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifData, detail, requiredSize, nullptr, nullptr)) {
            continue;
        }

        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attrs{};
        attrs.Size = sizeof(attrs);
        if (HidD_GetAttributes(h, &attrs)) {
            // Проверяем VID и список поддерживаемых PID
            bool isZuoya = false;
            for (uint16_t pid : kProductIds) {
                if (attrs.VendorID == kVendorId && attrs.ProductID == pid) {
                    isZuoya = true;
                    break;
                }
            }

            if (isZuoya) {
                PHIDP_PREPARSED_DATA preparsed = nullptr;
                if (HidD_GetPreparsedData(h, &preparsed)) {
                    HIDP_CAPS caps{};
                    if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                        core::DeviceInfo info;
                        info.vendorId = attrs.VendorID;
                        info.productId = attrs.ProductID;
                        info.usagePage = caps.UsagePage;
                        info.usage = caps.Usage;
                        
                        int len = WideCharToMultiByte(CP_UTF8, 0, detail->DevicePath, -1, nullptr, 0, nullptr, nullptr);
                        std::string path(len - 1, '\0');
                        WideCharToMultiByte(CP_UTF8, 0, detail->DevicePath, -1, path.data(), len, nullptr, nullptr);
                        info.interfacePath = path;

                        wchar_t mfr[128] = {}, prod[128] = {};
                        if (HidD_GetManufacturerString(h, mfr, sizeof(mfr))) {
                            int mLen = WideCharToMultiByte(CP_UTF8, 0, mfr, -1, nullptr, 0, nullptr, nullptr);
                            info.manufacturer.resize(mLen - 1);
                            WideCharToMultiByte(CP_UTF8, 0, mfr, -1, info.manufacturer.data(), mLen, nullptr, nullptr);
                        }
                        if (HidD_GetProductString(h, prod, sizeof(prod))) {
                            int pLen = WideCharToMultiByte(CP_UTF8, 0, prod, -1, nullptr, 0, nullptr, nullptr);
                            info.product.resize(pLen - 1);
                            WideCharToMultiByte(CP_UTF8, 0, prod, -1, info.product.data(), pLen, nullptr, nullptr);
                        }

                        result.push_back(std::move(info));
                    }
                    HidD_FreePreparsedData(preparsed);
                }
            }
        }
        CloseHandle(h);
    }

    SetupDiDestroyDeviceInfoList(devInfo);
    return result;
}

} // namespace zuoya::platform::windows