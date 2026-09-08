#include "core/DeviceManager/DeviceManager.h"

#include <algorithm>
#include <atomic>
#include <ctime>
#include <future>
#include <sstream>
#include <thread>
#include <utility>

#include "core/Protocol/KeyboardProtocol.h"
#include "core/Protocol/ScreenProtocol.h"

namespace zuoya::core {

namespace {
// CommandQueue itself does not know the protocol semantics (see CommandQueue.h), but
// the rule "the response's first byte echoes the request's first byte, except for the error
// envelope" is known by DeviceManager (the same rule as in
// protocol::decode(), KeyboardProtocol.cpp). Previously a mismatch
// (e.g. a delayed response to a previous command) would immediately become a
// final ErrorCode::InvalidResponse error with no retry at all — a live
// reproduction: assigning a macro to a key would sometimes fail with "Response
// command byte does not match sent command". Now such a response
// is rejected here and automatically retried, like a timeout.
std::function<bool(const std::vector<uint8_t>&)> makeCommandByteValidator(
    const std::vector<uint8_t>& payload) {
    if (payload.empty()) return nullptr;
    const uint8_t sentByte = payload[0];
    return [sentByte](const std::vector<uint8_t>& raw) {
        if (raw.empty()) return false;
        if (raw[0] == sentByte) return true;
        // "Error envelope" — the device replies this way to an unsupported
        // command; this IS a VALID (not foreign) response to our command, see
        // protocol::decode().
        return raw.size() > 2 && raw[0] == 0x01 && raw[2] == 0x09 && sentByte != 0x01;
    };
}

// For "buffer header" commands (encodeBufferHeader: MacroGetBuffer/
// MacroSetBuffer/DynamicKeymapGetBuffer/DynamicKeymapSetBuffer) — the payload
// contains offset(2 bytes)+size(1 byte) right after the command byte, and
// the device echoes them back at the same positions in the response (see
// protocol::decodeBufferResponse). Unlike commands such as
// GetLayerCount/CustomGetValue, where after the command byte the RESPONSE
// carries the ACTUAL requested data rather than an echo of the request — for
// those, makeCommandByteValidator() is sufficient and correct, but this validator does NOT fit.
//
// This is a separate, stricter check, and not just for the sake of strictness: reading
// the macro/keymap buffer proceeds in MANY sequential chunks with the SAME
// command byte on every chunk — makeCommandByteValidator() cannot
// distinguish a delayed response to a NEIGHBORING chunk of the same read from a response to
// the current one (user complaint: "Download from device" for macros
// sometimes collected the wrong data/did not work, even after the general
// retry-on-any-invalid-response fix).
std::function<bool(const std::vector<uint8_t>&)> makeBufferHeaderValidator(
    const std::vector<uint8_t>& payload) {
    if (payload.size() < 4) return nullptr;
    const uint8_t sentByte = payload[0];
    const uint8_t offsetHi = payload[1];
    const uint8_t offsetLo = payload[2];
    const uint8_t size = payload[3];
    return [sentByte, offsetHi, offsetLo, size](const std::vector<uint8_t>& raw) {
        if (raw.size() < 4) return false;
        if (raw[0] != sentByte) {
            // "Error envelope" — the same caveat as in
            // makeCommandByteValidator().
            return raw.size() > 2 && raw[0] == 0x01 && raw[2] == 0x09 && sentByte != 0x01;
        }
        return raw[1] == offsetHi && raw[2] == offsetLo && raw[3] == size;
    };
}

// The screen channel (interface B, the second HID interface) — a SEPARATE protocol
// with a different format: the command is echoed in payload[3]/raw[3], not in byte 0
// (see ScreenProtocol.cpp, encodeScreenCommand/decodeScreenResponse) —
// it needs its own validator, on the same principle as makeCommandByteValidator.
std::function<bool(const std::vector<uint8_t>&)> makeScreenCommandByteValidator(
    const std::vector<uint8_t>& payload) {
    if (payload.size() <= 3) return nullptr;
    const uint8_t sentByte = payload[3];
    return [sentByte](const std::vector<uint8_t>& raw) { return raw.size() > 3 && raw[3] == sentByte; };
}
} // namespace

DeviceManager::DeviceManager(std::shared_ptr<IDeviceDiscovery> discovery,
                              TransportFactory transportFactory, std::shared_ptr<Logger> logger)
    : discovery_(std::move(discovery)),
      transportFactory_(std::move(transportFactory)),
      logger_(std::move(logger)) {}

DeviceManager::~DeviceManager() {
    if (connectThread_.joinable()) {
        connectThread_.join();
    }
    disconnect();
}

DeviceFilter DeviceManager::confirmedZuoyaGmk104Filter() {
    DeviceFilter filter;
    filter.vendorId = 0x320F;
    filter.productId = 0x5055;
    filter.usagePage = 0xFF60;
    filter.usage = 0x61;
    return filter;
}

void DeviceManager::setStateChangedCallback(StateChangedCallback callback) {
    std::lock_guard lock(mutex_);
    stateChangedCallback_ = std::move(callback);
}

DeviceState DeviceManager::state() const {
    std::lock_guard lock(mutex_);
    return state_;
}

std::optional<DeviceInfo> DeviceManager::currentDevice() const {
    std::lock_guard lock(mutex_);
    return currentDevice_;
}

DeviceCapabilities DeviceManager::capabilities() const {
    std::lock_guard lock(mutex_);
    return capabilities_;
}

void DeviceManager::setState(DeviceState state) {
    StateChangedCallback callback;
    {
        std::lock_guard lock(mutex_);
        if (state_ == state) {
            return;
        }
        state_ = state;
        callback = stateChangedCallback_;
    }
    if (logger_) {
        logger_->info("DeviceManager", toString(state));
    }
    if (callback) {
        callback(state);
    }
}

void DeviceManager::connect(DeviceFilter filter, std::function<void(Result<void>)> onComplete) {
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Disconnected && state_ != DeviceState::Error) {
            if (onComplete) {
                onComplete(Error{ErrorCode::DeviceAlreadyOpen,
                                  "connect() called while a device is already connected/connecting"});
            }
            return;
        }
    }

    if (connectThread_.joinable()) {
        connectThread_.join(); // the previous attempt has already finished its work by this point
    }
    connectThread_ = std::thread(&DeviceManager::runConnectSequence, this, std::move(filter),
                                  std::move(onComplete));
}

void DeviceManager::disconnect() {
    if (commandQueue_) {
        commandQueue_->stop();
        commandQueue_.reset();
    }
    if (screenCommandQueue_) {
        screenCommandQueue_->stop();
        screenCommandQueue_.reset();
    }
    // IMPORTANT: join all screen-worker threads BEFORE closing screenTransport_
    // below — otherwise a thread still executing sendScreenBlocking() (inside
    // which a raw `this` is captured) could access already-destroyed
    // DeviceManager state.
    joinScreenWorkers();
    {
        std::lock_guard lock(mutex_);
        if (transport_ && transport_->isOpen()) {
            transport_->close();
        }
        transport_.reset();
        if (screenTransport_ && screenTransport_->isOpen()) {
            screenTransport_->close();
        }
        screenTransport_.reset();
        currentDevice_.reset();
        capabilities_ = DeviceCapabilities{};
    }
    setState(DeviceState::Disconnected);
}

void DeviceManager::runConnectSequence(DeviceFilter filter,
                                        std::function<void(Result<void>)> onComplete) {
    // Guarantee a clean start, even if a previous connect() attempt
    // failed midway and left the transport/queue open.
    if (commandQueue_) {
        commandQueue_->stop();
        commandQueue_.reset();
    }
    if (screenCommandQueue_) {
        screenCommandQueue_->stop();
        screenCommandQueue_.reset();
    }
    joinScreenWorkers();
    {
        std::lock_guard lock(mutex_);
        if (transport_ && transport_->isOpen()) {
            transport_->close();
        }
        transport_.reset();
        if (screenTransport_ && screenTransport_->isOpen()) {
            screenTransport_->close();
        }
        screenTransport_.reset();
        currentDevice_.reset();
    }

    setState(DeviceState::Discovering);
    auto listResult = discovery_->listDevices();
    if (listResult.hasError()) {
        setState(DeviceState::Error);
        if (onComplete) {
            onComplete(listResult.error());
        }
        return;
    }

    const DeviceInfo* found = nullptr;
    for (const auto& device : listResult.value()) {
        if (filter.matches(device)) {
            found = &device;
            break;
        }
    }
    if (!found) {
        setState(DeviceState::Error);
        if (onComplete) {
            onComplete(Error{ErrorCode::DeviceNotFound, "No HID device matches the given filter"});
        }
        return;
    }
    const DeviceInfo deviceInfo = *found;

    setState(DeviceState::Connecting);
    auto transport = transportFactory_();
    auto openResult = transport->open(deviceInfo);
    if (openResult.hasError()) {
        setState(DeviceState::Error);
        if (onComplete) {
            onComplete(openResult.error());
        }
        return;
    }

    {
        std::lock_guard lock(mutex_);
        transport_ = std::shared_ptr<IKeyboardTransport>(std::move(transport));
        currentDevice_ = deviceInfo;
    }
    setState(DeviceState::Connected);

    commandQueue_ = std::make_shared<CommandQueue>(transport_, logger_);
    commandQueue_->start();

    setState(DeviceState::Synchronizing);

    // A sync "heartbeat": two confirmed read-only commands.
    // Their specific values do not matter here — what matters is that the device
    // responds sensibly (not an error envelope, not a timeout) on the command
    // channel we just opened.
    auto versionResult =
        sendBlocking(protocol::encodeGetProtocolVersion(), std::chrono::milliseconds(800), 2);
    if (versionResult.hasError()) {
        setState(DeviceState::Error);
        if (onComplete) {
            onComplete(versionResult.error());
        }
        return;
    }

    auto layerResult =
        sendBlocking(protocol::encodeGetLayerCount(), std::chrono::milliseconds(800), 2);
    if (layerResult.hasError()) {
        setState(DeviceState::Error);
        if (onComplete) {
            onComplete(layerResult.error());
        }
        return;
    }

    {
        std::lock_guard lock(mutex_);
        capabilities_ = DeviceCapabilities::forConfirmedZuoyaGmk104();
    }

    // Best-effort: the absence/failure of the screen channel must not block the
    // transition to Ready — the device is fully functional without it
    // (see screenChannelAvailable()).
    tryConnectScreenChannel(listResult.value());

    setState(DeviceState::Ready);
    if (onComplete) {
        onComplete(Result<void>{});
    }
}

Result<std::vector<uint8_t>> DeviceManager::sendBlocking(std::vector<uint8_t> payload,
                                                          std::chrono::milliseconds timeout,
                                                          int retryCount) {
    std::promise<Result<std::vector<uint8_t>>> promise;
    auto future = promise.get_future();

    DeviceCommand command;
    command.payload = std::move(payload);
    command.responseValidator = makeCommandByteValidator(command.payload);
    command.timeout = timeout;
    command.retryCount = retryCount;
    command.callback = [&promise](Result<std::vector<uint8_t>> result) {
        promise.set_value(std::move(result));
    };
    commandQueue_->enqueue(std::move(command));

    return future.get();
}

void DeviceManager::getProtocolVersion(std::function<void(Result<uint16_t>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) {
                callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            }
            return;
        }
        queue = commandQueue_;
    }

    DeviceCommand command;
    command.payload = protocol::encodeGetProtocolVersion();
    command.responseValidator = makeCommandByteValidator(command.payload);
    command.timeout = std::chrono::milliseconds(800);
    command.retryCount = 2;
    command.callback = [callback](Result<std::vector<uint8_t>> raw) {
        if (raw.hasError()) {
            if (callback) callback(raw.error());
            return;
        }
        auto decoded = protocol::decode(static_cast<uint8_t>(protocol::CommandId::GetProtocolVersion),
                                         raw.value());
        if (decoded.hasError()) {
            if (callback) callback(decoded.error());
            return;
        }
        if (decoded.value().isErrorEnvelope) {
            if (callback) {
                callback(Error{ErrorCode::UnsupportedCommand, "GetProtocolVersion not supported"});
            }
            return;
        }
        const auto& payload = decoded.value().payload;
        if (payload.size() < 2) {
            if (callback) {
                callback(Error{ErrorCode::MalformedPacket, "GetProtocolVersion payload too short"});
            }
            return;
        }
        // NOTE: the exact semantics of this 2-byte field are NOT confirmed
        // (see PROTOCOL.md) — this is a raw value, not a "protocol version
        // X.Y" in any specific format.
        const auto raw16 = static_cast<uint16_t>((payload[0] << 8) | payload[1]);
        if (callback) {
            callback(raw16);
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::getLayerCount(std::function<void(Result<uint8_t>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) {
                callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            }
            return;
        }
        queue = commandQueue_;
    }

    DeviceCommand command;
    command.payload = protocol::encodeGetLayerCount();
    command.responseValidator = makeCommandByteValidator(command.payload);
    command.timeout = std::chrono::milliseconds(800);
    command.retryCount = 2;
    command.callback = [callback](Result<std::vector<uint8_t>> raw) {
        if (raw.hasError()) {
            if (callback) callback(raw.error());
            return;
        }
        auto decoded = protocol::decodeLayerCount(raw.value());
        if (callback) {
            callback(decoded);
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::readKeymapLayer(uint8_t layer,
                                     std::function<void(Result<std::vector<uint8_t>>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) {
                callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            }
            return;
        }
        queue = commandQueue_;
    }

    const auto chunk = static_cast<uint16_t>(protocol::kMaxBufferChunk);
    const auto baseOffset = static_cast<uint16_t>(layer * kLayerStrideBytes);
    const int chunkCount = (kLayerStrideBytes + chunk - 1) / chunk;

    auto buffer = std::make_shared<std::vector<uint8_t>>(kLayerStrideBytes, 0);
    auto remaining = std::make_shared<std::atomic<int>>(chunkCount);
    auto failed = std::make_shared<std::atomic<bool>>(false);

    for (uint16_t localOffset = 0; localOffset < kLayerStrideBytes;
         localOffset = static_cast<uint16_t>(localOffset + chunk)) {
        const auto size = static_cast<uint8_t>(
            std::min<uint16_t>(chunk, static_cast<uint16_t>(kLayerStrideBytes - localOffset)));
        const auto absoluteOffset = static_cast<uint16_t>(baseOffset + localOffset);

        auto encoded = protocol::encodeDynamicKeymapGetBuffer(absoluteOffset, size);
        if (encoded.hasError()) {
            // Cannot happen when chunk<=kMaxBufferChunk, but we handle it
            // explicitly rather than relying on "this can't happen" (TZ, section 39).
            if (callback) callback(encoded.error());
            return;
        }

        DeviceCommand command;
        command.payload = std::move(encoded).value();
        command.responseValidator = makeBufferHeaderValidator(command.payload);
        command.timeout = std::chrono::milliseconds(900);
        command.retryCount = 3;
        command.callback = [buffer, remaining, failed, callback, localOffset, absoluteOffset,
                             size](Result<std::vector<uint8_t>> raw) {
            if (!failed->load()) {
                bool thisFailed = raw.hasError();
                if (!thisFailed) {
                    auto decoded = protocol::decodeBufferResponse(
                        protocol::CommandId::DynamicKeymapGetBuffer, absoluteOffset, size,
                        raw.value());
                    if (decoded.hasError()) {
                        thisFailed = true;
                    } else {
                        std::copy(decoded.value().begin(), decoded.value().end(),
                                  buffer->begin() + localOffset);
                    }
                }
                if (thisFailed) {
                    failed->store(true);
                }
            }

            if (remaining->fetch_sub(1) == 1) {
                if (callback) {
                    if (failed->load()) {
                        callback(Error{ErrorCode::ReadFailed,
                                        "Failed to read full keymap layer buffer"});
                    } else {
                        callback(*buffer);
                    }
                }
            }
        };
        queue->enqueue(std::move(command));
    }
}

void DeviceManager::writeKeymapEntry(uint8_t layer, uint16_t offsetWithinLayer, uint16_t keycode,
                                      std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) {
                callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            }
            return;
        }
        queue = commandQueue_;
    }

    if (offsetWithinLayer + 2 > kLayerStrideBytes) {
        if (callback) {
            callback(Error{ErrorCode::MalformedPacket, "offsetWithinLayer out of layer bounds"});
        }
        return;
    }

    const auto absoluteOffset = static_cast<uint16_t>(layer * kLayerStrideBytes + offsetWithinLayer);
    const std::vector<uint8_t> data = {static_cast<uint8_t>((keycode >> 8) & 0xFF),
                                        static_cast<uint8_t>(keycode & 0xFF)};

    auto encoded = protocol::encodeDynamicKeymapSetBuffer(absoluteOffset, data);
    if (encoded.hasError()) {
        if (callback) callback(encoded.error());
        return;
    }

    DeviceCommand command;
    command.payload = std::move(encoded).value();
    command.responseValidator = makeBufferHeaderValidator(command.payload);
    command.timeout = std::chrono::milliseconds(900);
    command.retryCount = 3;
    command.callback = [callback, absoluteOffset](Result<std::vector<uint8_t>> raw) {
        if (raw.hasError()) {
            if (callback) callback(raw.error());
            return;
        }
        auto decoded = protocol::decodeBufferResponse(protocol::CommandId::DynamicKeymapSetBuffer,
                                                        absoluteOffset, 2, raw.value());
        if (decoded.hasError()) {
            if (callback) callback(decoded.error());
            return;
        }
        if (callback) {
            callback(Result<void>{});
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::writeKeymapLayer(uint8_t layer, std::vector<uint8_t> buffer,
                                      std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    if (buffer.size() != kLayerStrideBytes) {
        if (callback) {
            callback(Error{ErrorCode::MalformedPacket, "buffer size must equal kLayerStrideBytes"});
        }
        return;
    }

    const auto chunk = static_cast<uint16_t>(protocol::kMaxBufferChunk);
    const auto baseOffset = static_cast<uint16_t>(layer * kLayerStrideBytes);
    const int chunkCount = (kLayerStrideBytes + chunk - 1) / chunk;

    auto sharedBuffer = std::make_shared<std::vector<uint8_t>>(std::move(buffer));
    auto remaining = std::make_shared<std::atomic<int>>(chunkCount);
    auto failed = std::make_shared<std::atomic<bool>>(false);

    for (uint16_t localOffset = 0; localOffset < kLayerStrideBytes;
         localOffset = static_cast<uint16_t>(localOffset + chunk)) {
        const auto size = static_cast<uint8_t>(
            std::min<uint16_t>(chunk, static_cast<uint16_t>(kLayerStrideBytes - localOffset)));
        const auto absoluteOffset = static_cast<uint16_t>(baseOffset + localOffset);

        std::vector<uint8_t> chunkData(sharedBuffer->begin() + localOffset,
                                        sharedBuffer->begin() + localOffset + size);
        auto encoded = protocol::encodeDynamicKeymapSetBuffer(absoluteOffset, chunkData);
        if (encoded.hasError()) {
            if (callback) callback(encoded.error());
            return;
        }

        DeviceCommand command;
        command.payload = std::move(encoded).value();
        command.responseValidator = makeBufferHeaderValidator(command.payload);
        command.timeout = std::chrono::milliseconds(900);
        command.retryCount = 3;
        command.callback = [remaining, failed, callback, absoluteOffset,
                             size](Result<std::vector<uint8_t>> raw) {
            if (!failed->load()) {
                bool thisFailed = raw.hasError();
                if (!thisFailed) {
                    auto decoded = protocol::decodeBufferResponse(
                        protocol::CommandId::DynamicKeymapSetBuffer, absoluteOffset, size,
                        raw.value());
                    thisFailed = decoded.hasError();
                }
                if (thisFailed) failed->store(true);
            }
            if (remaining->fetch_sub(1) == 1) {
                if (callback) {
                    if (failed->load()) {
                        callback(Error{ErrorCode::WriteFailed,
                                        "Failed to write full keymap layer buffer"});
                    } else {
                        callback(Result<void>{});
                    }
                }
            }
        };
        queue->enqueue(std::move(command));
    }
}

void DeviceManager::getRgbState(std::function<void(Result<RgbState>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    // Four sequential requests (brightness/effect/speed/color),
    // assembled into a single RgbState. CommandQueue itself serializes them on
    // one worker thread; each step launches the next from its own
    // callback, to avoid concurrent writes to the shared `state`.
    auto state = std::make_shared<RgbState>();

    // fetchByte encapsulates the common pattern "encode CustomGetValue,
    // send it, decode a single byte" — used for three of the
    // four fields (Color is decoded separately, since it is 2 bytes).
    auto fetchByte = [queue](protocol::RgbMatrixValue which,
                              std::function<void(Result<uint8_t>)> onDone) {
        DeviceCommand command;
        command.payload = protocol::encodeCustomGetValue(protocol::kRgbMatrixChannel,
                                                           static_cast<uint8_t>(which));
        command.responseValidator = makeCommandByteValidator(command.payload);
        command.timeout = std::chrono::milliseconds(900);
        command.retryCount = 3;
        command.callback = [which, onDone](Result<std::vector<uint8_t>> raw) {
            if (raw.hasError()) {
                onDone(raw.error());
                return;
            }
            onDone(protocol::decodeCustomGetValueByte(
                protocol::kRgbMatrixChannel, static_cast<uint8_t>(which), raw.value()));
        };
        queue->enqueue(std::move(command));
    };

    auto fetchColor = [queue](std::function<void(Result<std::pair<uint8_t, uint8_t>>)> onDone) {
        DeviceCommand command;
        command.payload = protocol::encodeCustomGetValue(
            protocol::kRgbMatrixChannel, static_cast<uint8_t>(protocol::RgbMatrixValue::Color));
        command.responseValidator = makeCommandByteValidator(command.payload);
        command.timeout = std::chrono::milliseconds(900);
        command.retryCount = 3;
        command.callback = [onDone](Result<std::vector<uint8_t>> raw) {
            if (raw.hasError()) {
                onDone(raw.error());
                return;
            }
            onDone(protocol::decodeCustomGetValueColor(protocol::kRgbMatrixChannel, raw.value()));
        };
        queue->enqueue(std::move(command));
    };

    fetchByte(protocol::RgbMatrixValue::Brightness,
              [fetchByte, fetchColor, state, callback](Result<uint8_t> brightness) {
                  if (brightness.hasError()) {
                      if (callback) callback(brightness.error());
                      return;
                  }
                  state->brightness = brightness.value();

                  fetchByte(protocol::RgbMatrixValue::Effect, [fetchByte, fetchColor, state,
                                                                 callback](Result<uint8_t> effect) {
                      if (effect.hasError()) {
                          if (callback) callback(effect.error());
                          return;
                      }
                      state->effect = effect.value();

                      fetchByte(protocol::RgbMatrixValue::EffectSpeed,
                                [fetchColor, state, callback](Result<uint8_t> speed) {
                                    if (speed.hasError()) {
                                        if (callback) callback(speed.error());
                                        return;
                                    }
                                    state->effectSpeed = speed.value();

                                    fetchColor([state, callback](
                                                   Result<std::pair<uint8_t, uint8_t>> color) {
                                        if (color.hasError()) {
                                            if (callback) callback(color.error());
                                            return;
                                        }
                                        state->hue = color.value().first;
                                        state->saturation = color.value().second;
                                        if (callback) callback(*state);
                                    });
                                });
                  });
              });
}

void DeviceManager::setRgbCustomValueByte(protocol::RgbMatrixValue which, uint8_t value,
                                           std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    auto encoded = protocol::encodeCustomSetValue(protocol::kRgbMatrixChannel,
                                                   static_cast<uint8_t>(which), {value});
    if (encoded.hasError()) {
        if (callback) callback(encoded.error());
        return;
    }

    DeviceCommand command;
    command.payload = std::move(encoded).value();
    command.responseValidator = makeCommandByteValidator(command.payload);
    command.timeout = std::chrono::milliseconds(900);
    command.retryCount = 3;
    command.callback = [callback](Result<std::vector<uint8_t>> raw) {
        if (callback) {
            callback(raw.hasError() ? Result<void>{raw.error()} : Result<void>{});
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::setRgbBrightness(uint8_t value, std::function<void(Result<void>)> callback) {
    setRgbCustomValueByte(protocol::RgbMatrixValue::Brightness, value, std::move(callback));
}

void DeviceManager::setRgbEffect(uint8_t value, std::function<void(Result<void>)> callback) {
    setRgbCustomValueByte(protocol::RgbMatrixValue::Effect, value, std::move(callback));
}

void DeviceManager::setRgbEffectSpeed(uint8_t value, std::function<void(Result<void>)> callback) {
    setRgbCustomValueByte(protocol::RgbMatrixValue::EffectSpeed, value, std::move(callback));
}

void DeviceManager::setRgbColor(uint8_t hue, uint8_t saturation,
                                 std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    auto encoded = protocol::encodeCustomSetValue(
        protocol::kRgbMatrixChannel, static_cast<uint8_t>(protocol::RgbMatrixValue::Color),
        {hue, saturation});
    if (encoded.hasError()) {
        if (callback) callback(encoded.error());
        return;
    }

    DeviceCommand command;
    command.payload = std::move(encoded).value();
    command.responseValidator = makeCommandByteValidator(command.payload);
    command.timeout = std::chrono::milliseconds(900);
    command.retryCount = 3;
    command.callback = [callback](Result<std::vector<uint8_t>> raw) {
        if (callback) {
            callback(raw.hasError() ? Result<void>{raw.error()} : Result<void>{});
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::readMacroBufferChunk(
    uint16_t offset, uint8_t size, std::function<void(Result<std::vector<uint8_t>>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    auto encoded = protocol::encodeMacroGetBuffer(offset, size);
    if (encoded.hasError()) {
        if (callback) callback(encoded.error());
        return;
    }

    DeviceCommand command;
    command.payload = std::move(encoded).value();
    command.responseValidator = makeBufferHeaderValidator(command.payload);
    command.timeout = std::chrono::milliseconds(900);
    command.retryCount = 3;
    command.callback = [callback, offset, size](Result<std::vector<uint8_t>> raw) {
        if (raw.hasError()) {
            if (callback) callback(raw.error());
            return;
        }
        auto decoded = protocol::decodeBufferResponse(protocol::CommandId::MacroGetBuffer, offset,
                                                        size, raw.value());
        if (callback) callback(decoded);
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::writeMacroBufferChunkExperimental(uint16_t offset, std::vector<uint8_t> data,
                                                        std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    auto encoded = protocol::encodeMacroSetBuffer(offset, data);
    if (encoded.hasError()) {
        if (callback) callback(encoded.error());
        return;
    }

    DeviceCommand command;
    command.payload = std::move(encoded).value();
    command.responseValidator = makeBufferHeaderValidator(command.payload);
    command.timeout = std::chrono::milliseconds(900);
    command.retryCount = 3;
    command.callback = [callback, offset, size = static_cast<uint8_t>(data.size())](
                            Result<std::vector<uint8_t>> raw) {
        if (raw.hasError()) {
            if (callback) callback(raw.error());
            return;
        }
        auto decoded =
            protocol::decodeBufferResponse(protocol::CommandId::MacroSetBuffer, offset, size,
                                            raw.value());
        if (callback) {
            callback(decoded.hasError() ? Result<void>{decoded.error()} : Result<void>{});
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::readMacroBuffer(std::function<void(Result<std::vector<uint8_t>>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    const auto chunk = static_cast<uint16_t>(protocol::kMaxBufferChunk);
    const int chunkCount = (kMacroBufferSizeBytes + chunk - 1) / chunk;

    auto buffer = std::make_shared<std::vector<uint8_t>>(kMacroBufferSizeBytes, 0);
    auto remaining = std::make_shared<std::atomic<int>>(chunkCount);
    auto failed = std::make_shared<std::atomic<bool>>(false);

    for (uint16_t offset = 0; offset < kMacroBufferSizeBytes;
         offset = static_cast<uint16_t>(offset + chunk)) {
        const auto size = static_cast<uint8_t>(
            std::min<uint16_t>(chunk, static_cast<uint16_t>(kMacroBufferSizeBytes - offset)));

        auto encoded = protocol::encodeMacroGetBuffer(offset, size);
        if (encoded.hasError()) {
            if (callback) callback(encoded.error());
            return;
        }

        DeviceCommand command;
        command.payload = std::move(encoded).value();
        command.responseValidator = makeBufferHeaderValidator(command.payload);
        command.timeout = std::chrono::milliseconds(900);
        command.retryCount = 3;
        command.callback = [buffer, remaining, failed, callback, offset,
                             size](Result<std::vector<uint8_t>> raw) {
            if (!failed->load()) {
                bool thisFailed = raw.hasError();
                if (!thisFailed) {
                    auto decoded = protocol::decodeBufferResponse(
                        protocol::CommandId::MacroGetBuffer, offset, size, raw.value());
                    if (decoded.hasError()) {
                        thisFailed = true;
                    } else {
                        std::copy(decoded.value().begin(), decoded.value().end(),
                                  buffer->begin() + offset);
                    }
                }
                if (thisFailed) failed->store(true);
            }

            if (remaining->fetch_sub(1) == 1) {
                if (callback) {
                    if (failed->load()) {
                        callback(Error{ErrorCode::ReadFailed, "Failed to read full macro buffer"});
                    } else {
                        callback(*buffer);
                    }
                }
            }
        };
        queue->enqueue(std::move(command));
    }
}

void DeviceManager::sendMacroReset(std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    DeviceCommand command;
    command.payload = protocol::encodeMacroReset();
    command.responseValidator = makeCommandByteValidator(command.payload);
    command.timeout = std::chrono::milliseconds(900);
    command.retryCount = 3;
    command.callback = [callback](Result<std::vector<uint8_t>> raw) {
        if (raw.hasError()) {
            if (callback) callback(raw.error());
            return;
        }
        // Explicit echo check (not just "the transport didn't fail") — on live
        // hardware 0x10 replies with an exact echo of the command byte (see
        // PROTOCOL.md); an "error envelope" (0x01/…/0x09) would mean the
        // firmware does not support this command.
        const auto& bytes = raw.value();
        const bool isErrorEnvelope = bytes.size() > 2 && bytes[0] == 0x01 && bytes[2] == 0x09;
        const bool acknowledged = !bytes.empty() &&
            bytes[0] == static_cast<uint8_t>(protocol::CommandId::MacroReset) && !isErrorEnvelope;
        if (callback) {
            callback(acknowledged
                          ? Result<void>{}
                          : Result<void>{Error{ErrorCode::UnsupportedCommand,
                                                "Device did not acknowledge macro_reset"}});
        }
    };
    queue->enqueue(std::move(command));
}

void DeviceManager::writeMacroBufferContentChunks(std::shared_ptr<std::vector<uint8_t>> buffer,
                                                    std::function<void(Result<void>)> callback) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
        queue = commandQueue_;
    }

    const auto chunk = static_cast<uint16_t>(protocol::kMaxBufferChunk);
    const int chunkCount = (kMacroBufferSizeBytes + chunk - 1) / chunk;

    auto remaining = std::make_shared<std::atomic<int>>(chunkCount);
    auto failed = std::make_shared<std::atomic<bool>>(false);

    for (uint16_t offset = 0; offset < kMacroBufferSizeBytes;
         offset = static_cast<uint16_t>(offset + chunk)) {
        const auto size = static_cast<uint8_t>(
            std::min<uint16_t>(chunk, static_cast<uint16_t>(kMacroBufferSizeBytes - offset)));

        std::vector<uint8_t> chunkData(buffer->begin() + offset, buffer->begin() + offset + size);
        auto encoded = protocol::encodeMacroSetBuffer(offset, chunkData);
        if (encoded.hasError()) {
            if (callback) callback(encoded.error());
            return;
        }

        DeviceCommand command;
        command.payload = std::move(encoded).value();
        command.responseValidator = makeBufferHeaderValidator(command.payload);
        command.timeout = std::chrono::milliseconds(900);
        command.retryCount = 3;
        command.callback = [remaining, failed, callback, offset,
                             size](Result<std::vector<uint8_t>> raw) {
            if (!failed->load()) {
                bool thisFailed = raw.hasError();
                if (!thisFailed) {
                    auto decoded = protocol::decodeBufferResponse(
                        protocol::CommandId::MacroSetBuffer, offset, size, raw.value());
                    thisFailed = decoded.hasError();
                }
                if (thisFailed) failed->store(true);
            }
            if (remaining->fetch_sub(1) == 1) {
                if (callback) {
                    if (failed->load()) {
                        callback(Error{ErrorCode::WriteFailed, "Failed to write full macro buffer"});
                    } else {
                        callback(Result<void>{});
                    }
                }
            }
        };
        queue->enqueue(std::move(command));
    }
}

void DeviceManager::writeMacroBuffer(std::vector<uint8_t> buffer,
                                      std::function<void(Result<void>)> callback) {
    {
        std::lock_guard lock(mutex_);
        if (state_ != DeviceState::Ready || !commandQueue_) {
            if (callback) callback(Error{ErrorCode::DeviceNotOpen, "Device is not Ready"});
            return;
        }
    }

    if (buffer.size() != kMacroBufferSizeBytes) {
        if (callback) {
            callback(Error{ErrorCode::MalformedPacket, "buffer size must equal kMacroBufferSizeBytes"});
        }
        return;
    }

    auto sharedBuffer = std::make_shared<std::vector<uint8_t>>(std::move(buffer));
    constexpr uint16_t kLastByteOffset = kMacroBufferSizeBytes - 1;

    // The sequence is confirmed by a live round-trip test — see
    // the comment on writeMacroBuffer() in the header.
    sendMacroReset([this, sharedBuffer, callback](Result<void> resetResult) {
        if (resetResult.hasError()) {
            if (callback) callback(resetResult);
            return;
        }
        writeMacroBufferChunkExperimental(
            kLastByteOffset, {0xFF},
            [this, sharedBuffer, callback](Result<void> beginResult) {
                if (beginResult.hasError()) {
                    if (callback) callback(beginResult);
                    return;
                }
                writeMacroBufferContentChunks(
                    sharedBuffer, [this, callback](Result<void> contentResult) {
                        if (contentResult.hasError()) {
                            if (callback) callback(contentResult);
                            return;
                        }
                        writeMacroBufferChunkExperimental(kLastByteOffset, {0x00}, callback);
                    });
            });
    });
}

// --- Screen/backlight/time (interface B) ------------------------------

DeviceFilter DeviceManager::screenChannelFilter() {
    DeviceFilter filter;
    filter.vendorId = 0x320F;
    filter.productId = 0x5055;
    filter.usagePage = 0xFF1C;
    filter.usage = 0x92;
    return filter;
}

void DeviceManager::tryConnectScreenChannel(const std::vector<DeviceInfo>& discoveredDevices) {
    const auto filter = screenChannelFilter();
    const DeviceInfo* found = nullptr;
    for (const auto& device : discoveredDevices) {
        if (filter.matches(device)) {
            found = &device;
            break;
        }
    }
    if (!found) {
        if (logger_) {
            logger_->warning("DeviceManager",
                           "Screen channel (0xFF1C/0x92) not found — screen/underglow/time-sync "
                           "features unavailable this session");
        }
        return;
    }

    auto transport = transportFactory_();
    auto openResult = transport->open(*found);
    if (openResult.hasError()) {
        if (logger_) {
            logger_->warning("DeviceManager", "Failed to open screen channel: " +
                                                openResult.error().toLogString());
        }
        return;
    }

    auto sharedTransport = std::shared_ptr<IKeyboardTransport>(std::move(transport));
    auto queue = std::make_shared<CommandQueue>(sharedTransport, logger_);
    queue->start();

    // Sync heartbeat: INIT — the same command that is confirmed
    // by the read-only test and captured traffic (see PROTOCOL.md).
    std::promise<Result<std::vector<uint8_t>>> promise;
    auto future = promise.get_future();
    auto encoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Init, {});
    if (encoded.hasError()) {
        queue->stop();
        if (logger_) {
            logger_->warning("DeviceManager", "Failed to encode screen INIT probe");
        }
        return;
    }
    DeviceCommand probe;
    probe.payload = std::move(encoded).value();
    probe.responseValidator = makeScreenCommandByteValidator(probe.payload);
    probe.timeout = std::chrono::milliseconds(800);
    probe.retryCount = 2;
    probe.callback = [&promise](Result<std::vector<uint8_t>> result) {
        promise.set_value(std::move(result));
    };
    queue->enqueue(std::move(probe));
    auto probeResult = future.get();
    if (probeResult.hasError()) {
        queue->stop();
        if (logger_) {
            logger_->warning("DeviceManager",
                           "Screen channel opened but INIT probe failed: " +
                               probeResult.error().toLogString());
        }
        return;
    }

    {
        std::lock_guard lock(mutex_);
        screenTransport_ = std::move(sharedTransport);
        screenCommandQueue_ = std::move(queue);
    }
    if (logger_) {
        logger_->info("DeviceManager", "Screen channel (0xFF1C/0x92) connected");
    }
}

void DeviceManager::spawnScreenWorker(std::function<void()> task) {
    // We do not try to clean up finished threads on the fly (there is no
    // portable non-blocking way to know "this thread already finished" without
    // join()) — the vector accumulates for the duration of one Ready session and
    // is fully drained in joinScreenWorkers() on disconnect().
    // For this application's usage patterns (not thousands of calls per
    // second), this is a deliberately acceptable tradeoff.
    std::lock_guard lock(screenThreadsMutex_);
    screenThreads_.emplace_back(std::move(task));
}

void DeviceManager::joinScreenWorkers() {
    std::vector<std::thread> threads;
    {
        std::lock_guard lock(screenThreadsMutex_);
        threads = std::move(screenThreads_);
        screenThreads_.clear();
    }
    for (auto& t : threads) {
        if (t.joinable()) t.join();
    }
}

bool DeviceManager::screenChannelAvailable() const {
    std::lock_guard lock(mutex_);
    return screenCommandQueue_ != nullptr;
}

Result<std::vector<uint8_t>> DeviceManager::sendScreenBlocking(std::vector<uint8_t> payload,
                                                                 std::chrono::milliseconds timeout,
                                                                 int retryCount) {
    std::shared_ptr<CommandQueue> queue;
    {
        std::lock_guard lock(mutex_);
        if (!screenCommandQueue_) {
            return Error{ErrorCode::DeviceNotOpen, "Screen channel is not connected"};
        }
        queue = screenCommandQueue_;
    }

    std::promise<Result<std::vector<uint8_t>>> promise;
    auto future = promise.get_future();

    DeviceCommand command;
    command.payload = std::move(payload);
    command.responseValidator = makeScreenCommandByteValidator(command.payload);
    command.timeout = timeout;
    command.retryCount = retryCount;
    command.callback = [&promise](Result<std::vector<uint8_t>> result) {
        promise.set_value(std::move(result));
    };
    queue->enqueue(std::move(command));

    return future.get();
}

namespace {
// load_config()/writeConfig() — a sequence confirmed on real hardware
// (see PROTOCOL.md). Called ONLY from screenCommandQueue_'s worker thread
// (inside the async methods below, via
// std::thread) — sendScreenBlocking() blocks on a std::future, so
// these helpers must not be called directly from the UI/caller thread.
Result<protocol::ScreenConfig> loadScreenConfigBlocking(
    std::function<Result<std::vector<uint8_t>>(std::vector<uint8_t>, std::chrono::milliseconds, int)>
        send) {
    auto initEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Init, {});
    if (initEncoded.hasError()) return initEncoded.error();
    if (auto r = send(initEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }

    for (uint32_t i = 0; i < 9; ++i) {
        auto encoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::PrepRead,
                                                       std::vector<uint8_t>(4, 0), i * 4);
        if (encoded.hasError()) return encoded.error();
        if (auto r = send(encoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
            return r.error();
        }
    }
    {
        auto encoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::PrepRead,
                                                       std::vector<uint8_t>(1, 0), 36);
        if (encoded.hasError()) return encoded.error();
        if (auto r = send(encoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
            return r.error();
        }
    }

    auto commitEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Commit, {});
    if (commitEncoded.hasError()) return commitEncoded.error();
    if (auto r = send(commitEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }

    std::vector<uint8_t> config(protocol::kScreenConfigSize, 0);
    for (uint32_t i = 0; i < 12; ++i) {
        auto encoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::ReadConfig,
                                                       std::vector<uint8_t>(4, 0), i * 4);
        if (encoded.hasError()) return encoded.error();
        auto raw = send(encoded.value(), std::chrono::milliseconds(800), 2);
        if (raw.hasError()) return raw.error();
        auto decoded = protocol::decodeScreenResponse(protocol::ScreenCommandId::ReadConfig,
                                                        raw.value());
        if (decoded.hasError()) return decoded.error();
        std::copy(decoded.value().begin(), decoded.value().end(), config.begin() + i * 4);
    }

    return protocol::ScreenConfig::fromBytes(std::move(config));
}

Result<void> writeScreenConfigBlocking(
    const protocol::ScreenConfig& config,
    std::function<Result<std::vector<uint8_t>>(std::vector<uint8_t>, std::chrono::milliseconds, int)>
        send) {
    auto initEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Init, {});
    if (initEncoded.hasError()) return initEncoded.error();
    if (auto r = send(initEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }

    auto configEncoded =
        protocol::encodeScreenCommand(protocol::ScreenCommandId::WriteConfig, config.toBytes(), 0);
    if (configEncoded.hasError()) return configEncoded.error();
    if (auto r = send(configEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }

    auto commitEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Commit, {});
    if (commitEncoded.hasError()) return commitEncoded.error();
    if (auto r = send(commitEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }
    return {};
}

// A config-write variant SPECIFICALLY for starting an image upload
// session (see DeviceManager::uploadImage). Differs from
// writeScreenConfigBlocking by a double INIT before WriteConfig — this is
// NOT a typo: this exact sequence (INIT, INIT, CONFIG, COMMIT) is what
// the official GMK87 Configurator.app (Electron, gmk87-node) sends
// specifically before uploading frames, and that same command order is
// confirmed by this app's diagnostic.js (the "First/Second INIT Command"
// tests before "Configuration Frame"). The normal write path (win-lock/
// underglow/time) uses a single INIT and is already confirmed round-trip
// on real hardware — we do NOT touch that here. The image-upload path,
// unlike that one, is marked in PROTOCOL.md as confirmed ONLY from
// third-party application traffic, so here we deliberately replicate its
// sequence exactly, rather than relying on the assumption that a single
// INIT is sufficient.
Result<void> writeScreenConfigForUploadBlocking(
    const protocol::ScreenConfig& config,
    std::function<Result<std::vector<uint8_t>>(std::vector<uint8_t>, std::chrono::milliseconds, int)>
        send) {
    auto initEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Init, {});
    if (initEncoded.hasError()) return initEncoded.error();
    for (int i = 0; i < 2; ++i) {
        if (auto r = send(initEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
            return r.error();
        }
    }

    auto configEncoded =
        protocol::encodeScreenCommand(protocol::ScreenCommandId::WriteConfig, config.toBytes(), 0);
    if (configEncoded.hasError()) return configEncoded.error();
    if (auto r = send(configEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }

    auto commitEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Commit, {});
    if (commitEncoded.hasError()) return commitEncoded.error();
    if (auto r = send(commitEncoded.value(), std::chrono::milliseconds(800), 2); r.hasError()) {
        return r.error();
    }
    return {};
}
} // namespace

void DeviceManager::readScreenConfig(std::function<void(Result<protocol::ScreenConfig>)> callback) {
    spawnScreenWorker([this, callback]() {
        auto send = [this](std::vector<uint8_t> payload, std::chrono::milliseconds timeout,
                            int retries) { return sendScreenBlocking(std::move(payload), timeout, retries); };
        auto result = loadScreenConfigBlocking(send);
        if (callback) callback(result);
    });
}

void DeviceManager::writeScreenConfig(protocol::ScreenConfig config,
                                       std::function<void(Result<void>)> callback) {
    spawnScreenWorker([this, config = std::move(config), callback]() {
        auto send = [this](std::vector<uint8_t> payload, std::chrono::milliseconds timeout,
                            int retries) { return sendScreenBlocking(std::move(payload), timeout, retries); };
        auto result = writeScreenConfigBlocking(config, send);
        if (callback) callback(result);
    });
}

void DeviceManager::readModifyWriteScreenConfig(
    std::function<void(protocol::ScreenConfig&)> modifier,
    std::function<void(Result<void>)> callback) {
    readScreenConfig([this, modifier, callback](Result<protocol::ScreenConfig> current) {
        if (current.hasError()) {
            if (callback) callback(current.error());
            return;
        }
        protocol::ScreenConfig config = current.value();
        modifier(config);
        writeScreenConfig(std::move(config), callback);
    });
}

void DeviceManager::syncTime(std::function<void(Result<void>)> callback) {
    readModifyWriteScreenConfig(
        [](protocol::ScreenConfig& config) {
            const std::time_t t = std::time(nullptr);
            const std::tm* lt = std::localtime(&t);
            protocol::ScreenConfig::Time time;
            time.second = lt->tm_sec;
            time.minute = lt->tm_min;
            time.hour = lt->tm_hour;
            // reference.py uses isoweekday() (1=Monday..7=Sunday);
            // std::tm::tm_wday is 0=Sunday..6=Saturday, hence the conversion.
            time.dayOfWeek = lt->tm_wday == 0 ? 7 : lt->tm_wday;
            time.date = lt->tm_mday;
            time.month = lt->tm_mon + 1;
            time.year = lt->tm_year + 1900;
            config.setTime(time);
        },
        std::move(callback));
}

void DeviceManager::uploadImage(std::vector<std::vector<uint8_t>> slot0Frames,
                                 std::vector<std::vector<uint8_t>> slot1Frames,
                                 uint16_t frameDurationMs, uint8_t showImage,
                                 std::function<void(Result<void>)> callback) {
    for (const auto& frame : slot0Frames) {
        if (frame.size() != protocol::kScreenFrameSize) {
            if (callback) {
                callback(Error{ErrorCode::MalformedPacket,
                                "slot0 frame size must equal kScreenFrameSize"});
            }
            return;
        }
    }
    for (const auto& frame : slot1Frames) {
        if (frame.size() != protocol::kScreenFrameSize) {
            if (callback) {
                callback(Error{ErrorCode::MalformedPacket,
                                "slot1 frame size must equal kScreenFrameSize"});
            }
            return;
        }
    }
    if (slot0Frames.size() + slot1Frames.size() > 36) {
        if (callback) {
            callback(Error{ErrorCode::MalformedPacket,
                            "too many total frames (max 36, see PROTOCOL.md)"});
        }
        return;
    }

    auto slot0 = std::make_shared<std::vector<std::vector<uint8_t>>>(std::move(slot0Frames));
    auto slot1 = std::make_shared<std::vector<std::vector<uint8_t>>>(std::move(slot1Frames));

    // Step 1: read the current config, then — in ONE continuous blocking
    // sequence on the worker thread — write it via a double INIT
    // (writeScreenConfigForUploadBlocking, see its comment) and
    // immediately continue with READY/FRAME_DATA/COMMIT with no
    // intermediate operations. This replicates the official GMK87
    // Configurator.app command order exactly (unlike ordinary settings,
    // here we don't rely on the assumption that a single INIT suffices —
    // see PROTOCOL.md).
    readScreenConfig([this, slot0, slot1, frameDurationMs, showImage, callback](
                          Result<protocol::ScreenConfig> current) {
        if (current.hasError()) {
            if (callback) callback(current.error());
            return;
        }
        protocol::ScreenConfig config = current.value();
        config.setImage1Frames(static_cast<uint8_t>(slot0->size()));
        config.setImage2Frames(static_cast<uint8_t>(slot1->size()));
        config.setShowImage(showImage);
        config.setFrameDurationMs(frameDurationMs);

        spawnScreenWorker([this, slot0, slot1, callback, config = std::move(config)]() {
            auto send = [this](std::vector<uint8_t> payload, std::chrono::milliseconds timeout,
                                int retries) {
                return sendScreenBlocking(std::move(payload), timeout, retries);
            };
            if (auto r = writeScreenConfigForUploadBlocking(config, send); r.hasError()) {
                if (callback) callback(r.error());
                return;
            }

            // Step 2: READY(0x23) -> INIT(0x01) — start of the upload
            // session (see PROTOCOL.md — confirmed from captured traffic).
            auto readyEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Ready, {});
            auto initEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Init, {});
            if (readyEncoded.hasError() || initEncoded.hasError()) {
                if (callback) callback(Error{ErrorCode::MalformedPacket, "encode failed"});
                return;
            }
            if (auto r = sendScreenBlocking(readyEncoded.value(), std::chrono::milliseconds(800), 2);
                r.hasError()) {
                if (callback) callback(r.error());
                return;
            }
            if (auto r = sendScreenBlocking(initEncoded.value(), std::chrono::milliseconds(800), 2);
                r.hasError()) {
                if (callback) callback(r.error());
                return;
            }

            // Step 3: FRAME_DATA(0x21) — both slots as one continuous
            // stream, in chunks of kMaxScreenDataChunk bytes, strictly
            // sequential (the device tracks position — we don't
            // parallelize this, unlike the independent chunks of the
            // keymap buffer).
            std::vector<uint8_t> combined;
            combined.reserve((slot0->size() + slot1->size()) * protocol::kScreenFrameSize);
            for (const auto& frame : *slot0) combined.insert(combined.end(), frame.begin(), frame.end());
            for (const auto& frame : *slot1) combined.insert(combined.end(), frame.begin(), frame.end());

            for (size_t pos = 0; pos < combined.size(); pos += protocol::kMaxScreenDataChunk) {
                const size_t size = std::min(protocol::kMaxScreenDataChunk, combined.size() - pos);
                std::vector<uint8_t> chunk(combined.begin() + static_cast<long>(pos),
                                            combined.begin() + static_cast<long>(pos + size));
                auto encoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::FrameData,
                                                               chunk, static_cast<uint32_t>(pos));
                if (encoded.hasError()) {
                    if (callback) callback(encoded.error());
                    return;
                }
                if (auto r = sendScreenBlocking(encoded.value(), std::chrono::milliseconds(800), 2);
                    r.hasError()) {
                    if (callback) callback(r.error());
                    return;
                }
            }

            // Step 4: COMMIT(0x02) — end of the upload session.
            auto commitEncoded = protocol::encodeScreenCommand(protocol::ScreenCommandId::Commit, {});
            if (commitEncoded.hasError()) {
                if (callback) callback(commitEncoded.error());
                return;
            }
            auto commitResult =
                sendScreenBlocking(commitEncoded.value(), std::chrono::milliseconds(800), 2);
            if (callback) {
                callback(commitResult.hasError() ? Result<void>{commitResult.error()}
                                                   : Result<void>{});
            }
        });
    });
}

} // namespace zuoya::core
