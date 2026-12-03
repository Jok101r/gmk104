#include "ui/models/Profile.h"

#include <algorithm>
#include <array>

#include <QJsonArray>

#include "core/Protocol/MacroCodec.h"
#include "core/Protocol/QmkKeycodes.h"
#include "ui/models/KeyboardLayout.h"

namespace zuoya::ui {

namespace {

constexpr int kLegacyLayerStrideBytes = 252;

QString describeMacroAction(const core::protocol::MacroAction& action) {
    using core::protocol::MacroActionType;
    auto keyLabel = [](uint8_t code) {
        if (auto info = core::protocol::findKeycode(code)) {
            return QString::fromStdString(info->label);
        }
        return QStringLiteral("0x%1").arg(code, 2, 16, QChar('0'));
    };
    switch (action.type) {
        case MacroActionType::Tap: return QStringLiteral("Tap %1").arg(keyLabel(action.keycode));
        case MacroActionType::Down: return QStringLiteral("Down %1").arg(keyLabel(action.keycode));
        case MacroActionType::Up: return QStringLiteral("Up %1").arg(keyLabel(action.keycode));
        case MacroActionType::Delay: return QStringLiteral("Delay %1ms").arg(action.delayMs);
        case MacroActionType::Text:
            return QStringLiteral("Text \"%1\"").arg(QString::fromStdString(action.text));
    }
    return QStringLiteral("?");
}

} // namespace

QJsonObject Profile::toJson() const {
    QJsonObject root;
    // version 3 adds macros (the whole buffer, Phase 13+) — fromJson
    // still accepts version 1/2 (profiles without macros), so
    // old exported files continue to import correctly.
    root["version"] = 3;

    QJsonObject device;
    device["model"] = QStringLiteral("Zuoya GMK104");
    root["device"] = device;

    QJsonObject keymap;
    QJsonArray layers;
    for (const auto& layer : keymapLayers) {
        layers.push_back(QString::fromLatin1(layer.toBase64()));
    }
    keymap["layers"] = layers;
    keymap["layerStrideBytes"] = kLayerStrideBytes;

    // Human-readable "key -> code" list per layer — only for
    // visual verification on export (per user request: "I don't see
    // the current binding state"), not used on import — the source of
    // truth remains the raw base64 layers[] above.
    QJsonArray bindingsPerLayer;
    for (const auto& layerData : keymapLayers) {
        QJsonArray bindings;
        for (const auto& keyDef : confirmedZuoyaGmk104Layout()) {
            if (!keyDef.layerBufferOffset.has_value()) continue;
            const uint16_t offset = *keyDef.layerBufferOffset;
            if (static_cast<int>(offset) + 1 >= layerData.size()) continue;
            const uint16_t code = static_cast<uint16_t>(
                (static_cast<uint8_t>(layerData[offset]) << 8) |
                static_cast<uint8_t>(layerData[offset + 1]));
            QJsonObject entry;
            entry["key"] = QString::fromStdString(keyDef.id);
            entry["code"] = code;
            entry["codeName"] = core::protocol::findKeycode(code)
                ? QString::fromStdString(core::protocol::findKeycode(code)->name)
                : QStringLiteral("unknown 0x%1").arg(code, 4, 16, QChar('0'));
            bindings.push_back(entry);
        }
        bindingsPerLayer.push_back(bindings);
    }
    keymap["bindings"] = bindingsPerLayer;

    root["keymap"] = keymap;

    QJsonObject lightingJson;
    lightingJson["present"] = hasLighting;
    if (hasLighting) {
        lightingJson["brightness"] = lighting.brightness;
        lightingJson["effect"] = lighting.effect;
        lightingJson["effectSpeed"] = lighting.effectSpeed;
        lightingJson["hue"] = lighting.hue;
        lightingJson["saturation"] = lighting.saturation;
    }
    root["lighting"] = lightingJson;

    QJsonObject keyboardSettingsJson;
    keyboardSettingsJson["present"] = hasKeyboardSettings;
    if (hasKeyboardSettings) {
        keyboardSettingsJson["winlock"] = keyboardSettings.winlock;

        QJsonObject underglow;
        underglow["effect"] = keyboardSettings.underglowEffect;
        underglow["brightness"] = keyboardSettings.underglowBrightness;
        underglow["speed"] = keyboardSettings.underglowSpeed;
        underglow["orientation"] = keyboardSettings.underglowOrientation;
        underglow["rainbow"] = keyboardSettings.underglowRainbow;
        QJsonObject hue;
        hue["red"] = keyboardSettings.underglowHueRed;
        hue["green"] = keyboardSettings.underglowHueGreen;
        hue["blue"] = keyboardSettings.underglowHueBlue;
        underglow["hue"] = hue;
        keyboardSettingsJson["underglow"] = underglow;

        QJsonObject led;
        led["mode"] = keyboardSettings.ledMode;
        led["saturation"] = keyboardSettings.ledSaturation;
        led["rainbow"] = keyboardSettings.ledRainbow;
        led["color"] = keyboardSettings.ledColor;
        keyboardSettingsJson["led"] = led;
    }
    root["keyboardSettings"] = keyboardSettingsJson;

    QJsonObject macrosJson;
    macrosJson["present"] = hasMacros;
    if (hasMacros && macroBuffer.size() == kMacroBufferSizeBytes) {
        macrosJson["buffer"] = QString::fromLatin1(macroBuffer.toBase64());
        macrosJson["bufferSizeBytes"] = kMacroBufferSizeBytes;

        // Human-readable breakdown by slot — only for visual
        // verification (per user request: "I don't see the exported
        // macros"); not used on import — the source of truth
        // remains the raw base64 buffer above.
        std::array<uint8_t, core::protocol::kMacroBufferSize> raw{};
        std::copy(macroBuffer.begin(), macroBuffer.end(), raw.begin());
        // "slots" is a reserved Qt macro (signals/slots/emit), so
        // the variable is named macroSlots, not slots.
        const auto macroSlots = core::protocol::decodeMacroBuffer(raw);

        QJsonArray slotsJson;
        for (const auto& actions : macroSlots) {
            QJsonArray actionsJson;
            for (const auto& action : actions) {
                actionsJson.push_back(describeMacroAction(action));
            }
            slotsJson.push_back(actionsJson);
        }
        macrosJson["slots"] = slotsJson;
    }
    root["macros"] = macrosJson;
    // The screen (image/GIF) is deliberately not stored in the profile — see
    // the class comment above.
    root["screen"] = QJsonObject();

    return root;
}

Profile Profile::fromJson(const QJsonObject& obj, bool& ok) {
    Profile profile;
    ok = false;

    const int version = obj.value("version").toInt(0);
    if (version != 1 && version != 2 && version != 3) return profile;

    const QJsonObject keymap = obj.value("keymap").toObject();
    const QJsonArray layers = keymap.value("layers").toArray();
    if (layers.size() != kLayerCount) return profile;

    const auto firstLayer = QByteArray::fromBase64Encoding(layers[0].toString().toLatin1(),
                                                         QByteArray::AbortOnBase64DecodingErrors);
    if (!firstLayer) return profile;
    const auto stride = firstLayer.decoded.size();
    const auto declaredStride = keymap.value("layerStrideBytes");
    if ((stride != kLayerStrideBytes && stride != kLegacyLayerStrideBytes) ||
        (!declaredStride.isUndefined() && declaredStride.toInt() != stride)) {
        return profile;
    }

    // Older exports split the contiguous device buffer at 252-byte intervals.
    // Join the chunks before slicing at the real layer boundaries.
    QByteArray keymapBuffer = firstLayer.decoded;
    for (int i = 1; i < kLayerCount; ++i) {
        const auto layer = QByteArray::fromBase64Encoding(layers[i].toString().toLatin1(),
                                                         QByteArray::AbortOnBase64DecodingErrors);
        if (!layer || layer.decoded.size() != stride) return profile;
        keymapBuffer.append(layer.decoded);
    }
    for (size_t i = 0; i < profile.keymapLayers.size(); ++i) {
        profile.keymapLayers[i] = keymapBuffer.mid(static_cast<qsizetype>(i) * kLayerStrideBytes,
                                                  kLayerStrideBytes);
    }

    const QJsonObject lightingJson = obj.value("lighting").toObject();
    profile.hasLighting = lightingJson.value("present").toBool(false);
    if (profile.hasLighting) {
        profile.lighting.brightness = static_cast<uint8_t>(lightingJson.value("brightness").toInt());
        profile.lighting.effect = static_cast<uint8_t>(lightingJson.value("effect").toInt());
        profile.lighting.effectSpeed =
            static_cast<uint8_t>(lightingJson.value("effectSpeed").toInt());
        profile.lighting.hue = static_cast<uint8_t>(lightingJson.value("hue").toInt());
        profile.lighting.saturation =
            static_cast<uint8_t>(lightingJson.value("saturation").toInt());
    }

    // version 1 doesn't contain keyboardSettings — hasKeyboardSettings stays
    // false (already the default value), the profile is still valid.
    if (obj.contains("keyboardSettings")) {
        const QJsonObject ksJson = obj.value("keyboardSettings").toObject();
        profile.hasKeyboardSettings = ksJson.value("present").toBool(false);
        if (profile.hasKeyboardSettings) {
            profile.keyboardSettings.winlock = ksJson.value("winlock").toBool(false);

            const QJsonObject underglow = ksJson.value("underglow").toObject();
            profile.keyboardSettings.underglowEffect =
                static_cast<uint8_t>(underglow.value("effect").toInt());
            profile.keyboardSettings.underglowBrightness =
                static_cast<uint8_t>(underglow.value("brightness").toInt());
            profile.keyboardSettings.underglowSpeed =
                static_cast<uint8_t>(underglow.value("speed").toInt());
            profile.keyboardSettings.underglowOrientation =
                static_cast<uint8_t>(underglow.value("orientation").toInt());
            profile.keyboardSettings.underglowRainbow = underglow.value("rainbow").toBool(false);
            const QJsonObject hue = underglow.value("hue").toObject();
            profile.keyboardSettings.underglowHueRed = static_cast<uint8_t>(hue.value("red").toInt());
            profile.keyboardSettings.underglowHueGreen =
                static_cast<uint8_t>(hue.value("green").toInt());
            profile.keyboardSettings.underglowHueBlue =
                static_cast<uint8_t>(hue.value("blue").toInt());

            const QJsonObject led = ksJson.value("led").toObject();
            profile.keyboardSettings.ledMode = static_cast<uint8_t>(led.value("mode").toInt());
            profile.keyboardSettings.ledSaturation =
                static_cast<uint8_t>(led.value("saturation").toInt());
            profile.keyboardSettings.ledRainbow = led.value("rainbow").toBool(false);
            profile.keyboardSettings.ledColor = static_cast<uint8_t>(led.value("color").toInt());
        }
    }

    // version < 3 doesn't contain macros (or contains the old empty
    // placeholder "macros": [] — .toObject() on a non-object safely yields {}, present
    // stays false) — hasMacros stays false, the profile is still valid.
    if (obj.contains("macros")) {
        const QJsonObject macrosJson = obj.value("macros").toObject();
        profile.hasMacros = macrosJson.value("present").toBool(false);
        if (profile.hasMacros) {
            const QByteArray decoded =
                QByteArray::fromBase64(macrosJson.value("buffer").toString().toLatin1());
            if (decoded.size() != kMacroBufferSizeBytes) return profile;
            profile.macroBuffer = decoded;
        }
    }

    ok = true;
    return profile;
}

} // namespace zuoya::ui
