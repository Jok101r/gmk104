#include <gtest/gtest.h>

#include "core/Transport/MockKeyboardTransport.h"

using zuoya::core::DeviceInfo;
using zuoya::core::ErrorCode;
using zuoya::core::MockKeyboardTransport;

namespace {

DeviceInfo makeTestDevice() {
    DeviceInfo info;
    info.vendorId = 0x1234;   // arbitrary test value, NOT the real Zuoya VID
    info.productId = 0x5678;  // arbitrary test value, NOT the real Zuoya PID
    info.interfacePath = "/mock/test-device";
    info.manufacturer = "MockManufacturer";
    info.product = "MockKeyboard";
    return info;
}

} // namespace

TEST(MockKeyboardTransportTest, OpenSucceedsAndReportsOpenState) {
    MockKeyboardTransport transport;
    EXPECT_FALSE(transport.isOpen());

    auto result = transport.open(makeTestDevice());

    EXPECT_TRUE(result.hasValue());
    EXPECT_TRUE(transport.isOpen());
    EXPECT_EQ(transport.deviceInfo().vendorId, 0x1234);
}

TEST(MockKeyboardTransportTest, DoubleOpenFails) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());

    auto second = transport.open(makeTestDevice());
    EXPECT_TRUE(second.hasError());
    EXPECT_EQ(second.error().code, ErrorCode::DeviceAlreadyOpen);
}

TEST(MockKeyboardTransportTest, ForcedOpenFailureReturnsDeviceNotFound) {
    MockKeyboardTransport transport;
    transport.setFailNextOpen(true);

    auto result = transport.open(makeTestDevice());
    EXPECT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotFound);
    EXPECT_FALSE(transport.isOpen());
}

TEST(MockKeyboardTransportTest, ReadWithoutQueuedReportTimesOut) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());

    auto result = transport.read(std::chrono::milliseconds(10));
    EXPECT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::Timeout);
}

TEST(MockKeyboardTransportTest, ReadReturnsQueuedReportInOrder) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());

    transport.queueInboundReport({0x01, 0x02, 0x03});
    transport.queueInboundReport({0xAA, 0xBB});

    auto first = transport.read(std::chrono::milliseconds(10));
    ASSERT_TRUE(first.hasValue());
    EXPECT_EQ(first.value(), (std::vector<uint8_t>{0x01, 0x02, 0x03}));

    auto second = transport.read(std::chrono::milliseconds(10));
    ASSERT_TRUE(second.hasValue());
    EXPECT_EQ(second.value(), (std::vector<uint8_t>{0xAA, 0xBB}));
}

TEST(MockKeyboardTransportTest, ReadFailsWhenNotOpen) {
    MockKeyboardTransport transport;
    auto result = transport.read(std::chrono::milliseconds(10));
    EXPECT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
}

TEST(MockKeyboardTransportTest, WriteRecordsReportsAndNotifiesObserver) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());

    std::vector<uint8_t> observed;
    transport.setWriteObserver([&observed](const std::vector<uint8_t>& data) {
        observed = data;
    });

    auto result = transport.write({0x10, 0x20, 0x30});
    EXPECT_TRUE(result.hasValue());
    EXPECT_EQ(observed, (std::vector<uint8_t>{0x10, 0x20, 0x30}));

    const auto written = transport.writtenReports();
    ASSERT_EQ(written.size(), 1u);
    EXPECT_EQ(written[0], (std::vector<uint8_t>{0x10, 0x20, 0x30}));
}

TEST(MockKeyboardTransportTest, GetFeatureReportReturnsQueuedDataOrZeroFilled) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());

    // No queued feature report -> zero-filled buffer of requested size.
    auto empty = transport.getFeatureReport(0x01, 4);
    ASSERT_TRUE(empty.hasValue());
    EXPECT_EQ(empty.value(), (std::vector<uint8_t>{0, 0, 0, 0}));

    transport.queueFeatureReport({0x01, 0x82, 0x10, 0x01});
    auto queued = transport.getFeatureReport(0x01, 4);
    ASSERT_TRUE(queued.hasValue());
    EXPECT_EQ(queued.value(), (std::vector<uint8_t>{0x01, 0x82, 0x10, 0x01}));
}

TEST(MockKeyboardTransportTest, SetFeatureReportIsRecordedAsWrite) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());

    auto result = transport.setFeatureReport({0x01, 0x02});
    EXPECT_TRUE(result.hasValue());
    EXPECT_EQ(transport.writtenReports().size(), 1u);
}

TEST(MockKeyboardTransportTest, SimulateDisconnectClosesConnection) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());
    ASSERT_TRUE(transport.isOpen());

    transport.simulateDisconnect();
    EXPECT_FALSE(transport.isOpen());

    auto writeResult = transport.write({0x01});
    EXPECT_TRUE(writeResult.hasError());
    EXPECT_EQ(writeResult.error().code, ErrorCode::DeviceNotOpen);
}

TEST(MockKeyboardTransportTest, CloseClearsQueuesAndOpenState) {
    MockKeyboardTransport transport;
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());
    transport.queueInboundReport({0x01});

    transport.close();

    EXPECT_FALSE(transport.isOpen());
    ASSERT_TRUE(transport.open(makeTestDevice()).hasValue());
    auto result = transport.read(std::chrono::milliseconds(10));
    EXPECT_TRUE(result.hasError()); // the queue was cleared on close()
}
