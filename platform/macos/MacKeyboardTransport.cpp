#include "platform/macos/MacKeyboardTransport.h"

#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include "core/Logging/Logger.h"

namespace zuoya::platform::macos {

namespace {

// Extracts the numeric location ID from DeviceInfo::interfacePath ("loc:12345"),
// which was written there by MacDeviceDiscovery. Using a text prefix (rather
// than a bare number) is deliberate — so that in the future different
// interface addressing schemes can be distinguished without changing the
// format of DeviceInfo::interfacePath.
std::optional<int32_t> parseLocationId(const std::string& interfacePath) {
    constexpr std::string_view kPrefix = "loc:";
    if (interfacePath.rfind(kPrefix, 0) != 0) {
        return std::nullopt;
    }
    try {
        return static_cast<int32_t>(std::stol(interfacePath.substr(kPrefix.size())));
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

} // namespace

MacKeyboardTransport::MacKeyboardTransport() : inputReportBuffer_(kInputBufferSize, 0) {}

MacKeyboardTransport::~MacKeyboardTransport() { close(); }

core::Result<void> MacKeyboardTransport::open(const core::DeviceInfo& device) {
    if (isOpen_.load()) {
        return core::Error{core::ErrorCode::DeviceAlreadyOpen, "MacKeyboardTransport already open"};
    }

    const auto locationId = parseLocationId(device.interfacePath);
    if (!locationId) {
        return core::Error{
            core::ErrorCode::DeviceNotFound,
            "Invalid interfacePath (expected MacDeviceDiscovery-style 'loc:<id>')"};
    }

    manager_ = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    IOHIDManagerSetDeviceMatching(manager_, nullptr);
    IOHIDManagerOpen(manager_, kIOHIDOptionsTypeNone);

    CFSetRef deviceSet = IOHIDManagerCopyDevices(manager_);
    if (!deviceSet) {
        CFRelease(manager_);
        manager_ = nullptr;
        return core::Error{core::ErrorCode::DeviceNotFound, "No HID devices present in system"};
    }

    const CFIndex count = CFSetGetCount(deviceSet);
    std::vector<CFTypeRef> devices(static_cast<size_t>(count));
    CFSetGetValues(deviceSet, devices.data());

    // Reads an optional int property of IOHIDDeviceRef (the same pattern as
    // MacDeviceDiscovery::getIntProperty, duplicated here deliberately —
    // this is the only use in this file, a separate header for one
    // function is not warranted).
    auto readIntProperty = [](IOHIDDeviceRef dev, CFStringRef key) -> std::optional<int32_t> {
        CFTypeRef value = IOHIDDeviceGetProperty(dev, key);
        if (!value || CFGetTypeID(value) != CFNumberGetTypeID()) {
            return std::nullopt;
        }
        int32_t result = 0;
        if (!CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt32Type, &result)) {
            return std::nullopt;
        }
        return result;
    };

    IOHIDDeviceRef found = nullptr;
    for (CFTypeRef raw : devices) {
        auto candidate = static_cast<IOHIDDeviceRef>(const_cast<void*>(raw));
        const auto loc = readIntProperty(candidate, CFSTR(kIOHIDLocationIDKey));
        if (!loc || *loc != *locationId) {
            continue;
        }
        // IMPORTANT: locationId identifies the physical USB port, not a
        // specific HID interface — on the Zuoya GMK104 all 4 HID interfaces
        // (regular keyboard, NKRO, the VIA-like command channel 0xFF60/
        // 0x61, and the screen/backlight/time channel 0xFF1C/0x92) share
        // the SAME locationId. Without an additional usagePage/usage check,
        // CFSetGetValues() (an unordered set) could unpredictably return a
        // DIFFERENT interface than the one requested in DeviceInfo — a real
        // bug found while trying to open interface 0xFF1C/0x92 separately
        // from the already-verified 0xFF60/0x61 (see PROTOCOL.md).
        if (device.usagePage.has_value() || device.usage.has_value()) {
            const auto usagePage = readIntProperty(candidate, CFSTR(kIOHIDPrimaryUsagePageKey));
            const auto usage = readIntProperty(candidate, CFSTR(kIOHIDPrimaryUsageKey));
            if (device.usagePage.has_value() &&
                (!usagePage || *usagePage != static_cast<int32_t>(*device.usagePage))) {
                continue;
            }
            if (device.usage.has_value() &&
                (!usage || *usage != static_cast<int32_t>(*device.usage))) {
                continue;
            }
        }
        found = candidate;
        break;
    }

    if (found) {
        CFRetain(found);
    }
    CFRelease(deviceSet);

    if (!found) {
        CFRelease(manager_);
        manager_ = nullptr;
        return core::Error{core::ErrorCode::DeviceNotFound,
                            "No HID device matches requested location ID (was it unplugged?)"};
    }

    device_ = found;
    deviceInfo_ = device;

    const IOReturn openResult = IOHIDDeviceOpen(device_, kIOHIDOptionsTypeNone);
    if (openResult != kIOReturnSuccess) {
        CFRelease(device_);
        device_ = nullptr;
        CFRelease(manager_);
        manager_ = nullptr;
        std::ostringstream oss;
        oss << "IOHIDDeviceOpen failed, IOReturn=0x" << std::hex << openResult;
        return core::Error{core::ErrorCode::OpenFailed, oss.str()};
    }

    IOHIDDeviceRegisterInputReportCallback(
        device_, inputReportBuffer_.data(), static_cast<CFIndex>(inputReportBuffer_.size()),
        &MacKeyboardTransport::inputReportCallback, this);

    runLoopStarted_ = false;
    runLoopThread_ = std::thread(&MacKeyboardTransport::runLoopThreadMain, this);

    {
        std::unique_lock lock(runLoopMutex_);
        runLoopStartedCv_.wait(lock, [this] { return runLoopStarted_; });
    }

    isOpen_.store(true);

    std::ostringstream logMsg;
    logMsg << "Opened device VID=0x" << std::hex << device.vendorId << " PID=0x" << std::hex
           << device.productId << std::dec << " at " << device.interfacePath;
    core::Logger::instance().info("MacKeyboardTransport", logMsg.str());

    return {};
}

void MacKeyboardTransport::close() {
    if (!isOpen_.exchange(false)) {
        return;
    }

    if (runLoop_) {
        CFRunLoopStop(runLoop_);
    }
    if (runLoopThread_.joinable()) {
        runLoopThread_.join();
    }

    if (device_) {
        IOHIDDeviceRegisterInputReportCallback(
            device_, inputReportBuffer_.data(), static_cast<CFIndex>(inputReportBuffer_.size()),
            nullptr, nullptr);
        IOHIDDeviceClose(device_, kIOHIDOptionsTypeNone);
        CFRelease(device_);
        device_ = nullptr;
    }
    if (manager_) {
        IOHIDManagerClose(manager_, kIOHIDOptionsTypeNone);
        CFRelease(manager_);
        manager_ = nullptr;
    }

    {
        std::lock_guard lock(queueMutex_);
        inboundQueue_.clear();
    }
    runLoopStarted_ = false;
}

bool MacKeyboardTransport::isOpen() const { return isOpen_.load(); }

const core::DeviceInfo& MacKeyboardTransport::deviceInfo() const { return deviceInfo_; }

void MacKeyboardTransport::runLoopThreadMain() {
    runLoop_ = CFRunLoopGetCurrent();
    IOHIDDeviceScheduleWithRunLoop(device_, runLoop_, kCFRunLoopDefaultMode);

    {
        std::lock_guard lock(runLoopMutex_);
        runLoopStarted_ = true;
    }
    runLoopStartedCv_.notify_all();

    CFRunLoopRun(); // until CFRunLoopStop() in close()

    IOHIDDeviceUnscheduleFromRunLoop(device_, runLoop_, kCFRunLoopDefaultMode);
    runLoop_ = nullptr;
}

void MacKeyboardTransport::inputReportCallback(void* context, IOReturn /*result*/,
                                                void* /*sender*/, IOHIDReportType /*type*/,
                                                uint32_t /*reportId*/, uint8_t* report,
                                                CFIndex reportLength) {
    auto* self = static_cast<MacKeyboardTransport*>(context);
    self->pushInboundReport(report, reportLength);
}

void MacKeyboardTransport::pushInboundReport(const uint8_t* data, CFIndex length) {
    {
        std::lock_guard lock(queueMutex_);
        inboundQueue_.emplace_back(data, data + length);
    }
    queueCv_.notify_one();
}

core::Result<std::vector<uint8_t>> MacKeyboardTransport::read(std::chrono::milliseconds timeout) {
    if (!isOpen_.load()) {
        return core::Error{core::ErrorCode::DeviceNotOpen, "MacKeyboardTransport is not open"};
    }

    std::unique_lock lock(queueMutex_);
    const bool gotData =
        queueCv_.wait_for(lock, timeout, [this] { return !inboundQueue_.empty(); });
    if (!gotData) {
        return core::Error{core::ErrorCode::Timeout, "No input report received within timeout"};
    }

    std::vector<uint8_t> reportData = std::move(inboundQueue_.front());
    inboundQueue_.pop_front();
    return reportData;
}

core::Result<void> MacKeyboardTransport::write(const std::vector<uint8_t>& data) {
    if (!isOpen_.load()) {
        return core::Error{core::ErrorCode::DeviceNotOpen, "MacKeyboardTransport is not open"};
    }
    if (data.empty()) {
        return core::Error{core::ErrorCode::WriteFailed, "Cannot write an empty report"};
    }

    const IOReturn result = IOHIDDeviceSetReport(device_, kIOHIDReportTypeOutput, data[0],
                                                  data.data(), static_cast<CFIndex>(data.size()));
    if (result != kIOReturnSuccess) {
        std::ostringstream oss;
        oss << "IOHIDDeviceSetReport(Output) failed, IOReturn=0x" << std::hex << result;
        return core::Error{core::ErrorCode::WriteFailed, oss.str()};
    }
    return {};
}

core::Result<std::vector<uint8_t>> MacKeyboardTransport::getFeatureReport(uint8_t reportId,
                                                                           size_t size) {
    if (!isOpen_.load()) {
        return core::Error{core::ErrorCode::DeviceNotOpen, "MacKeyboardTransport is not open"};
    }

    std::vector<uint8_t> buffer(size, 0);
    CFIndex actualLength = static_cast<CFIndex>(size);
    const IOReturn result = IOHIDDeviceGetReport(device_, kIOHIDReportTypeFeature, reportId,
                                                  buffer.data(), &actualLength);
    if (result != kIOReturnSuccess) {
        std::ostringstream oss;
        oss << "IOHIDDeviceGetReport(Feature) failed, IOReturn=0x" << std::hex << result;
        return core::Error{core::ErrorCode::ReadFailed, oss.str()};
    }

    buffer.resize(static_cast<size_t>(actualLength));
    return buffer;
}

core::Result<void> MacKeyboardTransport::setFeatureReport(const std::vector<uint8_t>& data) {
    if (!isOpen_.load()) {
        return core::Error{core::ErrorCode::DeviceNotOpen, "MacKeyboardTransport is not open"};
    }
    if (data.empty()) {
        return core::Error{core::ErrorCode::WriteFailed, "Cannot write an empty feature report"};
    }

    const IOReturn result = IOHIDDeviceSetReport(device_, kIOHIDReportTypeFeature, data[0],
                                                  data.data(), static_cast<CFIndex>(data.size()));
    if (result != kIOReturnSuccess) {
        std::ostringstream oss;
        oss << "IOHIDDeviceSetReport(Feature) failed, IOReturn=0x" << std::hex << result;
        return core::Error{core::ErrorCode::WriteFailed, oss.str()};
    }
    return {};
}

} // namespace zuoya::platform::macos
