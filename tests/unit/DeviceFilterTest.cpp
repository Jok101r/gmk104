#include <gtest/gtest.h>

#include "core/Transport/DeviceFilter.h"

using zuoya::core::DeviceFilter;
using zuoya::core::DeviceInfo;

namespace {

DeviceInfo makeDevice(uint16_t vid, uint16_t pid, std::string manufacturer, std::string product) {
    DeviceInfo info;
    info.vendorId = vid;
    info.productId = pid;
    info.manufacturer = std::move(manufacturer);
    info.product = std::move(product);
    info.interfacePath = "loc:1";
    return info;
}

} // namespace

TEST(DeviceFilterTest, EmptyFilterMatchesAnyDevice) {
    DeviceFilter filter;
    EXPECT_TRUE(filter.matches(makeDevice(0x1234, 0x5678, "Acme", "Widget")));
}

TEST(DeviceFilterTest, VendorIdMustMatchExactly) {
    DeviceFilter filter;
    filter.vendorId = 0x1234;

    EXPECT_TRUE(filter.matches(makeDevice(0x1234, 0x0001, "Acme", "Widget")));
    EXPECT_FALSE(filter.matches(makeDevice(0x9999, 0x0001, "Acme", "Widget")));
}

TEST(DeviceFilterTest, ProductIdMustMatchExactly) {
    DeviceFilter filter;
    filter.productId = 0x5678;

    EXPECT_TRUE(filter.matches(makeDevice(0x0001, 0x5678, "Acme", "Widget")));
    EXPECT_FALSE(filter.matches(makeDevice(0x0001, 0x9999, "Acme", "Widget")));
}

TEST(DeviceFilterTest, VendorAndProductIdCombineWithAnd) {
    DeviceFilter filter;
    filter.vendorId = 0x1234;
    filter.productId = 0x5678;

    EXPECT_TRUE(filter.matches(makeDevice(0x1234, 0x5678, "Acme", "Widget")));
    EXPECT_FALSE(filter.matches(makeDevice(0x1234, 0x9999, "Acme", "Widget")));
    EXPECT_FALSE(filter.matches(makeDevice(0x9999, 0x5678, "Acme", "Widget")));
}

TEST(DeviceFilterTest, NameContainsMatchesManufacturerCaseInsensitive) {
    DeviceFilter filter;
    filter.nameContains = "ZUOYA";

    EXPECT_TRUE(filter.matches(makeDevice(0x0001, 0x0002, "zuoya electronics", "GMK104")));
    EXPECT_FALSE(filter.matches(makeDevice(0x0001, 0x0002, "Logitech", "MX Keys")));
}

TEST(DeviceFilterTest, NameContainsMatchesProductCaseInsensitive) {
    DeviceFilter filter;
    filter.nameContains = "gmk104";

    EXPECT_TRUE(filter.matches(makeDevice(0x0001, 0x0002, "Some Vendor", "Zuoya GMK104 Pro")));
    EXPECT_FALSE(filter.matches(makeDevice(0x0001, 0x0002, "Some Vendor", "Other Keyboard")));
}

TEST(DeviceFilterTest, NameContainsRequiresManufacturerOrProductMatch) {
    DeviceFilter filter;
    filter.nameContains = "nomatch";

    EXPECT_FALSE(filter.matches(makeDevice(0x0001, 0x0002, "Acme", "Widget")));
}

TEST(DeviceFilterTest, AllCriteriaCombineWithAnd) {
    DeviceFilter filter;
    filter.vendorId = 0x1234;
    filter.nameContains = "gmk104";

    EXPECT_TRUE(filter.matches(makeDevice(0x1234, 0x0001, "Zuoya", "GMK104")));
    // Correct name, but wrong VID -> does not match.
    EXPECT_FALSE(filter.matches(makeDevice(0x9999, 0x0001, "Zuoya", "GMK104")));
}
