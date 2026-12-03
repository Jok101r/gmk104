#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "core/Capabilities/DeviceCapabilities.h"
#include "core/DeviceDiscovery/IDeviceDiscovery.h"
#include "core/Error/Result.h"
#include "core/Logging/Logger.h"
#include "core/Protocol/KeyboardProtocol.h"
#include "core/Protocol/MacroCodec.h"
#include "core/Protocol/ScreenProtocol.h"
#include "core/Queue/CommandQueue.h"
#include "core/Transport/DeviceFilter.h"
#include "core/Transport/DeviceInfo.h"
#include "core/Transport/IKeyboardTransport.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// DeviceState — see TZ (spec), section 9.
// ---------------------------------------------------------------------------
enum class DeviceState {
    Disconnected,
    Discovering,
    Connecting,
    Connected,
    Synchronizing,
    Ready,
    Updating, // reserved for firmware update (TZ, section 33) — unused until Phase 12+
    Error,
    Reconnecting,
};

[[nodiscard]] constexpr const char* toString(DeviceState state) noexcept {
    switch (state) {
        case DeviceState::Disconnected:  return "Disconnected";
        case DeviceState::Discovering:   return "Discovering";
        case DeviceState::Connecting:    return "Connecting";
        case DeviceState::Connected:     return "Connected";
        case DeviceState::Synchronizing: return "Synchronizing";
        case DeviceState::Ready:         return "Ready";
        case DeviceState::Updating:      return "Updating";
        case DeviceState::Error:         return "Error";
        case DeviceState::Reconnecting:  return "Reconnecting";
    }
    return "Unknown";
}

// ---------------------------------------------------------------------------
// DeviceManager
//
// The only component that opens the transport and owns the
// CommandQueue (TZ, section 9). The UI/service layer must only go
// through DeviceManager, never directly into IKeyboardTransport.
//
// Connection runs on a worker thread. Disconnect waits for connection and
// pending I/O to finish. Public data-reading commands complete via callbacks.
//
// A deliberate scope limitation for Phase 4 (TZ, section 46: "it is
// safe to read information from the device"): only
// getProtocolVersion()/getLayerCount() exist here. Codecs for RGB Matrix and
// the keymap are already implemented in core/Protocol/KeyboardProtocol.h (the
// entire confirmed protocol is documented and covered by tests), but the public
// DeviceManager API for them will be added in Phase 6/7, once a
// real consumer appears (UI Key Mapping/Lighting) — this is a deliberate decision,
// not an oversight.
// ---------------------------------------------------------------------------
class DeviceManager {
public:
    using TransportFactory = std::function<std::unique_ptr<IKeyboardTransport>()>;
    using StateChangedCallback = std::function<void(DeviceState)>;

    DeviceManager(std::shared_ptr<IDeviceDiscovery> discovery, TransportFactory transportFactory,
                  std::shared_ptr<Logger> logger = nullptr);
    ~DeviceManager();

    DeviceManager(const DeviceManager&) = delete;
    DeviceManager& operator=(const DeviceManager&) = delete;

    // Confirmed filter for the real device (see PROTOCOL.md):
    // VID=0x320F, PID=0x5055, usagePage=0xFF60, usage=0x61 — "interface C",
    // the only one of the three duplicate command channels that behaves
    // predictably and cleanly.
    [[nodiscard]] static DeviceFilter confirmedZuoyaGmk104Filter();

    void setStateChangedCallback(StateChangedCallback callback);
    [[nodiscard]] DeviceState state() const;
    [[nodiscard]] std::optional<DeviceInfo> currentDevice() const;
    [[nodiscard]] DeviceCapabilities capabilities() const;

    // Discovering -> Connecting -> Connected -> Synchronizing -> Ready,
    // or -> Error at any step. onComplete is invoked exactly once,
    // on DeviceManager's internal thread (not on the caller's thread).
    void connect(DeviceFilter filter, std::function<void(Result<void>)> onComplete = {});

    // Stops the CommandQueue, closes the transport, -> Disconnected.
    // A synchronous (blocking) call — same as CommandQueue::stop(), which
    // it relies on.
    void disconnect();

    void getProtocolVersion(std::function<void(Result<uint16_t>)> callback);
    void getLayerCount(std::function<void(Result<uint8_t>)> callback);

    // --- Keymap (Phase 6, TZ section 15/16) --------------------
    //
    // Confirmed size of one keymap buffer layer — see
    // PROTOCOL.md, "Keymap: read and write confirmed":
    // 4 layers × 240 bytes (8 × 15 big-endian keycodes of 2 bytes each).
    static constexpr uint16_t kLayerStrideBytes = protocol::kGmk104KeymapLayerBytes;

    // Reads the ENTIRE buffer of the given layer (multiple chunk requests
    // internally, transparent to the caller). Result — 240 bytes = 120 keycodes.
    void readKeymapLayer(uint8_t layer, std::function<void(Result<std::vector<uint8_t>>)> callback);

    // Writes a SINGLE keycode (2 bytes) at offset offsetWithinLayer
    // within the given layer. Writes only to the device's volatile memory
    // (id_custom_save is NOT called — see PROTOCOL.md, "What was deliberately
    // not tested"); the change will not survive a power cycle of the
    // keyboard until this is implemented separately and deliberately.
    void writeKeymapEntry(uint8_t layer, uint16_t offsetWithinLayer, uint16_t keycode,
                           std::function<void(Result<void>)> callback);

    // Writes the ENTIRE layer buffer (exactly kLayerStrideBytes bytes) in chunks —
    // used by Profiles (Phase 10) when applying a profile, so as not to
    // send 120 separate commands per layer (SET_BUFFER accepts up to
    // kMaxBufferChunk bytes at a time, see KeyboardProtocol).
    void writeKeymapLayer(uint8_t layer, std::vector<uint8_t> buffer,
                           std::function<void(Result<void>)> callback);

    // --- RGB Matrix (Phase 7, TZ section 18/19) ---------------------------
    //
    // All 4 fields are confirmed via a round-trip test on real hardware
    // (see PROTOCOL.md, "RGB Matrix: read and write confirmed").
    // The valid range of each field is NOT confirmed (the device itself rejects/
    // clamps invalid values — see the brightness=200 example
    // in PROTOCOL.md), so no artificial limits are introduced here
    // beyond the representable byte range (0-255).
    struct RgbState {
        uint8_t brightness = 0;
        uint8_t effect = 0;
        uint8_t effectSpeed = 0;
        uint8_t hue = 0;
        uint8_t saturation = 0;
    };

    void getRgbState(std::function<void(Result<RgbState>)> callback);
    void setRgbBrightness(uint8_t value, std::function<void(Result<void>)> callback);
    void setRgbEffect(uint8_t value, std::function<void(Result<void>)> callback);
    void setRgbEffectSpeed(uint8_t value, std::function<void(Result<void>)> callback);
    void setRgbColor(uint8_t hue, uint8_t saturation, std::function<void(Result<void>)> callback);

    // --- Macros (Phase 8, TZ section 17) ---------------------------------
    //
    // Confirmed (see PROTOCOL.md): id_dynamic_keymap_macro_get_count
    // (0x0C) = 16 slots; id_dynamic_keymap_macro_get_buffer (0x0E) does
    // read the buffer, currently all `0xFF` (empty). The overall buffer size
    // (id_dynamic_keymap_macro_get_buffer_size, 0x0D) has NOT been interpreted
    // unambiguously — so there is no "read the entire buffer at once" here,
    // only reading a specific range at the caller's request.
    void readMacroBufferChunk(uint16_t offset, uint8_t size,
                               std::function<void(Result<std::vector<uint8_t>>)> callback);

    // Low-level method — a raw chunk at an arbitrary offset/size, without
    // interpreting the content. By ITSELF does not produce a write that
    // actually persists on the device — the full sequence of
    // reset+begin/end markers is needed, see writeMacroBuffer() below, which
    // performs that sequence (use it for actually writing
    // macros, not this method directly).
    void writeMacroBufferChunkExperimental(uint16_t offset, std::vector<uint8_t> data,
                                            std::function<void(Result<void>)> callback);

    // Confirmed (see PROTOCOL.md, "Macros: read and
    // write confirmed"): id_dynamic_keymap_macro_get_buffer_size (0x0D) = 512 bytes —
    // ONE shared buffer for all 16 slots, separated by 0x00 terminators
    // (see core/Protocol/MacroCodec.h), not 16 independently addressable
    // regions.
    static constexpr uint16_t kMacroBufferSizeBytes =
        static_cast<uint16_t>(protocol::kMacroBufferSize);

    // Reads the ENTIRE macro buffer (kMacroBufferSizeBytes bytes) in chunks —
    // similar to readKeymapLayer(). Returns raw bytes; parsing into
    // individual macro actions is protocol::decodeMacroBuffer().
    void readMacroBuffer(std::function<void(Result<std::vector<uint8_t>>)> callback);

    // Writes the ENTIRE macro buffer (exactly kMacroBufferSizeBytes bytes).
    // The content format is confirmed by real captured traffic of a macro
    // write on this device (see PROTOCOL.md) — use
    // protocol::encodeMacroBuffer() to obtain the buffer from a list of actions
    // for the 16 slots.
    //
    // CONFIRMED by a live round-trip test (write → reconnect →
    // read back — matches): simply sending 0x0F chunks is
    // not enough, the device acknowledges the write but does not actually
    // persist the data. The EXACT sequence found in the
    // official application's captured traffic is required (see PROTOCOL.md,
    // "macro write — correct sequence FOUND"):
    //   1. id_dynamic_keymap_macro_reset (0x10)
    //   2. write byte 511 (the last byte of the buffer) = 0xFF ("begin
    //      transaction")
    //   3. write the actual content (in chunks, as before)
    //   4. write byte 511 = 0x00 ("commit")
    // This method performs the entire sequence. Like the other
    // writes in this class — device volatile memory only
    // (id_custom_save is not called), changes will not survive a power cycle
    // of the keyboard (but do survive a reconnect/USB session change,
    // which was verified).
    void writeMacroBuffer(std::vector<uint8_t> buffer, std::function<void(Result<void>)> callback);

    // --- Screen/backlight(underglow)/LED/time (SECOND HID interface,
    // usagePage=0xFF1C/usage=0x92, a separate command format — see
    // core/Protocol/ScreenProtocol.h) ------------------------------------
    //
    // CONFIRMED on real hardware (see PROTOCOL.md, "Screen/
    // backlight/time: the GMK87 (gmk87-node) protocol is CONFIRMED on this
    // GMK104"): reading the configuration (readScreenConfig) and a full
    // read-modify-write round-trip (syncTime) — both personally verified with
    // a backup/comparison on live hardware. uploadImage() uses the
    // same confirmed packet format (FRAME_DATA/READY), but this
    // specific sequence itself is so far confirmed only by
    // captured traffic from the official application on this same
    // device (gmk104.pcapng), not by a round-trip test of our own code — see
    // PROTOCOL.md, section "Status: WRITE confirmed only indirectly".
    //
    // The channel connects on a best-effort basis during connect(): its
    // absence does NOT fail the transition to Ready (the device remains
    // fully functional via interface C) — see
    // screenChannelAvailable().
    [[nodiscard]] bool screenChannelAvailable() const;

    void readScreenConfig(std::function<void(Result<protocol::ScreenConfig>)> callback);
    void writeScreenConfig(protocol::ScreenConfig config, std::function<void(Result<void>)> callback);

    // Reads the current config, replaces only the time field with the current
    // host system time, writes it back — this exact
    // sequence was personally verified on real hardware (backup →
    // write → read-back → byte-by-byte comparison confirming the remaining 47 bytes
    // were unchanged).
    void syncTime(std::function<void(Result<void>)> callback);

    // Uploads frames (already encoded as RGB565, exactly
    // protocol::kScreenFrameSize bytes per frame) into both slots as one
    // continuous stream — exactly as the official application does it
    // (see PROTOCOL.md): a single upload session overwrites the ENTIRE image
    // memory, so both slots are sent together even if only
    // one is changing (to "preserve" the other slot, its frames must be sent
    // explicitly — the protocol does not support reading the pixels of an
    // already-uploaded image back from the device; only the frame counter is
    // confirmed, not the actual data). showImage: 0=clock, 1=slot0, 2=slot1.
    // The remaining config fields (backlight/LED/winlock) are read and
    // saved as-is (read-modify-write).
    void uploadImage(std::vector<std::vector<uint8_t>> slot0Frames,
                      std::vector<std::vector<uint8_t>> slot1Frames, uint16_t frameDurationMs,
                      uint8_t showImage, std::function<void(Result<void>)> callback);

private:
    [[nodiscard]] Result<std::shared_ptr<CommandQueue>> keymapQueue(uint8_t layer) const;
    void setRgbCustomValueByte(protocol::RgbMatrixValue which, uint8_t value,
                                std::function<void(Result<void>)> callback);

    // Parts of the writeMacroBuffer() sequence — see its comment
    // above. Split into steps so each caller can decide for itself whether to
    // continue after the previous step's error.
    void sendMacroReset(std::function<void(Result<void>)> callback);
    void writeMacroBufferContentChunks(std::shared_ptr<std::vector<uint8_t>> buffer,
                                        std::function<void(Result<void>)> callback);

    void setState(DeviceState state);
    void closeDevice();
    void runConnectSequence(DeviceFilter filter, std::function<void(Result<void>)> onComplete);
    [[nodiscard]] Result<std::vector<uint8_t>> sendBlocking(CommandQueue& queue,
                                                           std::vector<uint8_t> payload,
                                                           std::chrono::milliseconds timeout,
                                                           int retryCount);

    // Filter for the second HID interface (screen/backlight/time) — see
    // PROTOCOL.md. VID/PID are the same as confirmedZuoyaGmk104Filter().
    [[nodiscard]] static DeviceFilter screenChannelFilter();

    // Attempts to connect the screen channel (best-effort — called from
    // runConnectSequence AFTER the primary channel (interface C) is already
    // ready). Absence/failure does NOT change the overall connect Result.
    void tryConnectScreenChannel(const std::vector<DeviceInfo>& discoveredDevices);

    [[nodiscard]] Result<std::vector<uint8_t>> sendScreenBlocking(std::vector<uint8_t> payload,
                                                                   std::chrono::milliseconds timeout,
                                                                   int retryCount);
    // Shared read-modify-write step: reads the current 48-byte config,
    // applies the modifier, writes it back. Used by syncTime() and
    // (after READY/FRAME_DATA) uploadImage().
    void readModifyWriteScreenConfig(std::function<void(protocol::ScreenConfig&)> modifier,
                                      std::function<void(Result<void>)> callback);

    // The screen protocol is a long sequence of blocking
    // round-trips (read config = INIT+10×PREP_READ+COMMIT+12×READ_CFG),
    // which would be unreadable to write as deeply nested async callbacks —
    // so it runs on a separate "coordinating" thread via
    // sendScreenBlocking() (the actual I/O still only goes through
    // screenCommandQueue_'s single worker thread, see CommandQueue).
    // Unlike connectThread_, there can be several of these threads
    // running in parallel — they are stored here and joined in disconnect()/
    // the destructor, to guarantee that none of them outlives
    // DeviceManager (otherwise — use-after-free on the captured `this`).
    [[nodiscard]] bool spawnScreenWorker(std::function<void()> task);

    std::shared_ptr<IDeviceDiscovery> discovery_;
    TransportFactory transportFactory_;
    std::shared_ptr<Logger> logger_;

    mutable std::mutex mutex_;
    DeviceState state_ = DeviceState::Disconnected;
    std::optional<DeviceInfo> currentDevice_;
    DeviceCapabilities capabilities_;
    StateChangedCallback stateChangedCallback_;

    std::shared_ptr<IKeyboardTransport> transport_;
    std::shared_ptr<CommandQueue> commandQueue_;

    // A second, independent transport+queue for the screen channel — opened
    // on a best-effort basis, may be nullptr even when the main channel is Ready (see
    // screenChannelAvailable()).
    std::shared_ptr<IKeyboardTransport> screenTransport_;
    std::shared_ptr<CommandQueue> screenCommandQueue_;

    std::vector<std::thread> screenThreads_;

    std::thread connectThread_;
};

} // namespace zuoya::core
