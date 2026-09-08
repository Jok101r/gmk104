#pragma once

#include <deque>
#include <functional>
#include <mutex>

#include "core/Transport/IKeyboardTransport.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// MockKeyboardTransport
//
// In-memory implementation of IKeyboardTransport for:
//   - protocol unit tests (without a real device);
//   - UI development before protocol research is complete (Phase 3);
//   - replaying recorded hex exchanges (protocol fixtures,
//     see spec section 47 / TESTING.md).
//
// Behavior is fully controlled by the test/calling code via:
//   - queueInboundReport()   — what the next read()/getFeatureReport() returns;
//   - onWrite callback       — intercepts write()/setFeatureReport() calls to
//                              inspect the bytes sent, or to construct a
//                              "response" dynamically (e.g. an echo with the
//                              first byte modified).
//
// Contains NO information about the actual Zuoya GMK104 protocol — this is
// a mandatory constraint of the spec (section 48, item 1): until commands
// are confirmed by real data, the mock must not assume their format.
// ---------------------------------------------------------------------------
class MockKeyboardTransport final : public IKeyboardTransport {
public:
    using WriteObserver = std::function<void(const std::vector<uint8_t>& data)>;

    MockKeyboardTransport();
    ~MockKeyboardTransport() override;

    [[nodiscard]] Result<void> open(const DeviceInfo& device) override;
    void close() override;

    [[nodiscard]] bool isOpen() const override;
    [[nodiscard]] const DeviceInfo& deviceInfo() const override;

    [[nodiscard]] Result<std::vector<uint8_t>> read(
        std::chrono::milliseconds timeout) override;

    [[nodiscard]] Result<void> write(const std::vector<uint8_t>& data) override;

    [[nodiscard]] Result<std::vector<uint8_t>> getFeatureReport(
        uint8_t reportId, size_t size) override;

    [[nodiscard]] Result<void> setFeatureReport(
        const std::vector<uint8_t>& data) override;

    // --- Test-only control surface ---------------------------------------

    // Enqueues a report that will be returned by the next read().
    void queueInboundReport(std::vector<uint8_t> report);

    // Enqueues a report that will be returned by the next getFeatureReport().
    void queueFeatureReport(std::vector<uint8_t> report);

    // Subscription to all write()/setFeatureReport() calls (for checking in
    // tests which bytes "went to the device").
    void setWriteObserver(WriteObserver observer);

    // Simulates a dropped connection (for tests of DeviceManager's reconnect logic).
    void simulateDisconnect();

    // If true — open() will return a DeviceNotFound error.
    void setFailNextOpen(bool shouldFail);

    // The next `times` calls to write() will return ErrorCode::WriteFailed
    // (without recording the report or invoking writeObserver), after which
    // behavior returns to normal. Used for testing CommandQueue's retry on
    // WriteFailed (see CommandQueueTest.cpp) — reproduces a real case
    // observed on live hardware: IOHIDDeviceSetReport sometimes returns
    // kIOReturnNotWritable transiently, see PROTOCOL.md.
    void setFailNextWrites(int times);

    [[nodiscard]] std::vector<std::vector<uint8_t>> writtenReports() const;

private:
    mutable std::mutex mutex_;

    bool isOpen_ = false;
    bool failNextOpen_ = false;
    int failNextWrites_ = 0;
    DeviceInfo deviceInfo_;

    std::deque<std::vector<uint8_t>> inboundQueue_;
    std::deque<std::vector<uint8_t>> featureQueue_;
    std::vector<std::vector<uint8_t>> writtenReports_;

    WriteObserver writeObserver_;
};

} // namespace zuoya::core
