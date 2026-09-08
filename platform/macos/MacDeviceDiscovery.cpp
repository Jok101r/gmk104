#include "platform/macos/MacDeviceDiscovery.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>

#include <cstring>
#include <optional>
#include <sstream>

namespace zuoya::platform::macos {

namespace {

std::string cfStringToStd(CFStringRef ref) {
    if (!ref) {
        return {};
    }
    const CFIndex length = CFStringGetLength(ref);
    const CFIndex maxSize = CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8) + 1;
    std::string buffer(static_cast<size_t>(maxSize), '\0');
    if (!CFStringGetCString(ref, buffer.data(), maxSize, kCFStringEncodingUTF8)) {
        return {};
    }
    buffer.resize(std::strlen(buffer.c_str()));
    return buffer;
}

std::optional<std::string> getStringProperty(IOHIDDeviceRef device, CFStringRef key) {
    CFTypeRef value = IOHIDDeviceGetProperty(device, key);
    if (!value || CFGetTypeID(value) != CFStringGetTypeID()) {
        return std::nullopt;
    }
    return cfStringToStd(static_cast<CFStringRef>(value));
}

std::optional<int32_t> getIntProperty(IOHIDDeviceRef device, CFStringRef key) {
    CFTypeRef value = IOHIDDeviceGetProperty(device, key);
    if (!value || CFGetTypeID(value) != CFNumberGetTypeID()) {
        return std::nullopt;
    }
    int32_t result = 0;
    if (!CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt32Type, &result)) {
        return std::nullopt;
    }
    return result;
}

core::DeviceInfo toDeviceInfo(IOHIDDeviceRef device) {
    core::DeviceInfo info;

    if (auto vid = getIntProperty(device, CFSTR(kIOHIDVendorIDKey))) {
        info.vendorId = static_cast<uint16_t>(*vid);
    }
    if (auto pid = getIntProperty(device, CFSTR(kIOHIDProductIDKey))) {
        info.productId = static_cast<uint16_t>(*pid);
    }

    info.manufacturer = getStringProperty(device, CFSTR(kIOHIDManufacturerKey)).value_or("");
    info.product = getStringProperty(device, CFSTR(kIOHIDProductKey)).value_or("");
    info.serialNumber = getStringProperty(device, CFSTR(kIOHIDSerialNumberKey)).value_or("");

    if (auto usagePage = getIntProperty(device, CFSTR(kIOHIDPrimaryUsagePageKey))) {
        info.usagePage = static_cast<uint16_t>(*usagePage);
    }
    if (auto usage = getIntProperty(device, CFSTR(kIOHIDPrimaryUsageKey))) {
        info.usage = static_cast<uint16_t>(*usage);
    }

    if (auto maxIn = getIntProperty(device, CFSTR(kIOHIDMaxInputReportSizeKey))) {
        info.reportInputLength = static_cast<uint16_t>(*maxIn);
    }
    if (auto maxOut = getIntProperty(device, CFSTR(kIOHIDMaxOutputReportSizeKey))) {
        info.reportOutputLength = static_cast<uint16_t>(*maxOut);
    }
    if (auto maxFeature = getIntProperty(device, CFSTR(kIOHIDMaxFeatureReportSizeKey))) {
        info.reportFeatureLength = static_cast<uint16_t>(*maxFeature);
    }

    // IOHIDLocationIDKey is stable for a specific physical USB port and
    // distinguishes multiple HID interfaces of the same device from one
    // another (a regular keyboard input interface vs. a vendor-specific
    // configuration interface) — this is critical for devices like the
    // Zuoya GMK104, which almost certainly expose several HID interfaces
    // simultaneously. THIS IS NOT VID/PID and not a protocol assumption —
    // purely a platform-level interface identifier.
    if (auto location = getIntProperty(device, CFSTR(kIOHIDLocationIDKey))) {
        std::ostringstream oss;
        oss << "loc:" << *location;
        info.interfacePath = oss.str();
    }

    return info;
}

} // namespace

struct MacDeviceDiscovery::Impl {
    IOHIDManagerRef manager = nullptr;

    Impl() {
        manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
        IOHIDManagerSetDeviceMatching(manager, nullptr); // matching all HID devices
        IOHIDManagerOpen(manager, kIOHIDOptionsTypeNone);
    }

    ~Impl() {
        if (manager) {
            IOHIDManagerClose(manager, kIOHIDOptionsTypeNone);
            CFRelease(manager);
        }
    }
};

MacDeviceDiscovery::MacDeviceDiscovery() : impl_(std::make_unique<Impl>()) {}
MacDeviceDiscovery::~MacDeviceDiscovery() = default;

core::Result<std::vector<core::DeviceInfo>> MacDeviceDiscovery::listDevices() const {
    CFSetRef deviceSet = IOHIDManagerCopyDevices(impl_->manager);
    if (!deviceSet) {
        return std::vector<core::DeviceInfo>{}; // no HID devices found — not an error
    }

    const CFIndex count = CFSetGetCount(deviceSet);
    std::vector<CFTypeRef> rawDevices(static_cast<size_t>(count));
    CFSetGetValues(deviceSet, rawDevices.data());

    std::vector<core::DeviceInfo> result;
    result.reserve(static_cast<size_t>(count));
    for (CFTypeRef raw : rawDevices) {
        auto device = static_cast<IOHIDDeviceRef>(const_cast<void*>(raw));
        result.push_back(toDeviceInfo(device));
    }

    CFRelease(deviceSet);
    return result;
}

} // namespace zuoya::platform::macos
