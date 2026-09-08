#include <gtest/gtest.h>

#include "core/Protocol/MacroCodec.h"

using namespace zuoya::core::protocol;

// Real example, decoded from captured macro-recording traffic
// (macros.pcapng, frames 13569/13573 — see PROTOCOL.md, "Macros:
// confirmed read and write"): DOWN(LShift) -> TAP(LAlt) -> "sa" ->
// UP(LShift) -> "dasd".
TEST(MacroCodecTest, DecodesRealCapturedExampleIntoExpectedActions) {
    const std::vector<uint8_t> bytes = {0x01, 0x02, 0xE1, 0x01, 0x01, 0xE2, 0x73, 0x61,
                                         0x01, 0x03, 0xE1, 0x64, 0x61, 0x73, 0x64};
    const auto actions = decodeMacroActions(bytes);

    ASSERT_EQ(actions.size(), 5u);
    EXPECT_EQ(actions[0].type, MacroActionType::Down);
    EXPECT_EQ(actions[0].keycode, 0xE1);
    EXPECT_EQ(actions[1].type, MacroActionType::Tap);
    EXPECT_EQ(actions[1].keycode, 0xE2);
    EXPECT_EQ(actions[2].type, MacroActionType::Text);
    EXPECT_EQ(actions[2].text, "sa");
    EXPECT_EQ(actions[3].type, MacroActionType::Up);
    EXPECT_EQ(actions[3].keycode, 0xE1);
    EXPECT_EQ(actions[4].type, MacroActionType::Text);
    EXPECT_EQ(actions[4].text, "dasd");
}

TEST(MacroCodecTest, EncodesRealCapturedExampleBackToExactBytes) {
    const std::vector<MacroAction> actions = {
        MacroAction::makeDown(0xE1), MacroAction::makeTap(0xE2), MacroAction::makeText("sa"),
        MacroAction::makeUp(0xE1),   MacroAction::makeText("dasd"),
    };
    const auto encoded = encodeMacroActions(actions);
    ASSERT_TRUE(encoded.hasValue());

    const std::vector<uint8_t> expected = {0x01, 0x02, 0xE1, 0x01, 0x01, 0xE2, 0x73, 0x61,
                                            0x01, 0x03, 0xE1, 0x64, 0x61, 0x73, 0x64};
    EXPECT_EQ(encoded.value(), expected);
}

TEST(MacroCodecTest, EncodeThenDecodeRoundTripsForDownTapUpDelayText) {
    const std::vector<MacroAction> actions = {
        MacroAction::makeDown(0xE0),  // KC_LCTRL
        MacroAction::makeTap(0x04),   // KC_A
        MacroAction::makeUp(0xE0),
        MacroAction::makeDelay(250),
        MacroAction::makeText("hello world!"),
    };
    auto encoded = encodeMacroActions(actions);
    ASSERT_TRUE(encoded.hasValue());

    const auto decoded = decodeMacroActions(encoded.value());
    ASSERT_EQ(decoded.size(), actions.size());
    for (size_t i = 0; i < actions.size(); ++i) {
        EXPECT_EQ(decoded[i].type, actions[i].type) << "action " << i;
        EXPECT_EQ(decoded[i].keycode, actions[i].keycode) << "action " << i;
        EXPECT_EQ(decoded[i].delayMs, actions[i].delayMs) << "action " << i;
        EXPECT_EQ(decoded[i].text, actions[i].text) << "action " << i;
    }
}

TEST(MacroCodecTest, EncodeRejectsReservedKeycodePrefixCollision) {
    const std::vector<MacroAction> actions = {MacroAction::makeTap(0x01)};
    const auto encoded = encodeMacroActions(actions);
    ASSERT_TRUE(encoded.hasError());
    EXPECT_EQ(encoded.error().code, zuoya::core::ErrorCode::MalformedPacket);
}

TEST(MacroCodecTest, EncodeRejectsNonPrintableAsciiInText) {
    const std::vector<MacroAction> actions = {MacroAction::makeText(std::string(1, '\n'))};
    const auto encoded = encodeMacroActions(actions);
    ASSERT_TRUE(encoded.hasError());
    EXPECT_EQ(encoded.error().code, zuoya::core::ErrorCode::MalformedPacket);
}

TEST(MacroCodecTest, DecodeStopsCleanlyOnTruncatedEscapeSequence) {
    // Valid TAP(0xE1), followed by prefix 0x01 with no subtype/argument.
    const std::vector<uint8_t> bytes = {0x01, 0x01, 0xE1, 0x01};
    const auto actions = decodeMacroActions(bytes);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].type, MacroActionType::Tap);
    EXPECT_EQ(actions[0].keycode, 0xE1);
}

TEST(MacroCodecTest, DecodeErasedFlashBufferYieldsAllEmptySlots) {
    std::array<uint8_t, kMacroBufferSize> buffer{};
    buffer.fill(0xFF); // confirmed "erased flash" pattern, see PROTOCOL.md
    const auto slots = decodeMacroBuffer(buffer);
    for (const auto& slot : slots) {
        EXPECT_TRUE(slot.empty());
    }
}

TEST(MacroCodecTest, EncodeThenDecodeBufferRoundTripsMultipleSlots) {
    std::array<std::vector<MacroAction>, kMacroSlotCount> slots{};
    slots[0] = {MacroAction::makeText("hi")};
    slots[1] = {MacroAction::makeDown(0xE1), MacroAction::makeTap(0x04), MacroAction::makeUp(0xE1)};
    // slots[2..15] are intentionally left as empty macros.

    auto encoded = encodeMacroBuffer(slots);
    ASSERT_TRUE(encoded.hasValue());
    EXPECT_EQ(encoded.value().size(), kMacroBufferSize);

    const auto decoded = decodeMacroBuffer(encoded.value());
    ASSERT_EQ(decoded[0].size(), 1u);
    EXPECT_EQ(decoded[0][0].text, "hi");
    ASSERT_EQ(decoded[1].size(), 3u);
    EXPECT_EQ(decoded[1][0].type, MacroActionType::Down);
    EXPECT_EQ(decoded[1][1].type, MacroActionType::Tap);
    EXPECT_EQ(decoded[1][2].type, MacroActionType::Up);
    for (int i = 2; i < kMacroSlotCount; ++i) {
        EXPECT_TRUE(decoded[static_cast<size_t>(i)].empty()) << "slot " << i;
    }
}

TEST(MacroCodecTest, EncodeBufferRejectsContentThatDoesNotFit) {
    std::array<std::vector<MacroAction>, kMacroSlotCount> slots{};
    // Each Text byte takes 1 buffer byte + a terminator per slot;
    // 16 slots of ~40 characters each are guaranteed to exceed 512 bytes.
    for (auto& slot : slots) {
        slot = {MacroAction::makeText(std::string(40, 'x'))};
    }
    const auto encoded = encodeMacroBuffer(slots);
    ASSERT_TRUE(encoded.hasError());
    EXPECT_EQ(encoded.error().code, zuoya::core::ErrorCode::MalformedPacket);
}
