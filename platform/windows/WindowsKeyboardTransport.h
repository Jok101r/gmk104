#pragma once
#include "core/Transport/IKeyboardTransport.h"
#include <windows.h>
#include <hidsdi.h>
#include <mutex>

namespace zuoya::platform::windows {

class WindowsKeyboardTransport final : public core::IKeyboardTransport {
public:
    WindowsKeyboardTransport() = default;
    ~WindowsKeyboardTransport() override;

    WindowsKeyboardTransport(const WindowsKeyboardTransport&) = delete;
    WindowsKeyboardTransport& operator=(const WindowsKeyboardTransport&) = delete;

    [[nodiscard]] core::Result<void> open(const core::DeviceInfo& device) override;
    void close() override;
    [[nodiscard]] bool isOpen() const override;
    [[nodiscard]] const core::DeviceInfo& deviceInfo() const override;

    [[nodiscard]] core::Result<std::vector<uint8_t>> read(std::chrono::milliseconds timeout) override;
    [[nodiscard]] core::Result<void> write(const std::vector<uint8_t>& data) override;
    [[nodiscard]] core::Result<std::vector<uint8_t>> getFeatureReport(uint8_t reportId, size_t size) override;
    [[nodiscard]] core::Result<void> setFeatureReport(const std::vector<uint8_t>& data) override;

private:
    static std::wstring findDevicePath(uint16_t vid, uint16_t pid, std::optional<uint16_t> usagePage, std::optional<uint16_t> usage);

    HANDLE handle_ = INVALID_HANDLE_VALUE;
    core::DeviceInfo info_;
    std::mutex mutex_;
    DWORD inputReportSize_ = 0;
    DWORD outputReportSize_ = 0;
	bool stripReportId_ = true;   // ← НОВАЯ СТРОКА
};

} // namespace zuoya::platform::windows