#include "core/Transport/MockKeyboardTransport.h"

namespace zuoya::core {

MockKeyboardTransport::MockKeyboardTransport() = default;
MockKeyboardTransport::~MockKeyboardTransport() { close(); }

Result<void> MockKeyboardTransport::open(const DeviceInfo& device) {
    std::lock_guard lock(mutex_);

    if (isOpen_) {
        return Error{ErrorCode::DeviceAlreadyOpen, "Mock transport already open"};
    }
    if (failNextOpen_) {
        failNextOpen_ = false;
        return Error{ErrorCode::DeviceNotFound, "Mock transport configured to fail open()"};
    }

    deviceInfo_ = device;
    isOpen_ = true;
    return {};
}

void MockKeyboardTransport::close() {
    std::lock_guard lock(mutex_);
    isOpen_ = false;
    inboundQueue_.clear();
    featureQueue_.clear();
}

bool MockKeyboardTransport::isOpen() const {
    std::lock_guard lock(mutex_);
    return isOpen_;
}

const DeviceInfo& MockKeyboardTransport::deviceInfo() const {
    std::lock_guard lock(mutex_);
    return deviceInfo_;
}

Result<std::vector<uint8_t>> MockKeyboardTransport::read(std::chrono::milliseconds /*timeout*/) {
    std::lock_guard lock(mutex_);

    if (!isOpen_) {
        return Error{ErrorCode::DeviceNotOpen, "Mock transport is not open"};
    }
    if (inboundQueue_.empty()) {
        return Error{ErrorCode::Timeout, "No queued inbound report (mock)"};
    }

    std::vector<uint8_t> front = std::move(inboundQueue_.front());
    inboundQueue_.pop_front();
    return front;
}

Result<void> MockKeyboardTransport::write(const std::vector<uint8_t>& data) {
    WriteObserver observerCopy;
    {
        std::lock_guard lock(mutex_);
        if (!isOpen_) {
            return Error{ErrorCode::DeviceNotOpen, "Mock transport is not open"};
        }
        if (failNextWrites_ > 0) {
            --failNextWrites_;
            return Error{ErrorCode::WriteFailed, "Mock transport: simulated transient write failure"};
        }
        writtenReports_.push_back(data);
        observerCopy = writeObserver_;
    }

    if (observerCopy) {
        observerCopy(data);
    }
    return {};
}

Result<std::vector<uint8_t>> MockKeyboardTransport::getFeatureReport(uint8_t /*reportId*/, size_t size) {
    std::lock_guard lock(mutex_);

    if (!isOpen_) {
        return Error{ErrorCode::DeviceNotOpen, "Mock transport is not open"};
    }
    if (featureQueue_.empty()) {
        // Return a zeroed buffer of the requested size if nothing is
        // queued — convenient for tests that only care that the call
        // happened, not about its content.
        return std::vector<uint8_t>(size, 0);
    }

    std::vector<uint8_t> front = std::move(featureQueue_.front());
    featureQueue_.pop_front();
    return front;
}

Result<void> MockKeyboardTransport::setFeatureReport(const std::vector<uint8_t>& data) {
    return write(data);
}

void MockKeyboardTransport::queueInboundReport(std::vector<uint8_t> report) {
    std::lock_guard lock(mutex_);
    inboundQueue_.push_back(std::move(report));
}

void MockKeyboardTransport::queueFeatureReport(std::vector<uint8_t> report) {
    std::lock_guard lock(mutex_);
    featureQueue_.push_back(std::move(report));
}

void MockKeyboardTransport::setWriteObserver(WriteObserver observer) {
    std::lock_guard lock(mutex_);
    writeObserver_ = std::move(observer);
}

void MockKeyboardTransport::simulateDisconnect() {
    std::lock_guard lock(mutex_);
    isOpen_ = false;
}

void MockKeyboardTransport::setFailNextOpen(bool shouldFail) {
    std::lock_guard lock(mutex_);
    failNextOpen_ = shouldFail;
}

void MockKeyboardTransport::setFailNextWrites(int times) {
    std::lock_guard lock(mutex_);
    failNextWrites_ = times;
}

std::vector<std::vector<uint8_t>> MockKeyboardTransport::writtenReports() const {
    std::lock_guard lock(mutex_);
    return writtenReports_;
}

} // namespace zuoya::core
