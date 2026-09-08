#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Error/Result.h"

namespace zuoya::core::protocol {

// ---------------------------------------------------------------------------
// MacroCodec
//
// Encoding/decoding of the macro buffer content (commands 0x0E/0x0F,
// `id_dynamic_keymap_macro_get/set_buffer`, KeyboardProtocol.h). The format
// is NOT a device-specific invention, but the standard QMK/VIA `send_string`
// escape format, cross-checked against the `quantum/send_string/
// send_string_keycodes.h` source in `qmk/qmk_firmware` and confirmed by
// real captured macro-write traffic on this device (`macros.pcapng`,
// see PROTOCOL.md, "Macros: read and write confirmed"):
//
//   byte 0x01 — prefix "special code follows", next byte — subtype:
//     1 = TAP  (next byte — keycode)
//     2 = DOWN (next byte — keycode)
//     3 = UP   (next byte — keycode)
//     4 = DELAY (followed by ASCII digits of the delay in ms, terminated by byte '|')
//   any byte outside this sequence — a regular printable ASCII
//   character (actually observed in captured traffic: 's','a','d' as
//   raw bytes 0x73/0x61/0x64).
//
// A single macro is terminated by byte 0x00 (a separator terminator between
// macros within the shared buffer — see encodeMacroBuffer/decodeMacroBuffer).
// ---------------------------------------------------------------------------

enum class MacroActionType : uint8_t { Tap, Down, Up, Delay, Text };

struct MacroAction {
    MacroActionType type = MacroActionType::Tap;
    uint8_t keycode = 0;    // Tap/Down/Up
    uint32_t delayMs = 0;   // Delay
    std::string text;       // Text — printable ASCII only (0x20-0x7E)

    [[nodiscard]] static MacroAction makeTap(uint8_t code) {
        MacroAction a;
        a.type = MacroActionType::Tap;
        a.keycode = code;
        return a;
    }
    [[nodiscard]] static MacroAction makeDown(uint8_t code) {
        MacroAction a;
        a.type = MacroActionType::Down;
        a.keycode = code;
        return a;
    }
    [[nodiscard]] static MacroAction makeUp(uint8_t code) {
        MacroAction a;
        a.type = MacroActionType::Up;
        a.keycode = code;
        return a;
    }
    [[nodiscard]] static MacroAction makeDelay(uint32_t ms) {
        MacroAction a;
        a.type = MacroActionType::Delay;
        a.delayMs = ms;
        return a;
    }
    [[nodiscard]] static MacroAction makeText(std::string s) {
        MacroAction a;
        a.type = MacroActionType::Text;
        a.text = std::move(s);
        return a;
    }
};

// Confirmed on the device (see PROTOCOL.md): id_dynamic_keymap_macro_
// get_count (0x0C) = 16, id_dynamic_keymap_macro_get_buffer_size (0x0D) =
// 512 bytes (the whole buffer is shared across all 16 slots, separated by
// 0x00 terminators — NOT separately addressable regions).
inline constexpr int kMacroSlotCount = 16;
inline constexpr size_t kMacroBufferSize = 512;

// Encodes the actions of a SINGLE macro (without the trailing 0x00 — the
// terminator is added at the whole-buffer level, see encodeMacroBuffer,
// since it is a separator BETWEEN macros, not part of a single macro).
//
// Errors:
//  - keycode == 0x00 or 0x01 for Tap/Down/Up — 0x01 coincides with the
//    special-code prefix byte and would break stream parsing on the
//    device; 0x00 is the reserved QMK code KC_NO, meaningless as an
//    actual keypress.
//  - text contains a byte outside the printable range 0x20-0x7E.
[[nodiscard]] Result<std::vector<uint8_t>> encodeMacroActions(const std::vector<MacroAction>& actions);

// Parses the bytes of a SINGLE macro (without the trailing 0x00). Stops
// at the first incomplete/unrecognized escape sequence (does not attempt
// to guess the meaning of bytes outside the confirmed format — spec,
// section 48).
[[nodiscard]] std::vector<MacroAction> decodeMacroActions(const std::vector<uint8_t>& bytes);

// Assembles kMacroSlotCount macros into a single buffer of exactly
// kMacroBufferSize bytes: each macro -> encodeMacroActions() + a 0x00
// terminator byte; the rest of the buffer is filled with 0x00 (NOT 0xFF)
// so that slots after the last filled one remain valid "empty" macros
// (an empty string, immediately followed by a terminator) rather than
// uninitialized garbage as far as the firmware is concerned.
//
// Error ErrorCode::MalformedPacket if the total size (all actions +
// terminators) exceeds kMacroBufferSize — the buffer is too small, the
// caller must shorten the macro content.
[[nodiscard]] Result<std::array<uint8_t, kMacroBufferSize>> encodeMacroBuffer(
    const std::array<std::vector<MacroAction>, kMacroSlotCount>& slots);

// Parses a buffer of exactly kMacroBufferSize bytes back into kMacroSlotCount
// lists of actions — using the same algorithm the firmware uses during
// playback (see the class comment above): macro N is the bytes between the
// Nth and (N+1)th 0x00 terminator byte, counting from the start of the
// buffer. If the buffer does not contain enough terminators for all
// kMacroSlotCount slots (e.g. the buffer was just erased and is all 0xFF),
// the remaining slots are returned empty — rather than garbage guessed
// from unterminated bytes.
[[nodiscard]] std::array<std::vector<MacroAction>, kMacroSlotCount> decodeMacroBuffer(
    const std::array<uint8_t, kMacroBufferSize>& buffer);

} // namespace zuoya::core::protocol
