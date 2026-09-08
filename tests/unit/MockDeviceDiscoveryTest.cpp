#include <gtest/gtest.h>

#include "core/DeviceDiscovery/MockDeviceDiscovery.h"

using zuoya::core::DeviceInfo;
using zuoya::core::Error;
using zuoya::core::ErrorCode;
using zuoya::core::MockDeviceDiscovery;

TEST(MockDeviceDiscoveryTest, ReturnsEmptyListByDefault) {
    MockDeviceDiscovery discovery;
    auto result = discovery.listDevices();
    ASSERT_TRUE(result.hasValue());
    EXPECT_TRUE(result.value().empty());
}

TEST(MockDeviceDiscoveryTest, ReturnsConfiguredDevices) {
    MockDeviceDiscovery discovery;

    DeviceInfo device;
    device.vendorId = 0x1111;
    device.productId = 0x2222;
    device.product = "Test Keyboard";
    discovery.setDevices({device});

    auto result = discovery.listDevices();
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().size(), 1u);
    EXPECT_EQ(result.value()[0].vendorId, 0x1111);
    EXPECT_EQ(result.value()[0].product, "Test Keyboard");
}

TEST(MockDeviceDiscoveryTest, ReturnsConfiguredFailure) {
    MockDeviceDiscovery discovery;
    discovery.setFailure(Error{ErrorCode::PermissionDenied, "no HID access"});

    auto result = discovery.listDevices();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::PermissionDenied);
}

TEST(MockDeviceDiscoveryTest, ClearFailureRestoresConfiguredDevices) {
    MockDeviceDiscovery discovery;
    DeviceInfo device;
    device.vendorId = 0x3333;
    discovery.setDevices({device});
    discovery.setFailure(Error{ErrorCode::Unknown, "temporary"});

    ASSERT_TRUE(discovery.listDevices().hasError());

    discovery.clearFailure();
    auto result = discovery.listDevices();
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().size(), 1u);
    EXPECT_EQ(result.value()[0].vendorId, 0x3333);
}
