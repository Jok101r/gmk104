#pragma once

#include <array>

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

#include "core/Protocol/KeyboardProtocol.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// Profile (Phase 10, spec section 27; extended in Phase 13 — per the
// user's request to "save absolutely everything"; macros were added later, once
// the macro buffer format was confirmed — see MacroCodec.h)
//
// The format matches the spec's example: {version, device.model, keymap,
// lighting, keyboardSettings, macros, screen}. `macros` stores the ENTIRE
// macro buffer (512 bytes, all 16 slots — a shared buffer, see
// core::protocol::MacroCodec) — both as raw base64 (for exact write-back
// to the device) and as a human-readable breakdown by slot/action
// (for visual verification on export). `keymap` additionally contains
// `bindings` — a human-readable "key -> code" list per layer
// (the 4×240 bytes themselves are also stored as base64; `bindings` is only
// for human reading, not used on import).
// `screen` (image/GIF) is NOT stored in the profile — frame files can
// be large, and image uploading already has its own, separate
// workflow (Load Image/GIF on the Screen page); only SETTINGS are
// saved here, not the pixels themselves.
//
// `lighting` — RGB Matrix per-key lighting (interface C, LightingPage).
// `keyboardSettings` — win-lock + underglow + indicator LED (second
// channel, interface B, KeyboardPage) — both confirmed on real
// hardware (see PROTOCOL.md); these are TWO independent lighting zones, not
// duplication.
// ---------------------------------------------------------------------------
struct ProfileLighting {
    uint8_t brightness = 0;
    uint8_t effect = 0;
    uint8_t effectSpeed = 0;
    uint8_t hue = 0;
    uint8_t saturation = 0;
};

struct ProfileKeyboardSettings {
    bool winlock = false;

    uint8_t underglowEffect = 0;
    uint8_t underglowBrightness = 0;
    uint8_t underglowSpeed = 0;
    uint8_t underglowOrientation = 0;
    bool underglowRainbow = false;
    uint8_t underglowHueRed = 0;
    uint8_t underglowHueGreen = 0;
    uint8_t underglowHueBlue = 0;

    uint8_t ledMode = 0;
    uint8_t ledSaturation = 0;
    bool ledRainbow = false;
    uint8_t ledColor = 0;
};

struct Profile {
    QString name;
    static constexpr int kLayerCount = 4;      // confirmed, PROTOCOL.md
    static constexpr int kLayerStrideBytes = core::protocol::kGmk104KeymapLayerBytes;

    std::array<QByteArray, kLayerCount> keymapLayers; // each exactly kLayerStrideBytes bytes
    ProfileLighting lighting;
    bool hasLighting = false;

    ProfileKeyboardSettings keyboardSettings;
    bool hasKeyboardSettings = false;

    // 512 bytes, the entire macro buffer (all 16 slots, a shared buffer with
    // 0x00 terminators between slots — see core::protocol::MacroCodec).
    static constexpr int kMacroBufferSizeBytes = 512;
    QByteArray macroBuffer; // empty if hasMacros == false
    bool hasMacros = false;

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static Profile fromJson(const QJsonObject& obj, bool& ok);
};

} // namespace zuoya::ui
