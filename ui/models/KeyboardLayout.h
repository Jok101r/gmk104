#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// KeyDefinition (spec, section 14)
//
// IMPORTANT: layerBufferOffset is NOT a matrix row/col (this firmware does not
// support layer/row/col addressing, see PROTOCOL.md, "0x04, 0x05 —
// NOT implemented by this firmware"). It's a byte offset within the
// confirmed layout buffer (`id_dynamic_keymap_get/set_buffer`,
// 240 bytes per layer, 2 bytes per key, big-endian keycode) — the exact
// value that can actually be used for reading/writing via
// core/Protocol/KeyboardProtocol right now.
//
// visualRow/visualColumn/x/y/width/height — ONLY geometry for rendering
// in the UI, unrelated to the device's electrical matrix.
//
// For keys whose buffer offset has not yet been unambiguously confirmed
// experimentally (several quantum-keycode positions in the bottom-right cluster —
// see PROTOCOL.md, "0x7820/0x7F09/0x5221 etc."), layerBufferOffset ==
// std::nullopt: the key is shown in the UI (for layout completeness), but is
// programmatically unavailable for reading/writing until the offset is
// confirmed (spec, section 48 — don't make up what hasn't been verified).
// ---------------------------------------------------------------------------
struct KeyDefinition {
    std::string id;   // stable identifier, e.g. "F1", "KP_7", "M1"
    std::string label; // label displayed on the key

    float x = 0.0F; // in relative units (1.0 = width of a regular letter key)
    float y = 0.0F;
    float width = 1.0F;
    float height = 1.0F;

    int visualRow = 0;
    int visualColumn = 0;

    std::optional<uint16_t> layerBufferOffset; // byte offset in the layer buffer (see above)
};

// Confirmed Zuoya GMK104 layout: full-size ANSI (104 keys)
// + 2 macro keys in place of F3/F4 + a rotary knob in the top-right corner
// (see PROTOCOL.md, "Screen and knob"). Source of the offset data —
// PROTOCOL.md, section "Key layout" (actual read of Layer 0).
[[nodiscard]] const std::vector<KeyDefinition>& confirmedZuoyaGmk104Layout();

} // namespace zuoya::ui
