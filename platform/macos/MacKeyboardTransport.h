#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>

#include "core/Transport/IKeyboardTransport.h"

namespace zuoya::platform::macos {

// ---------------------------------------------------------------------------
// MacKeyboardTransport
//
// Implementation of IKeyboardTransport on top of IOHIDDevice (IOKit HID Manager).
// The first NON-mock transport implementation in the project (Phase 2).
//
// open() accepts a DeviceInfo obtained from MacDeviceDiscovery (important:
// interfacePath is in the format "loc:<locationId>" — see MacDeviceDiscovery.cpp),
// re-finds the corresponding IOHIDDeviceRef, and opens it.
//
// Input reports are read asynchronously: the device is scheduled on a
// dedicated CFRunLoop in its own thread (IOHIDDeviceRegisterInputReportCallback
// only works within the context of an active run loop), incoming reports
// are pushed into a thread-safe queue, and read(timeout) blocks on a
// condition_variable until data arrives or the timeout expires — this
// semantics matches the IKeyboardTransport::read() contract.
//
// IMPORTANT: this class is a pure transport. It does not know and must not
// know the format of Zuoya command payloads — that will be a separate
// DeviceProtocol layer (Phase 4+), implemented only after the real protocol
// has been confirmed (Phase 3).
// ---------------------------------------------------------------------------
class MacKeyboardTransport final : public core::IKeyboardTransport {
public:
    MacKeyboardTransport();
    ~MacKeyboardTransport() override;

    [[nodiscard]] core::Result<void> open(const core::DeviceInfo& device) override;
    void close() override;

    [[nodiscard]] bool isOpen() const override;
    [[nodiscard]] const core::DeviceInfo& deviceInfo() const override;

    [[nodiscard]] core::Result<std::vector<uint8_t>> read(
        std::chrono::milliseconds timeout) override;

    [[nodiscard]] core::Result<void> write(const std::vector<uint8_t>& data) override;

    [[nodiscard]] core::Result<std::vector<uint8_t>> getFeatureReport(
        uint8_t reportId, size_t size) override;

    [[nodiscard]] core::Result<void> setFeatureReport(
        const std::vector<uint8_t>& data) override;

private:
    static void inputReportCallback(void* context, IOReturn result, void* sender,
                                     IOHIDReportType type, uint32_t reportId,
                                     uint8_t* report, CFIndex reportLength);

    void runLoopThreadMain();
    void pushInboundReport(const uint8_t* data, CFIndex length);

    IOHIDManagerRef manager_ = nullptr;
    IOHIDDeviceRef device_ = nullptr;

    core::DeviceInfo deviceInfo_;
    std::atomic<bool> isOpen_{false};

    std::thread runLoopThread_;
    CFRunLoopRef runLoop_ = nullptr;
    std::mutex runLoopMutex_;
    std::condition_variable runLoopStartedCv_;
    bool runLoopStarted_ = false;

    std::mutex queueMutex_;
    std::condition_variable queueCv_;
    std::deque<std::vector<uint8_t>> inboundQueue_;

    // Default buffer size for an input report. Will be refined with the
    // exact value from the device's report descriptor (DeviceInfo::reportInputLength)
    // once real protocol investigation happens, Phase 3.
    static constexpr size_t kInputBufferSize = 64;
    std::vector<uint8_t> inputReportBuffer_;
};

} // namespace zuoya::platform::macos
