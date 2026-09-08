#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/Error/Result.h"

namespace zuoya::core::protocol {

// ---------------------------------------------------------------------------
// ScreenProtocol
//
// Encoding/decoding for the SECOND command channel's protocol — HID
// interface "B" (usagePage=0xFF1C, usage=0x92, 64-byte output reports /
// 8-byte input reports). Controls the screen (image/GIF upload), underglow
// lighting, the "big" LED indicator, and time sync — a completely SEPARATE
// packet format from the VIA-like protocol of interface C
// (KeyboardProtocol.h).
//
// CONFIRMATION (see PROTOCOL.md, "Screen/lighting/time: the GMK87 protocol
// (gmk87-node) is CONFIRMED on our GMK104"):
//   1. Real USB traffic from the official Windows app, captured by the
//      user on this same GMK104 (`gmk104.pcapng`), shows exactly this
//      packet format and exactly this set of command ids.
//   2. Our own read-only config read through this same code (after fixing
//      the bug in MacKeyboardTransport::open(), see the change history)
//      returned values matching the state visible in the captured traffic
//      on the same device.
//   3. A full round-trip WRITE (time sync: backup → write only the time
//      fields → read back → verify that ALL other 47 bytes are unchanged)
//      was performed on real hardware and confirmed the read-modify-write
//      mechanism.
//
// Image upload (FRAME_DATA/READY) is confirmed ONLY by captured traffic
// from the official app — we have not yet verified this specific write
// path ourselves on the device (see PROTOCOL.md).
// ---------------------------------------------------------------------------

inline constexpr size_t kScreenReportSize = 64;   // output report size
inline constexpr size_t kScreenResponseSize = 8;  // input report size (echo + 4 data bytes)
inline constexpr size_t kMaxScreenDataChunk = 56;  // report(64) - header(8)
inline constexpr size_t kScreenConfigSize = 48;

inline constexpr int kDisplayWidth = 240;
inline constexpr int kDisplayHeight = 135;
// Size of one RGB565 frame: 240*135*2=64800, rounded up to the 32KB
// (0x8000) boundary — this is what both the official app and gmk87-node do.
inline constexpr size_t kScreenFrameSize = 65536;

enum class ScreenCommandId : uint8_t {
    Init = 0x01,
    Commit = 0x02,
    PrepRead = 0x03,
    ReadConfig = 0x05,
    WriteConfig = 0x06,
    FrameData = 0x21,
    Ready = 0x23,
};

// --- Report encoding -------------------------------------------------------
//
// Common header for ALL commands on this channel:
//   byte[0]   = 0x04 (report id)
//   byte[1-2] = 16-bit checksum (LSB,MSB) = sum(byte[3..63]) mod 0x10000
//   byte[3]   = command id
//   byte[4]   = data length (0-56)
//   byte[5-7] = 24-bit position (LSB,mid,MSB)
//   byte[8..] = data
//
// data.size() must not exceed kMaxScreenDataChunk.
[[nodiscard]] Result<std::vector<uint8_t>> encodeScreenCommand(ScreenCommandId cmd,
                                                                 const std::vector<uint8_t>& data,
                                                                 uint32_t pos = 0);

// --- Response decoding -------------------------------------------------------
//
// raw — the raw input report (in practice exactly kScreenResponseSize=8
// bytes). Checks: raw is long enough, byte[3] matches the expected command.
// Returns 4 data bytes (byte[4..7]) — unlike interface C, NO "error
// envelope" mechanism has been found here for unsupported commands (the
// entire set of command ids in this file is confirmed as implemented).
[[nodiscard]] Result<std::array<uint8_t, 4>> decodeScreenResponse(ScreenCommandId expectedCmd,
                                                                    const std::vector<uint8_t>& raw);

// --- BCD (time) --------------------------------------------------------------

[[nodiscard]] constexpr uint8_t toBcd(int value) {
    return static_cast<uint8_t>(((value / 10) << 4) | (value % 10));
}

[[nodiscard]] constexpr int fromBcd(uint8_t value) {
    return ((value >> 4) * 10) + (value & 0x0F);
}

// --- RGB565 ------------------------------------------------------------

// Big-endian per pixel (most significant byte first) — confirmed by the
// format used by gmk87-node/reference.py and visible in the captured
// traffic from the official app.
[[nodiscard]] constexpr uint16_t toRgb565(uint8_t r, uint8_t g, uint8_t b) {
    const uint16_t r5 = static_cast<uint16_t>((r >> 3) & 0x1F);
    const uint16_t g6 = static_cast<uint16_t>((g >> 2) & 0x3F);
    const uint16_t b5 = static_cast<uint16_t>((b >> 3) & 0x1F);
    return static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
}

// --- Screen configuration (48 bytes) --------------------------------------

// Holds the "raw" 48-byte buffer and provides access ONLY to fields whose
// value and meaning are confirmed (see PROTOCOL.md, index table). Bytes
// outside the confirmed fields are preserved as-is across a round-trip
// (read → change one field → write) — the same way the official app does
// it (see captured traffic: the 4 CONFIG writes in gmk104.pcapng differ
// ONLY in the fields that were actually changed).
class ScreenConfig {
public:
    struct Time {
        int second = 0;
        int minute = 0;
        int hour = 0;
        int dayOfWeek = 0; // 1=Monday..7=Sunday (see reference.py isoweekday())
        int date = 0;
        int month = 0;
        int year = 0; // full year, e.g. 2026
    };

    [[nodiscard]] static Result<ScreenConfig> fromBytes(std::vector<uint8_t> bytes);
    [[nodiscard]] const std::vector<uint8_t>& toBytes() const { return raw_; }

    [[nodiscard]] uint8_t underglowEffect() const { return raw_[1]; }
    void setUnderglowEffect(uint8_t v) { raw_[1] = v; }
    [[nodiscard]] uint8_t underglowBrightness() const { return raw_[2]; }
    void setUnderglowBrightness(uint8_t v) { raw_[2] = v; }
    [[nodiscard]] uint8_t underglowSpeed() const { return raw_[3]; }
    void setUnderglowSpeed(uint8_t v) { raw_[3] = v; }
    [[nodiscard]] uint8_t underglowOrientation() const { return raw_[4]; }
    void setUnderglowOrientation(uint8_t v) { raw_[4] = v; }
    [[nodiscard]] bool underglowRainbow() const { return raw_[5] != 0; }
    void setUnderglowRainbow(bool v) { raw_[5] = v ? 1 : 0; }
    [[nodiscard]] uint8_t underglowHueRed() const { return raw_[6]; }
    [[nodiscard]] uint8_t underglowHueGreen() const { return raw_[7]; }
    [[nodiscard]] uint8_t underglowHueBlue() const { return raw_[8]; }
    void setUnderglowHue(uint8_t r, uint8_t g, uint8_t b) {
        raw_[6] = r;
        raw_[7] = g;
        raw_[8] = b;
    }

    [[nodiscard]] bool winlock() const { return raw_[21] != 0; }
    void setWinlock(bool v) { raw_[21] = v ? 1 : 0; }

    [[nodiscard]] uint8_t ledMode() const { return raw_[28]; }
    void setLedMode(uint8_t v) { raw_[28] = v; }
    [[nodiscard]] uint8_t ledSaturation() const { return raw_[29]; }
    void setLedSaturation(uint8_t v) { raw_[29] = v; }
    [[nodiscard]] bool ledRainbow() const { return raw_[31] != 0; }
    void setLedRainbow(bool v) { raw_[31] = v ? 1 : 0; }
    [[nodiscard]] uint8_t ledColor() const { return raw_[32]; }
    void setLedColor(uint8_t v) { raw_[32] = v; }

    // 0 = show the clock, 1 = slot 1, 2 = slot 2.
    [[nodiscard]] uint8_t showImage() const { return raw_[33]; }
    void setShowImage(uint8_t v) { raw_[33] = v; }
    [[nodiscard]] uint8_t image1Frames() const { return raw_[34]; }
    void setImage1Frames(uint8_t v) { raw_[34] = v; }
    [[nodiscard]] uint8_t image2Frames() const { return raw_[46]; }
    void setImage2Frames(uint8_t v) { raw_[46] = v; }

    [[nodiscard]] Time time() const;
    void setTime(const Time& t);

    [[nodiscard]] uint16_t frameDurationMs() const {
        return static_cast<uint16_t>(raw_[43] | (raw_[44] << 8));
    }
    void setFrameDurationMs(uint16_t ms) {
        raw_[43] = static_cast<uint8_t>(ms & 0xFF);
        raw_[44] = static_cast<uint8_t>((ms >> 8) & 0xFF);
    }

private:
    explicit ScreenConfig(std::vector<uint8_t> bytes) : raw_(std::move(bytes)) {}
    std::vector<uint8_t> raw_;
};

} // namespace zuoya::core::protocol
