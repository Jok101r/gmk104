#include <gtest/gtest.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "ui/models/Profile.h"

using namespace zuoya::ui;

namespace {

Profile makeSampleProfile() {
    Profile profile;
    profile.name = "Sample";
    for (int layer = 0; layer < Profile::kLayerCount; ++layer) {
        QByteArray data(Profile::kLayerStrideBytes, '\0');
        for (int i = 0; i < data.size(); ++i) {
            data[i] = static_cast<char>((layer * 7 + i) & 0xFF);
        }
        profile.keymapLayers[static_cast<size_t>(layer)] = data;
    }
    profile.hasLighting = true;
    profile.lighting = {12, 3, 5, 0x15, 0xFF};
    profile.hasKeyboardSettings = true;
    profile.keyboardSettings = {/*winlock=*/true,
                                 /*underglowEffect=*/5,
                                 /*underglowBrightness=*/4,
                                 /*underglowSpeed=*/2,
                                 /*underglowOrientation=*/1,
                                 /*underglowRainbow=*/false,
                                 /*underglowHueRed=*/255,
                                 /*underglowHueGreen=*/0,
                                 /*underglowHueBlue=*/0,
                                 /*ledMode=*/3,
                                 /*ledSaturation=*/9,
                                 /*ledRainbow=*/true,
                                 /*ledColor=*/0};
    profile.hasMacros = true;
    profile.macroBuffer = QByteArray(Profile::kMacroBufferSizeBytes, '\0');
    // Slot 0: terminator right away — an empty macro. The rest of the
    // buffer is already 0x00, so the other 15 slots also decode as empty
    // (matches what the device actually returns after macro_reset — see
    // MacroCodec).
    return profile;
}

} // namespace

// Phase 11 (Stabilization): a profile is the only part of the application
// serialized to disk (export/import, spec section 27) — a corrupted or
// hand-crafted JSON file must not cause a crash or a silent load of
// partially garbage data onto the device.

TEST(ProfileTest, ToJsonFromJsonRoundTripsKeymapAndLighting) {
    const Profile original = makeSampleProfile();
    const QJsonObject json = original.toJson();

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);

    for (int layer = 0; layer < Profile::kLayerCount; ++layer) {
        EXPECT_EQ(restored.keymapLayers[static_cast<size_t>(layer)],
                  original.keymapLayers[static_cast<size_t>(layer)])
            << "layer " << layer;
    }
    EXPECT_TRUE(restored.hasLighting);
    EXPECT_EQ(restored.lighting.brightness, original.lighting.brightness);
    EXPECT_EQ(restored.lighting.effect, original.lighting.effect);
    EXPECT_EQ(restored.lighting.effectSpeed, original.lighting.effectSpeed);
    EXPECT_EQ(restored.lighting.hue, original.lighting.hue);
    EXPECT_EQ(restored.lighting.saturation, original.lighting.saturation);

    EXPECT_TRUE(restored.hasKeyboardSettings);
    EXPECT_EQ(restored.keyboardSettings.winlock, original.keyboardSettings.winlock);
    EXPECT_EQ(restored.keyboardSettings.underglowEffect, original.keyboardSettings.underglowEffect);
    EXPECT_EQ(restored.keyboardSettings.underglowBrightness,
              original.keyboardSettings.underglowBrightness);
    EXPECT_EQ(restored.keyboardSettings.underglowSpeed, original.keyboardSettings.underglowSpeed);
    EXPECT_EQ(restored.keyboardSettings.underglowOrientation,
              original.keyboardSettings.underglowOrientation);
    EXPECT_EQ(restored.keyboardSettings.underglowRainbow, original.keyboardSettings.underglowRainbow);
    EXPECT_EQ(restored.keyboardSettings.underglowHueRed, original.keyboardSettings.underglowHueRed);
    EXPECT_EQ(restored.keyboardSettings.underglowHueGreen,
              original.keyboardSettings.underglowHueGreen);
    EXPECT_EQ(restored.keyboardSettings.underglowHueBlue, original.keyboardSettings.underglowHueBlue);
    EXPECT_EQ(restored.keyboardSettings.ledMode, original.keyboardSettings.ledMode);
    EXPECT_EQ(restored.keyboardSettings.ledSaturation, original.keyboardSettings.ledSaturation);
    EXPECT_EQ(restored.keyboardSettings.ledRainbow, original.keyboardSettings.ledRainbow);
    EXPECT_EQ(restored.keyboardSettings.ledColor, original.keyboardSettings.ledColor);

    EXPECT_TRUE(restored.hasMacros);
    EXPECT_EQ(restored.macroBuffer, original.macroBuffer);
}

TEST(ProfileTest, ToJsonIncludesHumanReadableMacroSlotsAndBindings) {
    // Per a user request ("I can't see the exported macros or the current
    // binding state") — the export must be visually inspectable, not just
    // a base64 blob meant only for re-import.
    const Profile original = makeSampleProfile();
    const QJsonObject json = original.toJson();

    const QJsonObject macros = json.value("macros").toObject();
    EXPECT_TRUE(macros.value("present").toBool());
    ASSERT_TRUE(macros.contains("slots"));
    const QJsonArray macroSlots = macros.value("slots").toArray();
    ASSERT_EQ(macroSlots.size(), 16);

    const QJsonObject keymap = json.value("keymap").toObject();
    ASSERT_TRUE(keymap.contains("bindings"));
    const QJsonArray bindingsPerLayer = keymap.value("bindings").toArray();
    ASSERT_EQ(bindingsPerLayer.size(), Profile::kLayerCount);
    // At least one confirmed key should end up in each layer's list (the
    // layout contains keys with a known layerBufferOffset).
    for (const auto& layerBindings : bindingsPerLayer) {
        EXPECT_GT(layerBindings.toArray().size(), 0);
    }
}

TEST(ProfileTest, ToJsonOmitsMacroBufferWhenNotPresent) {
    Profile profile = makeSampleProfile();
    profile.hasMacros = false;

    const QJsonObject json = profile.toJson();
    const QJsonObject macros = json.value("macros").toObject();
    EXPECT_FALSE(macros.value("present").toBool());
    EXPECT_FALSE(macros.contains("buffer"));
    EXPECT_FALSE(macros.contains("slots"));

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(restored.hasMacros);
}

TEST(ProfileTest, FromJsonAcceptsVersion2ProfileWithoutMacros) {
    // Backward compatibility: profiles exported before macro support was
    // added (version 2, or the old "macros": [] stub) must still import
    // successfully — just without macros.
    Profile profile = makeSampleProfile();
    profile.hasMacros = false;
    QJsonObject json = profile.toJson();
    json["version"] = 2;
    json["macros"] = QJsonArray(); // old stub format

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(restored.hasMacros);
    EXPECT_TRUE(restored.hasLighting);
}

TEST(ProfileTest, FromJsonReassemblesLegacyKeymapBeforeSplittingLayers) {
    const Profile original = makeSampleProfile();
    QJsonObject json = original.toJson();
    QJsonObject keymap = json.value("keymap").toObject();
    QByteArray legacyStream;
    for (const auto& layer : original.keymapLayers) {
        legacyStream.append(layer);
    }
    constexpr int legacyStride = 252;
    legacyStream.append(QByteArray((legacyStride - Profile::kLayerStrideBytes)
                                       * Profile::kLayerCount, '\xFF'));
    QJsonArray chunks;
    for (int layer = 0; layer < Profile::kLayerCount; ++layer) {
        chunks.append(QString::fromLatin1(
            legacyStream.mid(layer * legacyStride, legacyStride).toBase64()));
    }
    keymap["layers"] = chunks;
    keymap["layerStrideBytes"] = legacyStride;
    json["keymap"] = keymap;

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);
    EXPECT_EQ(restored.keymapLayers, original.keymapLayers);
    EXPECT_EQ(restored.macroBuffer, original.macroBuffer);
    EXPECT_EQ(restored.toJson().value("keymap").toObject().value("layerStrideBytes").toInt(), 240);
}

TEST(ProfileTest, FromJsonAcceptsVersion1ProfileWithoutKeyboardSettings) {
    // Backward compatibility: profiles exported before Phase 13 (version 1)
    // do not contain keyboardSettings — they must still import successfully
    // (just without that part).
    Profile profile = makeSampleProfile();
    profile.hasKeyboardSettings = false;
    QJsonObject json = profile.toJson();
    json["version"] = 1;
    json.remove("keyboardSettings");

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(restored.hasKeyboardSettings);
    EXPECT_TRUE(restored.hasLighting);
}

TEST(ProfileTest, ToJsonOmitsKeyboardSettingsValuesWhenNotPresent) {
    Profile profile = makeSampleProfile();
    profile.hasKeyboardSettings = false;

    const QJsonObject json = profile.toJson();
    const QJsonObject ks = json.value("keyboardSettings").toObject();
    EXPECT_FALSE(ks.value("present").toBool());
    EXPECT_FALSE(ks.contains("underglow"));

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(restored.hasKeyboardSettings);
}

TEST(ProfileTest, ToJsonOmitsLightingValuesWhenNotPresent) {
    Profile profile = makeSampleProfile();
    profile.hasLighting = false;

    const QJsonObject json = profile.toJson();
    const QJsonObject lighting = json.value("lighting").toObject();
    EXPECT_FALSE(lighting.value("present").toBool());
    EXPECT_FALSE(lighting.contains("brightness"));

    bool ok = false;
    const Profile restored = Profile::fromJson(json, ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(restored.hasLighting);
}

TEST(ProfileTest, FromJsonRejectsWrongVersion) {
    // versions 1, 2, and 3 are all valid (see FromJsonAcceptsVersion1ProfileWithoutKeyboardSettings,
    // FromJsonAcceptsVersion2ProfileWithoutMacros) — this checks a version
    // that has never existed, now or in the past.
    QJsonObject json = makeSampleProfile().toJson();
    json["version"] = 99;

    bool ok = true;
    const Profile restored = Profile::fromJson(json, ok);
    EXPECT_FALSE(ok);
    (void)restored;
}

TEST(ProfileTest, FromJsonRejectsWrongLayerCount) {
    QJsonObject json = makeSampleProfile().toJson();
    QJsonObject keymap = json.value("keymap").toObject();
    QJsonArray layers = keymap.value("layers").toArray();
    layers.removeLast(); // now 3 layers instead of the confirmed 4
    keymap["layers"] = layers;
    json["keymap"] = keymap;

    bool ok = true;
    const Profile restored = Profile::fromJson(json, ok);
    EXPECT_FALSE(ok);
    (void)restored;
}

TEST(ProfileTest, FromJsonRejectsLayerWithWrongDecodedLength) {
    // Simulates a corrupted/hand-edited file: valid base64, but not the
    // confirmed or legacy layer stride length (see PROTOCOL.md) — e.g. a
    // file from a different firmware/schema version.
    QJsonObject json = makeSampleProfile().toJson();
    QJsonObject keymap = json.value("keymap").toObject();
    QJsonArray layers = keymap.value("layers").toArray();
    layers[0] = QString::fromLatin1(QByteArray(10, 'A').toBase64());
    keymap["layers"] = layers;
    json["keymap"] = keymap;

    bool ok = true;
    const Profile restored = Profile::fromJson(json, ok);
    EXPECT_FALSE(ok);
    (void)restored;
}

TEST(ProfileTest, FromJsonRejectsEmptyObject) {
    bool ok = true;
    const Profile restored = Profile::fromJson(QJsonObject{}, ok);
    EXPECT_FALSE(ok);
    (void)restored;
}
