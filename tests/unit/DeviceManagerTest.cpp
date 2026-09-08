#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <mutex>

#include "core/DeviceDiscovery/MockDeviceDiscovery.h"
#include "core/DeviceManager/DeviceManager.h"
#include "core/Protocol/KeyboardProtocol.h"
#include "core/Protocol/MacroCodec.h"
#include "core/Protocol/ScreenProtocol.h"
#include "core/Transport/MockKeyboardTransport.h"

using namespace zuoya::core;

namespace {

// Blocks until the callback is invoked or the test times out — all
// asynchronous DeviceManager methods invoke their callback on their
// own/worker thread.
template <typename T>
class Latch {
public:
    void set(T value) {
        std::lock_guard lock(mutex_);
        value_ = std::move(value);
        ready_ = true;
        cv_.notify_all();
    }

    [[nodiscard]] T wait() {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, std::chrono::seconds(5), [this] { return ready_; });
        return std::move(*value_);
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    bool ready_ = false;
    std::optional<T> value_;
};

DeviceInfo makeZuoyaDevice() {
    DeviceInfo device;
    device.vendorId = 0x320F;
    device.productId = 0x5055;
    device.usagePage = 0xFF60;
    device.usage = 0x61;
    device.interfacePath = "mock:zuoya";
    device.manufacturer = "RDR";
    device.product = "ZUOYA GMK104";
    return device;
}

// Second HID interface (screen/lighting/time) — see PROTOCOL.md.
DeviceInfo makeZuoyaScreenDevice() {
    DeviceInfo device;
    device.vendorId = 0x320F;
    device.productId = 0x5055;
    device.usagePage = 0xFF1C;
    device.usage = 0x92;
    device.interfacePath = "mock:zuoya-screen";
    device.manufacturer = "RDR";
    device.product = "ZUOYA GMK104";
    return device;
}

// A transport that responds with confirmed (PROTOCOL.md) bytes for
// GetProtocolVersion/GetLayerCount/DynamicKeymapGetBuffer/SetBuffer and an
// error envelope for everything else. The layout buffer in the mock holds
// deterministic bytes derived from the offset (offset_hi/offset_lo as a
// pseudo-keycode) — convenient for verifying that each chunk is actually
// written/read to its correct position; these are not confirmed real
// device values.
DeviceManager::TransportFactory makeRespondingTransportFactory() {
    return []() -> std::unique_ptr<IKeyboardTransport> {
        auto transport = std::make_unique<MockKeyboardTransport>();
        auto* raw = transport.get();
        auto mockLayerBuffer =
            std::make_shared<std::vector<uint8_t>>(DeviceManager::kLayerStrideBytes, 0);
        for (uint16_t i = 0; i < DeviceManager::kLayerStrideBytes; i += 2) {
            (*mockLayerBuffer)[i] = static_cast<uint8_t>(i >> 8);
            (*mockLayerBuffer)[i + 1] = static_cast<uint8_t>(i & 0xFF);
        }
        // The macro buffer persists across requests (unlike the old
        // MacroGetBuffer handler below, which always answered with 0xFF) —
        // needed to verify readMacroBuffer()/writeMacroBuffer() as a whole,
        // not just a single chunk's byte framing. Initial state is the
        // "erased flash" pattern confirmed on the real device
        // (see PROTOCOL.md).
        auto mockMacroBuffer = std::make_shared<std::vector<uint8_t>>(
            DeviceManager::kMacroBufferSizeBytes, 0xFF);
        // Initial RGB state — real values confirmed (PROTOCOL.md), captured
        // from the device before any test-induced changes.
        auto mockRgb = std::make_shared<std::array<uint8_t, 5>>(
            std::array<uint8_t, 5>{4, 8, 2, 0x15, 0xFF}); // brightness,effect,speed,hue,sat
        // Real 48-byte screen-channel config read from the device (see
        // PROTOCOL.md / ScreenProtocolTest.cpp) — the same constant used in
        // the ScreenConfig tests, for consistency across test levels.
        auto mockScreenConfig = std::make_shared<std::vector<uint8_t>>(std::vector<uint8_t>{
            0x00, 0x01, 0x04, 0x02, 0x00, 0x01, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x02, 0xff, 0x00, 0x00, 0x49, 0x23,
            0x48, 0x22, 0x01, 0x31, 0x08, 0x26, 0x00, 0x64, 0x00, 0x00, 0x11, 0x00});
        raw->setWriteObserver([raw, mockLayerBuffer, mockMacroBuffer, mockRgb,
                                mockScreenConfig](const std::vector<uint8_t>& tx) {
            // The screen channel (interface B) uses a completely different
            // packet format (report id 0x04, 64 bytes) from interface C
            // (32 bytes, cmd byte at position 0) — size alone unambiguously
            // distinguishes the protocols, with no collisions against
            // interface C commands.
            if (tx.size() == protocol::kScreenReportSize && tx[0] == 0x04) {
                std::vector<uint8_t> rx(protocol::kScreenResponseSize, 0);
                rx[0] = tx[0];
                rx[1] = tx[1];
                rx[2] = tx[2];
                rx[3] = tx[3];
                const auto cmd = static_cast<protocol::ScreenCommandId>(tx[3]);
                if (cmd == protocol::ScreenCommandId::ReadConfig) {
                    const auto pos = static_cast<size_t>(tx[5] | (tx[6] << 8) | (tx[7] << 16));
                    for (size_t i = 0; i < 4 && pos + i < mockScreenConfig->size(); ++i) {
                        rx[4 + i] = (*mockScreenConfig)[pos + i];
                    }
                } else if (cmd == protocol::ScreenCommandId::WriteConfig) {
                    const uint8_t len = tx[4];
                    for (uint8_t i = 0; i < len && i < mockScreenConfig->size(); ++i) {
                        (*mockScreenConfig)[i] = tx[8 + i];
                    }
                }
                // Init/PrepRead/Commit/Ready/FrameData -> simply echo the
                // header back (matches real device behavior — see
                // PROTOCOL.md).
                raw->queueInboundReport(rx);
                return;
            }

            std::vector<uint8_t> rx(protocol::kReportSize, 0);
            if (tx[0] == static_cast<uint8_t>(protocol::CommandId::GetProtocolVersion)) {
                rx[0] = 0x01;
                rx[2] = 0xFF;
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::GetLayerCount)) {
                rx[0] = 0x11;
                rx[1] = 0x04;
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::DynamicKeymapGetBuffer)) {
                const auto offset = static_cast<uint16_t>((tx[1] << 8) | tx[2]);
                const uint8_t size = tx[3];
                rx[0] = tx[0];
                rx[1] = tx[1];
                rx[2] = tx[2];
                rx[3] = tx[3];
                for (uint8_t i = 0; i < size && (offset % DeviceManager::kLayerStrideBytes) + i <
                                                     mockLayerBuffer->size();
                     ++i) {
                    rx[4 + i] = (*mockLayerBuffer)[(offset % DeviceManager::kLayerStrideBytes) + i];
                }
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::DynamicKeymapSetBuffer)) {
                const auto offset = static_cast<uint16_t>((tx[1] << 8) | tx[2]);
                const uint8_t size = tx[3];
                for (uint8_t i = 0;
                     i < size &&
                     (offset % DeviceManager::kLayerStrideBytes) + i < mockLayerBuffer->size();
                     ++i) {
                    (*mockLayerBuffer)[(offset % DeviceManager::kLayerStrideBytes) + i] = tx[4 + i];
                }
                rx = tx; // SET_BUFFER echo-confirmation (see PROTOCOL.md round-trip test)
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::CustomGetValue) &&
                       tx[1] == protocol::kRgbMatrixChannel) {
                rx[0] = tx[0];
                rx[1] = tx[1];
                rx[2] = tx[2];
                if (tx[2] == static_cast<uint8_t>(protocol::RgbMatrixValue::Color)) {
                    rx[3] = (*mockRgb)[3];
                    rx[4] = (*mockRgb)[4];
                } else if (tx[2] >= 1 && tx[2] <= 3) {
                    rx[3] = (*mockRgb)[tx[2] - 1];
                }
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::MacroGetBuffer)) {
                // Reads from the persistent mockMacroBuffer (initially all
                // 0xFF — the confirmed "erased flash" pattern, see
                // PROTOCOL.md; reflects what was actually written via
                // MacroSetBuffer).
                const auto offset = static_cast<uint16_t>((tx[1] << 8) | tx[2]);
                const uint8_t size = tx[3];
                rx[0] = tx[0];
                rx[1] = tx[1];
                rx[2] = tx[2];
                rx[3] = tx[3];
                for (uint8_t i = 0; i < size && offset + i < mockMacroBuffer->size(); ++i) {
                    rx[4 + i] = (*mockMacroBuffer)[offset + i];
                }
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::MacroReset)) {
                // The real device responds with an exact echo of the
                // command byte (see PROTOCOL.md) — we emulate the same
                // thing, including resetting the buffer to 0xFF (the same
                // semantics as the real macro_reset).
                std::fill(mockMacroBuffer->begin(), mockMacroBuffer->end(), 0xFF);
                rx = tx;
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::MacroSetBuffer)) {
                const auto offset = static_cast<uint16_t>((tx[1] << 8) | tx[2]);
                const uint8_t size = tx[3];
                for (uint8_t i = 0; i < size && offset + i < mockMacroBuffer->size(); ++i) {
                    (*mockMacroBuffer)[offset + i] = tx[4 + i];
                }
                rx = tx; // echo-confirmation (same mechanism as DynamicKeymapSetBuffer)
            } else if (tx[0] == static_cast<uint8_t>(protocol::CommandId::CustomSetValue) &&
                       tx[1] == protocol::kRgbMatrixChannel) {
                if (tx[2] == static_cast<uint8_t>(protocol::RgbMatrixValue::Color)) {
                    (*mockRgb)[3] = tx[3];
                    (*mockRgb)[4] = tx[4];
                } else if (tx[2] >= 1 && tx[2] <= 3) {
                    (*mockRgb)[tx[2] - 1] = tx[3];
                }
                rx = tx; // write echo-confirmation (see PROTOCOL.md round-trip test)
            } else {
                rx[0] = 0x01;
                rx[2] = 0x09;
            }
            raw->queueInboundReport(rx);
        });
        return transport;
    };
}

} // namespace

TEST(DeviceManagerTest, ConnectAgainstMockReachesReadyState) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    std::vector<DeviceState> observedStates;
    std::mutex statesMutex;
    manager.setStateChangedCallback([&](DeviceState s) {
        std::lock_guard lock(statesMutex);
        observedStates.push_back(s);
    });

    Latch<Result<void>> latch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&latch](Result<void> r) { latch.set(std::move(r)); });

    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(manager.state(), DeviceState::Ready);
    ASSERT_TRUE(manager.currentDevice().has_value());
    EXPECT_EQ(manager.currentDevice()->vendorId, 0x320Fu);

    {
        std::lock_guard lock(statesMutex);
        // Discovering -> Connecting -> Connected -> Synchronizing -> Ready
        ASSERT_EQ(observedStates.size(), 5u);
        EXPECT_EQ(observedStates[0], DeviceState::Discovering);
        EXPECT_EQ(observedStates[1], DeviceState::Connecting);
        EXPECT_EQ(observedStates[2], DeviceState::Connected);
        EXPECT_EQ(observedStates[3], DeviceState::Synchronizing);
        EXPECT_EQ(observedStates[4], DeviceState::Ready);
    }

    // IMPORTANT: unsubscribe the callback before statesMutex/observedStates
    // go out of scope. `manager` is declared ABOVE them, so under normal
    // (reverse) local-variable destruction order it would be destroyed
    // LAST — and ~DeviceManager() calls disconnect(), which emits one more
    // state (Disconnected) through the still-registered callback, which
    // would then touch the already-destroyed statesMutex/observedStates.
    // The real code (ui::DeviceViewModel) correctly unsubscribes in its
    // own destructor for the same reason — here the test must do the same
    // thing explicitly.
    manager.setStateChangedCallback(nullptr);
}

TEST(DeviceManagerTest, ConnectFailsWhenNoDeviceMatchesFilter) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({}); // empty

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> latch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&latch](Result<void> r) { latch.set(std::move(r)); });

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotFound);
    EXPECT_EQ(manager.state(), DeviceState::Error);
}

TEST(DeviceManagerTest, ConnectFailsWhenDiscoveryReportsFailure) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setFailure(Error{ErrorCode::PermissionDenied, "mock permission failure"});

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> latch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&latch](Result<void> r) { latch.set(std::move(r)); });

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::PermissionDenied);
    EXPECT_EQ(manager.state(), DeviceState::Error);
}

TEST(DeviceManagerTest, GetProtocolVersionAndLayerCountWorkWhenReady) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<uint16_t>> versionLatch;
    manager.getProtocolVersion([&versionLatch](Result<uint16_t> r) { versionLatch.set(std::move(r)); });
    auto version = versionLatch.wait();
    ASSERT_TRUE(version.hasValue());
    EXPECT_EQ(version.value(), 0x00FF);

    Latch<Result<uint8_t>> layerLatch;
    manager.getLayerCount([&layerLatch](Result<uint8_t> r) { layerLatch.set(std::move(r)); });
    auto layers = layerLatch.wait();
    ASSERT_TRUE(layers.hasValue());
    EXPECT_EQ(layers.value(), 4);

    EXPECT_TRUE(manager.capabilities().rgbLighting);
    EXPECT_TRUE(manager.capabilities().multipleLayers);
    EXPECT_EQ(manager.capabilities().layerCount, 4u);
}

TEST(DeviceManagerTest, GetProtocolVersionFailsWhenNotReady) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<uint16_t>> latch;
    manager.getProtocolVersion([&latch](Result<uint16_t> r) { latch.set(std::move(r)); });

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
}

TEST(DeviceManagerTest, DisconnectReturnsToDisconnectedAndClearsState) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    manager.disconnect();

    EXPECT_EQ(manager.state(), DeviceState::Disconnected);
    EXPECT_FALSE(manager.currentDevice().has_value());
    EXPECT_FALSE(manager.capabilities().rgbLighting);
}

TEST(DeviceManagerTest, ReconnectAfterDisconnectSucceeds) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> firstConnect;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&firstConnect](Result<void> r) { firstConnect.set(std::move(r)); });
    ASSERT_TRUE(firstConnect.wait().hasValue());

    manager.disconnect();
    ASSERT_EQ(manager.state(), DeviceState::Disconnected);

    Latch<Result<void>> secondConnect;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&secondConnect](Result<void> r) { secondConnect.set(std::move(r)); });
    ASSERT_TRUE(secondConnect.wait().hasValue());
    EXPECT_EQ(manager.state(), DeviceState::Ready);
}

// Phase 11 (Stabilization): the device physically loses and regains its
// connection during normal use (cable reconnection, host sleep/wake, etc. —
// see spec, section 37 on Reconnecting). A single connect/disconnect cycle
// is already covered above — this test runs several cycles back to back to
// catch cumulative bugs (CommandQueue/worker-thread leaks, "stuck"
// capabilities/currentDevice state) that a single cycle would not reveal.
TEST(DeviceManagerTest, RepeatedConnectDisconnectCyclesRemainStable) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});

    DeviceManager manager(discovery, makeRespondingTransportFactory());

    for (int cycle = 0; cycle < 10; ++cycle) {
        Latch<Result<void>> connectLatch;
        manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                         [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
        ASSERT_TRUE(connectLatch.wait().hasValue()) << "cycle " << cycle;
        EXPECT_EQ(manager.state(), DeviceState::Ready) << "cycle " << cycle;
        ASSERT_TRUE(manager.currentDevice().has_value()) << "cycle " << cycle;
        EXPECT_TRUE(manager.capabilities().rgbLighting) << "cycle " << cycle;

        manager.disconnect();
        EXPECT_EQ(manager.state(), DeviceState::Disconnected) << "cycle " << cycle;
        EXPECT_FALSE(manager.currentDevice().has_value()) << "cycle " << cycle;
        EXPECT_FALSE(manager.capabilities().rgbLighting) << "cycle " << cycle;
    }
}

TEST(DeviceManagerTest, ConfirmedFilterMatchesResearchedDeviceIdentity) {
    const auto filter = DeviceManager::confirmedZuoyaGmk104Filter();
    ASSERT_TRUE(filter.vendorId.has_value());
    ASSERT_TRUE(filter.productId.has_value());
    ASSERT_TRUE(filter.usagePage.has_value());
    ASSERT_TRUE(filter.usage.has_value());
    EXPECT_EQ(*filter.vendorId, 0x320F);
    EXPECT_EQ(*filter.productId, 0x5055);
    EXPECT_EQ(*filter.usagePage, 0xFF60);
    EXPECT_EQ(*filter.usage, 0x61);
}

TEST(DeviceManagerTest, ReadKeymapLayerReturnsFullBufferAssembledFromChunks) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<std::vector<uint8_t>>> latch;
    manager.readKeymapLayer(0, [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().size(), DeviceManager::kLayerStrideBytes);
    // The mock fills the buffer with offset_hi/offset_lo at every even
    // position (see makeRespondingTransportFactory) — we verify that
    // chunks are assembled in the right order at the right positions,
    // not shuffled or truncated.
    EXPECT_EQ(result.value()[0], 0x00);
    EXPECT_EQ(result.value()[1], 0x00);
    EXPECT_EQ(result.value()[100], 0x00);
    EXPECT_EQ(result.value()[101], 100);
    EXPECT_EQ(result.value()[250], 0x00);
    EXPECT_EQ(result.value()[251], 250);
}

TEST(DeviceManagerTest, WriteKeymapEntryRoundTripsThroughReadKeymapLayer) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    // offset=2 corresponds to F1 in the real layout (see PROTOCOL.md) —
    // here it's simply an arbitrary position for testing a write.
    Latch<Result<void>> writeLatch;
    manager.writeKeymapEntry(0, 2, 0x0029 /* KC_ESCAPE */,
                              [&writeLatch](Result<void> r) { writeLatch.set(std::move(r)); });
    ASSERT_TRUE(writeLatch.wait().hasValue());

    Latch<Result<std::vector<uint8_t>>> readLatch;
    manager.readKeymapLayer(0, [&readLatch](Result<std::vector<uint8_t>> r) { readLatch.set(std::move(r)); });
    auto result = readLatch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value()[2], 0x00);
    EXPECT_EQ(result.value()[3], 0x29);
}

TEST(DeviceManagerTest, WriteKeymapLayerWritesFullBufferInChunks) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    std::vector<uint8_t> newBuffer(DeviceManager::kLayerStrideBytes, 0xAB);

    Latch<Result<void>> writeLatch;
    manager.writeKeymapLayer(0, newBuffer,
                              [&writeLatch](Result<void> r) { writeLatch.set(std::move(r)); });
    ASSERT_TRUE(writeLatch.wait().hasValue());

    Latch<Result<std::vector<uint8_t>>> readLatch;
    manager.readKeymapLayer(0, [&readLatch](Result<std::vector<uint8_t>> r) { readLatch.set(std::move(r)); });
    auto result = readLatch.wait();
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value(), newBuffer);
}

TEST(DeviceManagerTest, ReadKeymapLayerFailsWhenNotReady) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<std::vector<uint8_t>>> latch;
    manager.readKeymapLayer(0, [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
}

TEST(DeviceManagerTest, GetRgbStateReturnsInitialMockValues) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<DeviceManager::RgbState>> latch;
    manager.getRgbState([&latch](Result<DeviceManager::RgbState> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    // The values from the mock match the actually confirmed (PROTOCOL.md)
    // device readings at the time of the investigation.
    EXPECT_EQ(result.value().brightness, 4);
    EXPECT_EQ(result.value().effect, 8);
    EXPECT_EQ(result.value().effectSpeed, 2);
    EXPECT_EQ(result.value().hue, 0x15);
    EXPECT_EQ(result.value().saturation, 0xFF);
}

TEST(DeviceManagerTest, SetRgbBrightnessRoundTripsThroughGetRgbState) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<void>> setLatch;
    manager.setRgbBrightness(2, [&setLatch](Result<void> r) { setLatch.set(std::move(r)); });
    ASSERT_TRUE(setLatch.wait().hasValue());

    Latch<Result<DeviceManager::RgbState>> getLatch;
    manager.getRgbState([&getLatch](Result<DeviceManager::RgbState> r) { getLatch.set(std::move(r)); });
    auto result = getLatch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().brightness, 2);
    // Neighboring fields must not have changed — this checks field
    // isolation within encodeCustomSetValue/decodeCustomGetValueByte.
    EXPECT_EQ(result.value().effect, 8);
}

TEST(DeviceManagerTest, SetRgbColorRoundTripsThroughGetRgbState) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<void>> setLatch;
    manager.setRgbColor(0x00, 0xFF, [&setLatch](Result<void> r) { setLatch.set(std::move(r)); });
    ASSERT_TRUE(setLatch.wait().hasValue());

    Latch<Result<DeviceManager::RgbState>> getLatch;
    manager.getRgbState([&getLatch](Result<DeviceManager::RgbState> r) { getLatch.set(std::move(r)); });
    auto result = getLatch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().hue, 0x00);
    EXPECT_EQ(result.value().saturation, 0xFF);
}

TEST(DeviceManagerTest, GetRgbStateFailsWhenNotReady) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<DeviceManager::RgbState>> latch;
    manager.getRgbState([&latch](Result<DeviceManager::RgbState> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
}

TEST(DeviceManagerTest, ReadMacroBufferChunkReturnsEmptyPatternObservedOnRealDevice) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<std::vector<uint8_t>>> latch;
    manager.readMacroBufferChunk(0, 16,
                                  [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().size(), 16u);
    for (uint8_t b : result.value()) {
        EXPECT_EQ(b, 0xFF);
    }
}

TEST(DeviceManagerTest, WriteMacroBufferChunkExperimentalRoundTrips) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<void>> writeLatch;
    manager.writeMacroBufferChunkExperimental(
        0, {0x01, 0x02, 0x03}, [&writeLatch](Result<void> r) { writeLatch.set(std::move(r)); });
    auto result = writeLatch.wait();
    ASSERT_TRUE(result.hasValue());
}

TEST(DeviceManagerTest, ReadMacroBufferReturnsFullEmptyBufferAssembledFromChunks) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    Latch<Result<std::vector<uint8_t>>> latch;
    manager.readMacroBuffer([&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().size(), DeviceManager::kMacroBufferSizeBytes);
    for (uint8_t b : result.value()) {
        EXPECT_EQ(b, 0xFF);
    }
}

TEST(DeviceManagerTest, WriteMacroBufferRoundTripsThroughReadMacroBufferUsingRealCapturedFormat) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    // Slot 0 is the real example from macros.pcapng (see MacroCodecTest
    // and PROTOCOL.md); the remaining 15 slots are empty.
    std::array<std::vector<protocol::MacroAction>, protocol::kMacroSlotCount> slots{};
    slots[0] = {protocol::MacroAction::makeDown(0xE1), protocol::MacroAction::makeTap(0xE2),
                protocol::MacroAction::makeText("sa"), protocol::MacroAction::makeUp(0xE1),
                protocol::MacroAction::makeText("dasd")};
    auto encoded = protocol::encodeMacroBuffer(slots);
    ASSERT_TRUE(encoded.hasValue());
    std::vector<uint8_t> buffer(encoded.value().begin(), encoded.value().end());

    Latch<Result<void>> writeLatch;
    manager.writeMacroBuffer(buffer, [&writeLatch](Result<void> r) { writeLatch.set(std::move(r)); });
    ASSERT_TRUE(writeLatch.wait().hasValue());

    Latch<Result<std::vector<uint8_t>>> readLatch;
    manager.readMacroBuffer([&readLatch](Result<std::vector<uint8_t>> r) { readLatch.set(std::move(r)); });
    auto result = readLatch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), buffer);

    std::array<uint8_t, protocol::kMacroBufferSize> readBuffer{};
    std::copy(result.value().begin(), result.value().end(), readBuffer.begin());
    const auto decodedSlots = protocol::decodeMacroBuffer(readBuffer);
    ASSERT_EQ(decodedSlots[0].size(), 5u);
    EXPECT_EQ(decodedSlots[0][2].text, "sa");
    EXPECT_EQ(decodedSlots[0][4].text, "dasd");
    EXPECT_TRUE(decodedSlots[1].empty());
}

TEST(DeviceManagerTest, ReadMacroBufferFailsWhenNotReady) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<std::vector<uint8_t>>> latch;
    manager.readMacroBuffer([&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); });
    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
}

// --- Screen channel (interface B) --------------------------------------

TEST(DeviceManagerTest, ScreenChannelUnavailableWhenInterfaceBMissing) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice()}); // interface C only, no screen channel
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());

    // The absence of the screen channel does NOT prevent the main connection.
    EXPECT_EQ(manager.state(), DeviceState::Ready);
    EXPECT_FALSE(manager.screenChannelAvailable());

    Latch<Result<protocol::ScreenConfig>> readLatch;
    manager.readScreenConfig([&readLatch](Result<protocol::ScreenConfig> r) {
        readLatch.set(std::move(r));
    });
    auto result = readLatch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
}

TEST(DeviceManagerTest, ReadScreenConfigReturnsRealCapturedValues) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice(), makeZuoyaScreenDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());
    ASSERT_TRUE(manager.screenChannelAvailable());

    Latch<Result<protocol::ScreenConfig>> readLatch;
    manager.readScreenConfig([&readLatch](Result<protocol::ScreenConfig> r) {
        readLatch.set(std::move(r));
    });
    auto result = readLatch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().underglowEffect(), 1);
    EXPECT_EQ(result.value().underglowBrightness(), 4);
    EXPECT_EQ(result.value().image1Frames(), 73);
    EXPECT_EQ(result.value().image2Frames(), 17);
}

TEST(DeviceManagerTest, SyncTimeUpdatesOnlyTimeFields) {
    auto discovery = std::make_shared<MockDeviceDiscovery>();
    discovery->setDevices({makeZuoyaDevice(), makeZuoyaScreenDevice()});
    DeviceManager manager(discovery, makeRespondingTransportFactory());

    Latch<Result<void>> connectLatch;
    manager.connect(DeviceManager::confirmedZuoyaGmk104Filter(),
                     [&connectLatch](Result<void> r) { connectLatch.set(std::move(r)); });
    ASSERT_TRUE(connectLatch.wait().hasValue());
    ASSERT_TRUE(manager.screenChannelAvailable());

    Latch<Result<void>> syncLatch;
    manager.syncTime([&syncLatch](Result<void> r) { syncLatch.set(std::move(r)); });
    ASSERT_TRUE(syncLatch.wait().hasValue());

    Latch<Result<protocol::ScreenConfig>> readLatch;
    manager.readScreenConfig([&readLatch](Result<protocol::ScreenConfig> r) {
        readLatch.set(std::move(r));
    });
    auto result = readLatch.wait();
    ASSERT_TRUE(result.hasValue());
    // Underglow/LED/image slots — must NOT have changed
    // (read-modify-write only touches the time bytes, [35..41]).
    EXPECT_EQ(result.value().underglowEffect(), 1);
    EXPECT_EQ(result.value().underglowBrightness(), 4);
    EXPECT_EQ(result.value().image1Frames(), 73);
    EXPECT_EQ(result.value().image2Frames(), 17);

    const auto now = std::time(nullptr);
    const auto* lt = std::localtime(&now);
    const auto t = result.value().time();
    EXPECT_EQ(t.year, lt->tm_year + 1900);
    EXPECT_EQ(t.month, lt->tm_mon + 1);
    EXPECT_EQ(t.date, lt->tm_mday);
}
