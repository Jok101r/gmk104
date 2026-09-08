#include <gtest/gtest.h>

#include <algorithm>

#include "core/Protocol/QmkKeycodes.h"

using namespace zuoya::core::protocol;

TEST(QmkKeycodesTest, ConfirmedCatalogFindsKcA) {
    auto found = findKeycode(0x04);
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->name, "KC_A");
}

TEST(QmkKeycodesTest, FindKeycodeReturnsNulloptForUnknownCode) {
    // 0x7F09 (CUSTOM(9), see PROTOCOL.md) — deliberately not included in
    // any catalog: the value is known from layout.json, but the semantics
    // (what this key actually does) have not been established.
    EXPECT_FALSE(findKeycode(0x7F09).has_value());
}

// Values cross-checked both against a real layout dump from this device and
// against the QMK 0.19.0/0.20.0 source (quantum/keycodes.h) — see
// PROTOCOL.md, "Key layout", and the comment on rgbControlKeycodeCatalog().
TEST(QmkKeycodesTest, RgbControlCatalogHasConfirmedRealDeviceValues) {
    const auto& catalog = rgbControlKeycodeCatalog();
    // TOG, MOD, RMOD, HUI, HUD, SAI, SAD, VAI, VAD, SPI, SPD.
    ASSERT_EQ(catalog.size(), 11u);

    auto findByName = [&catalog](const std::string& name) -> std::optional<KeycodeInfo> {
        auto it = std::find_if(catalog.begin(), catalog.end(),
                                [&name](const KeycodeInfo& info) { return info.name == name; });
        return it == catalog.end() ? std::nullopt : std::optional<KeycodeInfo>(*it);
    };

    // Confirmed BOTH by a real device dump AND by the QMK source.
    ASSERT_TRUE(findByName("RGB_TOG").has_value());
    EXPECT_EQ(findByName("RGB_TOG")->code, 0x7820);
    ASSERT_TRUE(findByName("RGB_MOD").has_value());
    EXPECT_EQ(findByName("RGB_MOD")->code, 0x7821);
    ASSERT_TRUE(findByName("RGB_SPI").has_value());
    EXPECT_EQ(findByName("RGB_SPI")->code, 0x7829);
    ASSERT_TRUE(findByName("RGB_SPD").has_value());
    EXPECT_EQ(findByName("RGB_SPD")->code, 0x782A);

    for (const auto& info : catalog) {
        EXPECT_EQ(info.category, KeyCategory::RgbControl) << info.name;
    }
}

TEST(QmkKeycodesTest, FindKeycodeSearchesBothCatalogs) {
    auto found = findKeycode(0x7820);
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->name, "RGB_TOG");
}

TEST(QmkKeycodesTest, RgbControlCodesDoNotCollideWithConfirmedCatalog) {
    const auto& rgb = rgbControlKeycodeCatalog();
    const auto& standard = confirmedKeycodeCatalog();
    for (const auto& rgbInfo : rgb) {
        for (const auto& stdInfo : standard) {
            EXPECT_NE(rgbInfo.code, stdInfo.code)
                << rgbInfo.name << " collides with " << stdInfo.name;
        }
    }
}

// Base is 0x7702, NOT 0x7700 — confirmed by a live PLAYBACK test on the
// real device (not just by reading back the keycode): a key bound to
// 0x7702 actually plays slot 0 (not slot 2, as the QK_MACRO0(0x7700) + N
// assumption would give); verified across 4 different codes with no
// exceptions. See the comment on macroKeycodeCatalog() in the header.
TEST(QmkKeycodesTest, MacroCatalogHasConfirmedRealDeviceValues) {
    const auto& catalog = macroKeycodeCatalog();
    ASSERT_EQ(catalog.size(), 16u);
    EXPECT_EQ(catalog[0].code, 0x7702); // M1 physical key, live playback-confirmed -> slot 0
    EXPECT_EQ(catalog[0].label, "Macro 1");
    EXPECT_EQ(catalog[1].code, 0x7703); // M2 physical key, live playback-confirmed -> slot 1
    EXPECT_EQ(catalog[1].label, "Macro 2");
    EXPECT_EQ(catalog[15].code, 0x7711);

    for (const auto& info : catalog) {
        EXPECT_EQ(info.category, KeyCategory::Macro) << info.name;
    }
}

TEST(QmkKeycodesTest, FindKeycodeSearchesMacroCatalog) {
    auto found = findKeycode(0x7702);
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->name, "QK_MACRO0");
}

TEST(QmkKeycodesTest, MacroCodesDoNotCollideWithOtherCatalogs) {
    const auto& macros = macroKeycodeCatalog();
    const auto& standard = confirmedKeycodeCatalog();
    const auto& rgb = rgbControlKeycodeCatalog();
    for (const auto& macroInfo : macros) {
        for (const auto& stdInfo : standard) {
            EXPECT_NE(macroInfo.code, stdInfo.code)
                << macroInfo.name << " collides with " << stdInfo.name;
        }
        for (const auto& rgbInfo : rgb) {
            EXPECT_NE(macroInfo.code, rgbInfo.code)
                << macroInfo.name << " collides with " << rgbInfo.name;
        }
    }
}
