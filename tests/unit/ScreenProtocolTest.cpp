#include <gtest/gtest.h>

#include "core/Protocol/ScreenProtocol.h"

using namespace zuoya::core;
using namespace zuoya::core::protocol;

// --- encode ----------------------------------------------------------------

TEST(ScreenProtocolTest, EncodeScreenCommandBuildsHeaderAndChecksum) {
    auto result = encodeScreenCommand(ScreenCommandId::Init, {}, 0);
    ASSERT_TRUE(result.hasValue());
    const auto& buf = result.value();
    ASSERT_EQ(buf.size(), kScreenReportSize);
    EXPECT_EQ(buf[0], 0x04);
    EXPECT_EQ(buf[3], static_cast<uint8_t>(ScreenCommandId::Init));
    EXPECT_EQ(buf[4], 0);
    // checksum = sum(byte[3..63]) = 1 (only the cmd byte) -> LSB=1, MSB=0
    EXPECT_EQ(buf[1], 1);
    EXPECT_EQ(buf[2], 0);
}

TEST(ScreenProtocolTest, EncodeScreenCommandPlacesDataAfterHeaderWithPosition) {
    std::vector<uint8_t> data = {0xAA, 0xBB, 0xCC};
    auto result = encodeScreenCommand(ScreenCommandId::ReadConfig, data, 0x0102);
    ASSERT_TRUE(result.hasValue());
    const auto& buf = result.value();
    EXPECT_EQ(buf[4], 3); // data length
    EXPECT_EQ(buf[5], 0x02);
    EXPECT_EQ(buf[6], 0x01);
    EXPECT_EQ(buf[7], 0x00);
    EXPECT_EQ(buf[8], 0xAA);
    EXPECT_EQ(buf[9], 0xBB);
    EXPECT_EQ(buf[10], 0xCC);
}

TEST(ScreenProtocolTest, EncodeScreenCommandRejectsOversizedPayload) {
    std::vector<uint8_t> tooLarge(kMaxScreenDataChunk + 1, 0);
    auto result = encodeScreenCommand(ScreenCommandId::FrameData, tooLarge, 0);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::MalformedPacket);
}

TEST(ScreenProtocolTest, EncodeScreenCommandMatchesRealCapturedInitPacket) {
    // Real TX from gmk104.pcapng (frame 11783): "04010001000000..."
    auto result = encodeScreenCommand(ScreenCommandId::Init, {}, 0);
    ASSERT_TRUE(result.hasValue());
    std::vector<uint8_t> expected(kScreenReportSize, 0);
    expected[0] = 0x04;
    expected[1] = 0x01;
    expected[3] = 0x01;
    EXPECT_EQ(result.value(), expected);
}

// --- decode ------------------------------------------------------------

TEST(ScreenProtocolTest, DecodeScreenResponseExtractsFourDataBytes) {
    // Real RX from a capture (READ_CFG chunk): "04070003aa550000"
    std::vector<uint8_t> raw = {0x04, 0x07, 0x00, 0x03, 0xAA, 0x55, 0x00, 0x00};
    auto result = decodeScreenResponse(ScreenCommandId::PrepRead, raw);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::array<uint8_t, 4>{0xAA, 0x55, 0x00, 0x00}));
}

TEST(ScreenProtocolTest, DecodeScreenResponseRejectsShortResponse) {
    std::vector<uint8_t> tooShort = {0x04, 0x00, 0x00};
    auto result = decodeScreenResponse(ScreenCommandId::Init, tooShort);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::MalformedPacket);
}

TEST(ScreenProtocolTest, DecodeScreenResponseRejectsMismatchedCommand) {
    std::vector<uint8_t> raw = {0x04, 0x00, 0x00, 0x02, 0, 0, 0, 0}; // cmd echo = 0x02
    auto result = decodeScreenResponse(ScreenCommandId::Init, raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::InvalidResponse);
}

// --- BCD ---------------------------------------------------------------

TEST(ScreenProtocolTest, BcdRoundTripsAcrossFullRange) {
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(fromBcd(toBcd(i)), i) << "i=" << i;
    }
}

TEST(ScreenProtocolTest, BcdMatchesRealCapturedTimeBytes) {
    // gmk104.pcapng, frame 11887: 22:35:54 -> hour=0x22, min=0x35, sec=0x54
    EXPECT_EQ(toBcd(22), 0x22);
    EXPECT_EQ(toBcd(35), 0x35);
    EXPECT_EQ(toBcd(54), 0x54);
    EXPECT_EQ(fromBcd(0x22), 22);
    EXPECT_EQ(fromBcd(0x35), 35);
    EXPECT_EQ(fromBcd(0x54), 54);
}

// --- RGB565 --------------------------------------------------------------

TEST(ScreenProtocolTest, ToRgb565EncodesKnownColors) {
    EXPECT_EQ(toRgb565(0xFF, 0xFF, 0xFF), 0xFFFF);
    EXPECT_EQ(toRgb565(0x00, 0x00, 0x00), 0x0000);
    EXPECT_EQ(toRgb565(0xFF, 0x00, 0x00), 0xF800); // red: top 5 bits R
    EXPECT_EQ(toRgb565(0x00, 0xFF, 0x00), 0x07E0); // green: middle 6 bits G
    EXPECT_EQ(toRgb565(0x00, 0x00, 0xFF), 0x001F); // blue: bottom 5 bits B
}

// --- ScreenConfig --------------------------------------------------------

namespace {
// Real 48-byte config read from the device (after the MacKeyboardTransport
// fix, before the time-field correction) — see PROTOCOL.md.
std::vector<uint8_t> makeRealConfigBytes() {
    return {0x00, 0x01, 0x04, 0x02, 0x00, 0x01, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x02, 0xff, 0x00, 0x00, 0x49, 0x23,
            0x48, 0x22, 0x01, 0x31, 0x08, 0x26, 0x00, 0x64, 0x00, 0x00, 0x11, 0x00};
}
} // namespace

TEST(ScreenConfigTest, FromBytesRejectsWrongSize) {
    auto result = ScreenConfig::fromBytes(std::vector<uint8_t>(47, 0));
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::MalformedPacket);
}

TEST(ScreenConfigTest, ParsesRealCapturedConfigCorrectly) {
    auto result = ScreenConfig::fromBytes(makeRealConfigBytes());
    ASSERT_TRUE(result.hasValue());
    const auto& cfg = result.value();

    EXPECT_EQ(cfg.underglowEffect(), 1);
    EXPECT_EQ(cfg.underglowBrightness(), 4);
    EXPECT_EQ(cfg.underglowSpeed(), 2);
    EXPECT_EQ(cfg.underglowOrientation(), 0);
    EXPECT_TRUE(cfg.underglowRainbow());
    EXPECT_EQ(cfg.underglowHueRed(), 255);
    EXPECT_EQ(cfg.underglowHueGreen(), 255);
    EXPECT_EQ(cfg.underglowHueBlue(), 255);
    EXPECT_FALSE(cfg.winlock());
    EXPECT_EQ(cfg.ledMode(), 0);
    EXPECT_EQ(cfg.ledSaturation(), 9);
    EXPECT_TRUE(cfg.ledRainbow());
    EXPECT_EQ(cfg.ledColor(), 0);
    EXPECT_EQ(cfg.showImage(), 0);
    EXPECT_EQ(cfg.image1Frames(), 73);
    EXPECT_EQ(cfg.image2Frames(), 17);
    EXPECT_EQ(cfg.frameDurationMs(), 100);

    const auto t = cfg.time();
    EXPECT_EQ(t.second, 23);
    EXPECT_EQ(t.minute, 48);
    EXPECT_EQ(t.hour, 22);
    EXPECT_EQ(t.date, 31);
    EXPECT_EQ(t.month, 8);
    EXPECT_EQ(t.year, 2026);
}

TEST(ScreenConfigTest, SettersOnlyMutateOwnFieldPreservingRest) {
    auto result = ScreenConfig::fromBytes(makeRealConfigBytes());
    ASSERT_TRUE(result.hasValue());
    auto cfg = result.value();
    const auto before = cfg.toBytes();

    cfg.setUnderglowBrightness(9);

    const auto after = cfg.toBytes();
    ASSERT_EQ(before.size(), after.size());
    for (size_t i = 0; i < before.size(); ++i) {
        if (i == 2) {
            EXPECT_EQ(after[i], 9);
        } else {
            EXPECT_EQ(after[i], before[i]) << "unexpected change at index " << i;
        }
    }
}

TEST(ScreenConfigTest, SetTimeRoundTripsThroughGetter) {
    auto result = ScreenConfig::fromBytes(makeRealConfigBytes());
    ASSERT_TRUE(result.hasValue());
    auto cfg = result.value();

    ScreenConfig::Time t;
    t.second = 5;
    t.minute = 9;
    t.hour = 23;
    t.dayOfWeek = 3;
    t.date = 1;
    t.month = 12;
    t.year = 2027;
    cfg.setTime(t);

    const auto readBack = cfg.time();
    EXPECT_EQ(readBack.second, 5);
    EXPECT_EQ(readBack.minute, 9);
    EXPECT_EQ(readBack.hour, 23);
    EXPECT_EQ(readBack.dayOfWeek, 3);
    EXPECT_EQ(readBack.date, 1);
    EXPECT_EQ(readBack.month, 12);
    EXPECT_EQ(readBack.year, 2027);
}
