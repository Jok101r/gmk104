#include "WindowsKeyboardTransport.h"
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <thread>
#include <vector>
#include <iostream>

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

namespace zuoya::platform::windows {

WindowsKeyboardTransport::~WindowsKeyboardTransport() {
    close();
}

std::wstring WindowsKeyboardTransport::findDevicePath(uint16_t vid, uint16_t pid, std::optional<uint16_t> usagePage, std::optional<uint16_t> usage) {
    const GUID hidGuid = {0x4D1E55B2, 0xF16F, 0x11CF, {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}};
    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) return {};

    SP_DEVICE_INTERFACE_DATA ifData{};
    ifData.cbSize = sizeof(ifData);

    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, i, &ifData); ++i) {
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifData, nullptr, 0, &requiredSize, nullptr);
        std::vector<uint8_t> buf(requiredSize);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifData, detail, requiredSize, nullptr, nullptr)) continue;

        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attrs{};
        attrs.Size = sizeof(attrs);
        bool match = false;
        if (HidD_GetAttributes(h, &attrs) && attrs.VendorID == vid && attrs.ProductID == pid) {
            PHIDP_PREPARSED_DATA preparsed = nullptr;
            if (HidD_GetPreparsedData(h, &preparsed)) {
                HIDP_CAPS caps{};
                if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                    bool pageMatch = !usagePage.has_value() || caps.UsagePage == usagePage.value();
                    bool usageMatch = !usage.has_value() || caps.Usage == usage.value();
                    if (pageMatch && usageMatch) {
                        match = true;
                    }
                }
                HidD_FreePreparsedData(preparsed);
            }
        }
        CloseHandle(h);

        if (match) {
            std::wstring path = detail->DevicePath;
            SetupDiDestroyDeviceInfoList(devInfo);
            return path;
        }
    }
    SetupDiDestroyDeviceInfoList(devInfo);
    return {};
}

core::Result<void> WindowsKeyboardTransport::open(const core::DeviceInfo& device) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ != INVALID_HANDLE_VALUE) return {};

    std::cout << "[DEBUG] Opening device: VID=0x" << std::hex << device.vendorId 
              << " PID=0x" << device.productId;
    if (device.usagePage.has_value()) std::cout << " UsagePage=0x" << device.usagePage.value();
    if (device.usage.has_value()) std::cout << " Usage=0x" << device.usage.value();
    std::cout << std::dec << std::endl;

    auto path = findDevicePath(device.vendorId, device.productId, device.usagePage, device.usage);
    if (path.empty()) {
        return core::Error{core::ErrorCode::DeviceNotFound, "HID interface not found"};
    }

    // УБРАЛИ FILE_FLAG_OVERLAPPED — используем синхронный режим
    handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                          nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle_ == INVALID_HANDLE_VALUE) {
        return core::Error{core::ErrorCode::OpenFailed, "CreateFile failed"};
    }

    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (!HidD_GetPreparsedData(handle_, &preparsed)) {
        close();
        return core::Error{core::ErrorCode::OpenFailed, "HidD_GetPreparsedData failed"};
    }
    
    HIDP_CAPS caps{};
    if (HidP_GetCaps(preparsed, &caps) != HIDP_STATUS_SUCCESS) {
        HidD_FreePreparsedData(preparsed);
        close();
        return core::Error{core::ErrorCode::OpenFailed, "HidP_GetCaps failed"};
    }
    
    inputReportSize_ = caps.InputReportByteLength;
    outputReportSize_ = caps.OutputReportByteLength;
    
	// Основной VIA-канал (usagePage 0xFF60) использует Report ID 0x00 —
    // его надо отрезать, чтобы эхо команды попало в raw[0].
    // Экранный канал (0xFF1C) использует Report ID 0x04, и протокол
    // (ScreenProtocol/валидаторы DeviceManager) ожидает полный отчёт:
    // эхо команды находится в raw[3], считая от байта ID.
    stripReportId_ = !(device.usagePage.has_value() &&
                       *device.usagePage == 0xFF1C);
					   
    std::cout << "[DEBUG] Report sizes - Input: " << inputReportSize_ 
              << ", Output: " << outputReportSize_ 
              << ", Feature: " << caps.FeatureReportByteLength << std::endl;
    
    HidD_FreePreparsedData(preparsed);

    info_ = device;
    return {};
}

void WindowsKeyboardTransport::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }
}

bool WindowsKeyboardTransport::isOpen() const {
    return handle_ != INVALID_HANDLE_VALUE;
}

const core::DeviceInfo& WindowsKeyboardTransport::deviceInfo() const {
    return info_;
}

core::Result<std::vector<uint8_t>> WindowsKeyboardTransport::read(std::chrono::milliseconds timeout) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ == INVALID_HANDLE_VALUE) return core::Error{core::ErrorCode::DeviceNotOpen, "Device not open"};

    std::vector<uint8_t> buf(inputReportSize_);
    DWORD bytesRead = 0;
    
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ReadFile(handle_, buf.data(), static_cast<DWORD>(buf.size()), &bytesRead, nullptr)) {
            if (bytesRead > 0) {
                std::cout << "[DEBUG] read() got " << bytesRead << " bytes: ";
                for (DWORD i = 0; i < bytesRead && i < 16; ++i) {
                    printf("%02X ", buf[i]);
                }
                if (bytesRead > 16) std::cout << "...";
                std::cout << std::endl;
                
                buf.resize(bytesRead);
				// Убираем Report ID только для основного VIA-канала (ID=0x00).
				// Для экранного канала (ID=0x04) первый байт — часть протокола!
				if (stripReportId_ && !buf.empty()) {
					buf.erase(buf.begin());
				}
				return buf;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    
    std::cout << "[DEBUG] read() timeout after " << timeout.count() << "ms" << std::endl;
    return std::vector<uint8_t>{};
}

core::Result<void> WindowsKeyboardTransport::write(const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ == INVALID_HANDLE_VALUE) return core::Error{core::ErrorCode::DeviceNotOpen, "Device not open"};

    std::vector<uint8_t> buf;
    
    // Если размер данных в точности равен размеру отчета, значит Report ID (0x00) 
    // УЖЕ включен в эти данные (как в 64-байтных пакетах экранного канала).
    if (data.size() == outputReportSize_) {
        buf = data;
    } 
    // Иначе добавляем Report ID 0x00 в начало (как в 32-байтных пакетах основного VIA канала).
    else if (data.size() + 1 <= outputReportSize_) {
        buf.resize(outputReportSize_, 0);
        buf[0] = 0x00;
        std::copy(data.begin(), data.end(), buf.begin() + 1);
    } 
    else {
        return core::Error{core::ErrorCode::WriteFailed, "Write buffer too large"};
    }

    DWORD written = 0;
    if (!WriteFile(handle_, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr)) {
        DWORD err = GetLastError();
        return core::Error{core::ErrorCode::WriteFailed, "WriteFile failed, error=" + std::to_string(err)};
    }
    
    return {};
}

core::Result<std::vector<uint8_t>> WindowsKeyboardTransport::getFeatureReport(uint8_t reportId, size_t size) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ == INVALID_HANDLE_VALUE) return core::Error{core::ErrorCode::DeviceNotOpen, "Device not open"};

    std::vector<uint8_t> buf(size + 1);
    buf[0] = reportId;
    if (!HidD_GetFeature(handle_, buf.data(), static_cast<DWORD>(buf.size()))) {
        return core::Error{core::ErrorCode::ReadFailed, "HidD_GetFeature failed"};
    }
    return buf;
}

core::Result<void> WindowsKeyboardTransport::setFeatureReport(const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ == INVALID_HANDLE_VALUE) return core::Error{core::ErrorCode::DeviceNotOpen, "Device not open"};
    if (data.empty()) return core::Error{core::ErrorCode::WriteFailed, "Empty feature report"};

    std::vector<uint8_t> mutableData = data;
    if (!HidD_SetFeature(handle_, mutableData.data(), static_cast<DWORD>(mutableData.size()))) {
        return core::Error{core::ErrorCode::WriteFailed, "HidD_SetFeature failed"};
    }
    return {};
}

} // namespace zuoya::platform::windows