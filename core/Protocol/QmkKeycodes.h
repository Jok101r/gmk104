#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace zuoya::core::protocol {

// ---------------------------------------------------------------------------
// QmkKeycodes
//
// Catalog of keycodes WHOSE VALUE is confirmed experimentally — every code
// listed here has actually been observed in the Zuoya GMK104's layout
// buffer and unambiguously corresponds to a physical key of the standard
// layout (see PROTOCOL.md, "Key layout"). Standard QMK/HID usage numbering
// matches across most firmwares, so codes like KC_A=0x04 are not a guess —
// this is the same code space actually read from the device.
//
// Most codes in the 0x77xx/0x78xx/0x7Fxx ranges (quantum keycodes) are
// still NOT included — their semantics for THIS firmware have not been
// uncovered (see PROTOCOL.md), so they must not be offered to the user for
// assignment (spec, section 48, item 13). Existing such assignments are
// still read and displayed as "unrecognized code 0xNNNN", without data
// loss.
//
// EXCEPTION — the subrange 0x7820-0x782A (underglow/perimeter RGB
// lighting, separate from per-key RGB Matrix): decoded separately, see
// rgbControlKeycodeCatalog() below and its own comment — this is
// deliberately NOT part of the main "confirmed" catalog (different
// evidence level), but a separate function.
// ---------------------------------------------------------------------------

enum class KeyCategory {
    Standard,   // letters/digits/punctuation/Enter/Tab/Backspace etc.
    Modifier,   // Ctrl/Shift/Alt/GUI
    Media,      // volume/tracks/calculator etc.
    System,     // PrintScreen/ScrollLock/Pause/Insert/Nav-cluster
    Numpad,
    RgbControl, // see rgbControlKeycodeCatalog()
    Macro,      // see macroKeycodeCatalog()
    Unknown,    // code exists but is not in any confirmed catalog
};

struct KeycodeInfo {
    uint16_t code = 0;
    std::string name;  // stable identifier, e.g. "KC_A"
    std::string label; // short UI caption, e.g. "A"
    KeyCategory category = KeyCategory::Unknown;
};

// The full confirmed catalog (for building the selection palette in the UI).
[[nodiscard]] const std::vector<KeycodeInfo>& confirmedKeycodeCatalog();

// ---------------------------------------------------------------------------
// Underglow/perimeter RGB lighting (hardware "hotkey" quantum keycodes,
// range 0x7820-0x782A) — added on user request ("how does the ambient
// backlight get turned on"). Decoded from TWO independent sources:
//
//  1. A real layout dump from this device (`0x12`, see PROTOCOL.md,
//     "Key layout"): bytes `0x7820` and `0x7821` were physically found at
//     the positions that `zuoya_gmk104.layout.json` (a real export of the
//     user's layout) names `RGB_TOG`/`RGB_MOD`; `0x7829`/`0x782A` similarly
//     matched `RGB_SPI`/`RGB_SPD`.
//  2. The official QMK source for versions 0.19.0/0.20.0 (github.com/qmk/
//     qmk_firmware, quantum/keycodes.h) — the same 0x7820-0x782A numbering
//     for the same names `RGB_TOG/RGB_MOD.../RGB_SPD`, WITHOUT a single
//     mismatch across any of the four independently cross-checked values.
//
// RGB_HUI/RGB_HUD/RGB_SAI/RGB_SAD/RGB_VAI/RGB_VAD (0x7823-0x7828) —
// values from source (2) above ONLY: the same table, from the same file,
// that gave 4 out of 4 exact matches against the real device, but these
// six bytes themselves have not been individually cross-checked against a
// raw device dump. This is noticeably stronger than "guessed by position"
// (see the rest of the quantum-code catalog, which is deliberately not
// included above), but it is NOT this project's round-trip write test on
// real hardware — see PROTOCOL.md.
//
// Each code is a command that the firmware itself executes LOCALLY when
// the corresponding key is pressed (a hardware hotkey), independent of the
// HID command channel — not to be confused with interface B (ScreenConfig::
// underglow*) or RGB Matrix (core::DeviceManager::RgbState) — this is a
// THIRD, independent lighting-control mechanism.
[[nodiscard]] const std::vector<KeycodeInfo>& rgbControlKeycodeCatalog();

// ---------------------------------------------------------------------------
// Macros — "play macro slot N" when a key is pressed, range 0x7702-0x7711
// (16 codes, N=0..15).
//
// IMPORTANT: the base is NOT 0x7700 but 0x7702 — this differs from the
// original assumption (the standard QMK formula QK_MACRO0(=0x7700) + N),
// which was based only on the MATCH between the keycodes read from the
// device for keys M1/M2 (0x7702/0x7703) and this formula at N=2/3, not on
// verifying actual PLAYBACK. It was later confirmed by a live playback
// test on real hardware (a key bound to 0x7702 actually plays slot 0, not
// slot 2; verified on 4 different codes — 0x7702→slot0, 0x7704→slot2,
// 0x7705→slot3, 0x7706→slot4 — with no exceptions). The reason for the
// offset of 2 in the firmware has not been established (possibly codes
// 0x7700/0x7701 are used for something else) — the offset itself is
// considered definitively confirmed. See PROTOCOL.md, the section on
// fixing the macro code base.
//
// The upper bound of 15 is because id_dynamic_keymap_macro_get_count
// actually returned 16 (see PROTOCOL.md, "Macros: read and write
// confirmed"), i.e. valid slot indices 0-15. The labels "Macro 1".."Macro
// 16" match the slot numbering in the "Macros" section (MacrosViewModel),
// where the slot at index N is displayed as "Macro N+1".
[[nodiscard]] const std::vector<KeycodeInfo>& macroKeycodeCatalog();

// Lookup by numeric code — used when displaying a key's CURRENT assignment
// (may not be found if an unconfirmed/quantum code is currently assigned —
// this is normal and expected). Searches all three catalogs —
// confirmedKeycodeCatalog(), rgbControlKeycodeCatalog(), and
// macroKeycodeCatalog().
[[nodiscard]] std::optional<KeycodeInfo> findKeycode(uint16_t code);

} // namespace zuoya::core::protocol
