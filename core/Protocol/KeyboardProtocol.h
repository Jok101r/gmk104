#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "core/Error/Result.h"

namespace zuoya::core::protocol {

// ---------------------------------------------------------------------------
// KeyboardProtocol
//
// Encoding/decoding of Zuoya GMK104 HID output/input reports on the
// confirmed command interface (usagePage=0xFF60, usage=0x61 — "interface C"
// in PROTOCOL.md terms; interfaces B/D duplicate the same command
// processor, but C behaves the most cleanly).
//
// STRICT CONSTRAINT (spec, section 48, items 1,3): only commands that have
// direct experimental confirmation in PROTOCOL.md (a round-trip test on
// real hardware, or a deterministically reproduced read) are encoded here.
// In particular, the following are NOT implemented:
//   - id_get_keyboard_value (0x02)   — responds, but the semantics are not known;
//   - id_dynamic_keymap_get/set_keycode (0x04/0x05) via layer/row/col —
//     this firmware does not support them (see PROTOCOL.md);
//   - id_custom_save/bootloader_jump (0x09/0x0B) — potentially
//     irreversible operations, deliberately not tested and must not
//     be invoked without explicit, separate confirmation from the user
//     at a higher level (not here).
//   - id_eeprom_reset (0x0A) — TESTED (with a full backup/restore of the
//     layout+RGB before and after, see PROTOCOL.md, "id_eeprom_reset —
//     tested"): the firmware responds with the same error envelope as
//     for any unrecognized command, and produces no observable effect
//     whatsoever. I.e. this is NOT an "unconfirmed but potentially
//     working" command — it is confirmed to not work on this firmware.
//     Therefore there is not, and will not be, an encodeEepromReset() here:
//     there is nothing to encode — the command does not work.
// ---------------------------------------------------------------------------

inline constexpr size_t kReportSize = 32;

// Confirmed command ids (see PROTOCOL.md, "Command table format").
enum class CommandId : uint8_t {
    GetProtocolVersion = 0x01,
    CustomSetValue = 0x07,
    CustomGetValue = 0x08,
    MacroGetCount = 0x0C,
    MacroGetBufferSize = 0x0D,
    MacroGetBuffer = 0x0E,
    // MacroSetBuffer (0x0F): the byte frame (cmd+offset+size+data) is
    // recognized by the firmware as "understood" across the full 0x00-0xFF
    // sweep (see PROTOCOL.md). The CONTENT format (what the data bytes
    // actually mean — the standard QMK/VIA `send_string` escape format) is
    // confirmed by real captured macro-write traffic on this device and
    // cross-checked against the QMK source (see PROTOCOL.md, "Macros:
    // read and write confirmed", and core/Protocol/MacroCodec.h) — but this
    // is NOT a round-trip test of our own code on real hardware, only
    // third-party traffic + documentation.
    MacroSetBuffer = 0x0F,
    // id_dynamic_keymap_macro_reset — CONFIRMED by a live test as a
    // necessary part of the sequence for a real, reconnect-surviving
    // macro write (see encodeMacroReset() and PROTOCOL.md, "macro write —
    // correct sequence FOUND").
    MacroReset = 0x10,
    GetLayerCount = 0x11,
    DynamicKeymapGetBuffer = 0x12,
    DynamicKeymapSetBuffer = 0x13,
};

// Confirmed (by analogy with VIA id_qmk_rgb_matrix_channel) channel for
// CustomGetValue/CustomSetValue. Channels 0x00-0x02 (custom/backlight/
// rgblight) respond with zeros on this device — not implemented
// (see PROTOCOL.md, "RGB Matrix: coverage completeness").
inline constexpr uint8_t kRgbMatrixChannel = 0x03;

enum class RgbMatrixValue : uint8_t {
    Brightness = 0x01,
    Effect = 0x02,
    EffectSpeed = 0x03,
    Color = 0x04, // 2 bytes: Hue, Saturation
};

// Maximum payload bytes for buffer commands (0x0E/0x12/0x13):
// report(32) - header(cmd + offset_hi + offset_lo + size = 4 bytes).
inline constexpr size_t kMaxBufferChunk = kReportSize - 4;

// GMK104 wired VIA matrix: 8 rows × 15 columns, two bytes per keycode.
inline constexpr uint16_t kGmk104KeymapLayerBytes = 8 * 15 * 2;

// Maximum value bytes for CustomSetValue: report(32) - header
// (cmd + channel + value_id = 3 bytes).
inline constexpr size_t kMaxCustomValueSize = kReportSize - 3;

// --- Encode ------------------------------------------------------------
//
// All encode*() functions return a report of exactly kReportSize bytes
// (padded with zeros), ready to be passed to IKeyboardTransport::write().

[[nodiscard]] std::vector<uint8_t> encodeGetProtocolVersion();
[[nodiscard]] std::vector<uint8_t> encodeGetLayerCount();
[[nodiscard]] std::vector<uint8_t> encodeMacroGetCount();
[[nodiscard]] std::vector<uint8_t> encodeMacroGetBufferSize();
[[nodiscard]] std::vector<uint8_t> encodeMacroReset();

[[nodiscard]] std::vector<uint8_t> encodeCustomGetValue(uint8_t channel, uint8_t valueId);

// value.size() must not exceed kMaxCustomValueSize — otherwise Error{
// ErrorCode::MalformedPacket }. This guards against overflowing the report
// buffer (spec, section 39), not a protocol-level device limitation as such.
[[nodiscard]] Result<std::vector<uint8_t>> encodeCustomSetValue(
    uint8_t channel, uint8_t valueId, const std::vector<uint8_t>& value);

// size must not exceed kMaxBufferChunk.
[[nodiscard]] Result<std::vector<uint8_t>> encodeMacroGetBuffer(uint16_t offset, uint8_t size);
[[nodiscard]] Result<std::vector<uint8_t>> encodeDynamicKeymapGetBuffer(uint16_t offset, uint8_t size);

// NOT round-trip confirmed on real hardware (see CommandId::
// MacroSetBuffer above) — data.size() must not exceed kMaxBufferChunk.
[[nodiscard]] Result<std::vector<uint8_t>> encodeMacroSetBuffer(uint16_t offset,
                                                                 const std::vector<uint8_t>& data);

// data.size() must not exceed kMaxBufferChunk.
[[nodiscard]] Result<std::vector<uint8_t>> encodeDynamicKeymapSetBuffer(
    uint16_t offset, const std::vector<uint8_t>& data);

// --- Decode --------------------------------------------------------------

// Result of parsing a single device response.
//
// isErrorEnvelope==true means the device returned the confirmed
// (PROTOCOL.md, "Fallback response") "command not recognized" pattern:
// byte[0] replaced with 0x01, byte[2] with 0x09, the rest echoing the
// request. This is NOT a transport error — the device responded correctly,
// it simply reported that it does not support this command id (or, for
// recognized ids, this set of arguments).
struct DecodedResponse {
    bool isErrorEnvelope = false;
    // Everything after the first byte of the response (echo/command id marker).
    std::vector<uint8_t> payload;
};

// sentCommandByte is needed to distinguish a genuine GetProtocolVersion
// response (0x01, the only command whose echo byte coincides with the
// error envelope marker) from the error envelope itself — see PROTOCOL.md
// for the rationale behind this rule.
[[nodiscard]] Result<DecodedResponse> decode(uint8_t sentCommandByte,
                                              const std::vector<uint8_t>& raw);

// Typed helpers on top of decode() for specific confirmed commands. Each
// returns ErrorCode::UnsupportedCommand if the device responded with the
// error envelope, and ErrorCode::InvalidResponse on an echo mismatch
// (channel/valueId/offset/size), which indicates data corruption.

[[nodiscard]] Result<uint8_t> decodeLayerCount(const std::vector<uint8_t>& raw);
[[nodiscard]] Result<uint8_t> decodeMacroCount(const std::vector<uint8_t>& raw);

// Returns the single value byte (Brightness/Effect/EffectSpeed).
[[nodiscard]] Result<uint8_t> decodeCustomGetValueByte(uint8_t channel, uint8_t valueId,
                                                        const std::vector<uint8_t>& raw);

// Returns (Hue, Saturation) for RgbMatrixValue::Color.
[[nodiscard]] Result<std::pair<uint8_t, uint8_t>> decodeCustomGetValueColor(
    uint8_t channel, const std::vector<uint8_t>& raw);

// Common parsing of buffer-command responses (MacroGetBuffer/DynamicKeymapGetBuffer/
// DynamicKeymapSetBuffer) — checks the offset/size echo, returns the data.
[[nodiscard]] Result<std::vector<uint8_t>> decodeBufferResponse(
    CommandId expectedCommand, uint16_t expectedOffset, uint8_t expectedSize,
    const std::vector<uint8_t>& raw);

} // namespace zuoya::core::protocol
