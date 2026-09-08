#include <gtest/gtest.h>

#include <algorithm>

#include "core/Protocol/KeyboardProtocol.h"

using namespace zuoya::core;
using namespace zuoya::core::protocol;

namespace {

// Builds a "raw" device response: cmd byte + payload, padded with zeros
// up to kReportSize (like the real 32-byte reports from PROTOCOL.md).
std::vector<uint8_t> makeRawResponse(uint8_t cmdByte, std::vector<uint8_t> rest = {}) {
    std::vector<uint8_t> raw(kReportSize, 0);
    raw[0] = cmdByte;
    for (size_t i = 0; i < rest.size() && (1 + i) < raw.size(); ++i) {
        raw[1 + i] = rest[i];
    }
    return raw;
}

// Builds an error envelope: as if the firmware received `sent`, did not
// recognize the command, and returned an echo with byte[0]=0x01, byte[2]=0x09.
std::vector<uint8_t> makeErrorEnvelope(const std::vector<uint8_t>& sent) {
    std::vector<uint8_t> raw = sent;
    raw.resize(kReportSize, 0);
    raw[0] = 0x01;
    raw[2] = 0x09;
    return raw;
}

} // namespace

// --- Encode shapes match PROTOCOL.md exactly --------------------------

TEST(KeyboardProtocolTest, EncodeGetProtocolVersionIsBareCommandByte) {
    auto report = encodeGetProtocolVersion();
    ASSERT_EQ(report.size(), kReportSize);
    EXPECT_EQ(report[0], 0x01);
    EXPECT_TRUE(std::all_of(report.begin() + 1, report.end(), [](uint8_t b) { return b == 0; }));
}

TEST(KeyboardProtocolTest, EncodeGetLayerCountAndMacroCount) {
    EXPECT_EQ(encodeGetLayerCount()[0], 0x11);
    EXPECT_EQ(encodeMacroGetCount()[0], 0x0C);
    EXPECT_EQ(encodeMacroGetBufferSize()[0], 0x0D);
}

// 0x10 is part of the macro-write sequence confirmed by a live round-trip
// test (reset -> 0xFF at byte 511 -> content -> 0x00 at byte 511), see
// PROTOCOL.md, "MISSING STEP FOUND AND CONFIRMED".
TEST(KeyboardProtocolTest, EncodeMacroResetIsBareCommandByte) {
    const auto report = encodeMacroReset();
    ASSERT_EQ(report.size(), kReportSize);
    EXPECT_EQ(report[0], 0x10);
    for (size_t i = 1; i < report.size(); ++i) {
        EXPECT_EQ(report[i], 0) << "byte " << i;
    }
}

TEST(KeyboardProtocolTest, EncodeCustomGetValueSetsChannelAndValueId) {
    auto report = encodeCustomGetValue(kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValue::Brightness));
    ASSERT_EQ(report.size(), kReportSize);
    EXPECT_EQ(report[0], 0x08);
    EXPECT_EQ(report[1], kRgbMatrixChannel);
    EXPECT_EQ(report[2], static_cast<uint8_t>(RgbMatrixValue::Brightness));
}

TEST(KeyboardProtocolTest, EncodeCustomSetValuePlacesDataAfterHeader) {
    auto result = encodeCustomSetValue(kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValue::Color),
                                        {0x15, 0xFF});
    ASSERT_TRUE(result.hasValue());
    const auto& report = result.value();
    EXPECT_EQ(report[0], 0x07);
    EXPECT_EQ(report[1], kRgbMatrixChannel);
    EXPECT_EQ(report[2], static_cast<uint8_t>(RgbMatrixValue::Color));
    EXPECT_EQ(report[3], 0x15);
    EXPECT_EQ(report[4], 0xFF);
}

TEST(KeyboardProtocolTest, EncodeCustomSetValueRejectsOversizedPayload) {
    std::vector<uint8_t> tooBig(kMaxCustomValueSize + 1, 0xAA);
    auto result = encodeCustomSetValue(kRgbMatrixChannel, 0x01, tooBig);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::MalformedPacket);
}

TEST(KeyboardProtocolTest, EncodeDynamicKeymapGetBufferEncodesOffsetBigEndianAndSize) {
    auto result = encodeDynamicKeymapGetBuffer(0x0102, 0x1C);
    ASSERT_TRUE(result.hasValue());
    const auto& report = result.value();
    EXPECT_EQ(report[0], 0x12);
    EXPECT_EQ(report[1], 0x01);
    EXPECT_EQ(report[2], 0x02);
    EXPECT_EQ(report[3], 0x1C);
}

TEST(KeyboardProtocolTest, EncodeDynamicKeymapGetBufferRejectsOversizedChunk) {
    auto result = encodeDynamicKeymapGetBuffer(0, static_cast<uint8_t>(kMaxBufferChunk + 1));
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::MalformedPacket);
}

TEST(KeyboardProtocolTest, EncodeDynamicKeymapSetBufferPlacesDataAndDerivesSize) {
    std::vector<uint8_t> data = {0x00, 0x3A, 0x00, 0x3B}; // F1, F2 keycodes (see PROTOCOL.md)
    auto result = encodeDynamicKeymapSetBuffer(2, data);
    ASSERT_TRUE(result.hasValue());
    const auto& report = result.value();
    EXPECT_EQ(report[0], 0x13);
    EXPECT_EQ(report[1], 0x00);
    EXPECT_EQ(report[2], 0x02);
    EXPECT_EQ(report[3], 4); // size is derived from data.size()
    EXPECT_EQ(report[4], 0x00);
    EXPECT_EQ(report[5], 0x3A);
    EXPECT_EQ(report[6], 0x00);
    EXPECT_EQ(report[7], 0x3B);
}

TEST(KeyboardProtocolTest, EncodeDynamicKeymapSetBufferRejectsOversizedPayload) {
    std::vector<uint8_t> tooBig(kMaxBufferChunk + 1, 0);
    auto result = encodeDynamicKeymapSetBuffer(0, tooBig);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::MalformedPacket);
}

// --- decode(): error envelope detection --------------------------------

TEST(KeyboardProtocolTest, DecodeRecognizesErrorEnvelopeForUnknownCommand) {
    // Example from PROTOCOL.md: cmd=0x99 with markers in the payload.
    std::vector<uint8_t> sent(kReportSize, 0);
    sent[0] = 0x99;
    sent[1] = 0x11;
    sent[3] = 0x33;
    auto raw = makeErrorEnvelope(sent);

    auto decoded = decode(0x99, raw);
    ASSERT_TRUE(decoded.hasValue());
    EXPECT_TRUE(decoded.value().isErrorEnvelope);
    // Byte[1] (payload[0]) and byte[3] (payload[2]) should remain echoed.
    EXPECT_EQ(decoded.value().payload[0], 0x11);
    EXPECT_EQ(decoded.value().payload[2], 0x33);
}

TEST(KeyboardProtocolTest, DecodeDoesNotConfuseRealProtocolVersionWithErrorEnvelope) {
    // Real confirmed GetProtocolVersion response: 01 00 ff 00...
    // Byte[0]==0x01 matches the envelope marker, but byte[2]==0xFF, not 0x09.
    auto raw = makeRawResponse(0x01, {0x00, 0xFF});
    auto decoded = decode(0x01, raw);
    ASSERT_TRUE(decoded.hasValue());
    EXPECT_FALSE(decoded.value().isErrorEnvelope);
}

TEST(KeyboardProtocolTest, DecodeRejectsResponseShorterThanReportSize) {
    std::vector<uint8_t> tooShort = {0x01, 0x00};
    auto decoded = decode(0x01, tooShort);
    ASSERT_TRUE(decoded.hasError());
    EXPECT_EQ(decoded.error().code, ErrorCode::MalformedPacket);
}

TEST(KeyboardProtocolTest, DecodeRejectsEmptyResponse) {
    // Worst case of a "short" response: zero length (e.g. an HID read
    // returned 0 bytes due to a connection drop mid-report).
    std::vector<uint8_t> empty;
    auto decoded = decode(0x01, empty);
    ASSERT_TRUE(decoded.hasError());
    EXPECT_EQ(decoded.error().code, ErrorCode::MalformedPacket);
}

TEST(KeyboardProtocolTest, DecodeRejectsMismatchedEchoByte) {
    auto raw = makeRawResponse(0x99); // neither an echo nor an error envelope
    auto decoded = decode(0x11, raw); // expected a response to 0x11
    ASSERT_TRUE(decoded.hasError());
    EXPECT_EQ(decoded.error().code, ErrorCode::InvalidResponse);
}

// --- Typed decode helpers ------------------------------------------------


TEST(KeyboardProtocolTest, DecodeLayerCountReturnsConfirmedValue) {
    auto raw = makeRawResponse(0x11, {0x04});
    auto result = decodeLayerCount(raw);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), 4);
}

TEST(KeyboardProtocolTest, DecodeLayerCountReturnsUnsupportedOnErrorEnvelope) {
    std::vector<uint8_t> sent(kReportSize, 0);
    sent[0] = 0x11;
    auto raw = makeErrorEnvelope(sent);
    auto result = decodeLayerCount(raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::UnsupportedCommand);
}

TEST(KeyboardProtocolTest, DecodeMacroCountReturnsConfirmedValue) {
    auto raw = makeRawResponse(0x0C, {0x10});
    auto result = decodeMacroCount(raw);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), 16);
}

TEST(KeyboardProtocolTest, DecodeCustomGetValueByteReturnsThirdPayloadByte) {
    // Real confirmed response: cmd=08, channel=03, valueId=01, value=04
    auto raw = makeRawResponse(0x08, {kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValue::Brightness), 0x04});
    auto result = decodeCustomGetValueByte(kRgbMatrixChannel,
                                            static_cast<uint8_t>(RgbMatrixValue::Brightness), raw);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), 4);
}

TEST(KeyboardProtocolTest, DecodeCustomGetValueByteRejectsEchoMismatch) {
    auto raw = makeRawResponse(0x08, {kRgbMatrixChannel, 0x02 /* different valueId */, 0x04});
    auto result = decodeCustomGetValueByte(kRgbMatrixChannel,
                                            static_cast<uint8_t>(RgbMatrixValue::Brightness), raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::InvalidResponse);
}

TEST(KeyboardProtocolTest, DecodeCustomGetValueByteReturnsUnsupportedOnErrorEnvelope) {
    std::vector<uint8_t> sent(kReportSize, 0);
    sent[0] = 0x08;
    sent[1] = kRgbMatrixChannel;
    sent[2] = static_cast<uint8_t>(RgbMatrixValue::Brightness);
    auto raw = makeErrorEnvelope(sent);
    auto result = decodeCustomGetValueByte(kRgbMatrixChannel,
                                            static_cast<uint8_t>(RgbMatrixValue::Brightness), raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::UnsupportedCommand);
}

TEST(KeyboardProtocolTest, DecodeCustomGetValueColorReturnsUnsupportedOnErrorEnvelope) {
    std::vector<uint8_t> sent(kReportSize, 0);
    sent[0] = 0x08;
    sent[1] = kRgbMatrixChannel;
    sent[2] = static_cast<uint8_t>(RgbMatrixValue::Color);
    auto raw = makeErrorEnvelope(sent);
    auto result = decodeCustomGetValueColor(kRgbMatrixChannel, raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::UnsupportedCommand);
}

TEST(KeyboardProtocolTest, DecodeCustomGetValueColorReturnsHueAndSaturation) {
    // Real confirmed response: hue=0x15, sat=0xFF (see PROTOCOL.md)
    auto raw = makeRawResponse(
        0x08, {kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValue::Color), 0x15, 0xFF});
    auto result = decodeCustomGetValueColor(kRgbMatrixChannel, raw);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().first, 0x15);
    EXPECT_EQ(result.value().second, 0xFF);
}

TEST(KeyboardProtocolTest, DecodeBufferResponseValidatesEchoAndExtractsData) {
    // Real confirmed layout fragment: offset=2, size=2, F1
    // keycode (0x003A) — see PROTOCOL.md.
    auto raw = makeRawResponse(0x12, {0x00, 0x02, 0x02, 0x00, 0x3A});
    auto result = decodeBufferResponse(CommandId::DynamicKeymapGetBuffer, 2, 2, raw);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0x00, 0x3A}));
}

TEST(KeyboardProtocolTest, DecodeBufferResponseRejectsOffsetMismatch) {
    auto raw = makeRawResponse(0x12, {0x00, 0x05 /* wrong offset */, 0x02, 0x00, 0x3A});
    auto result = decodeBufferResponse(CommandId::DynamicKeymapGetBuffer, 2, 2, raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::InvalidResponse);
}

TEST(KeyboardProtocolTest, DecodeBufferResponseReturnsUnsupportedOnErrorEnvelope) {
    std::vector<uint8_t> sent(kReportSize, 0);
    sent[0] = 0x12;
    auto raw = makeErrorEnvelope(sent);
    auto result = decodeBufferResponse(CommandId::DynamicKeymapGetBuffer, 0, 0, raw);
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::UnsupportedCommand);
}
