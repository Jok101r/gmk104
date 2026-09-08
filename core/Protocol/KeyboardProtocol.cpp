#include "core/Protocol/KeyboardProtocol.h"

namespace zuoya::core::protocol {

namespace {

std::vector<uint8_t> makeReport(CommandId cmd) {
    std::vector<uint8_t> report(kReportSize, 0);
    report[0] = static_cast<uint8_t>(cmd);
    return report;
}

std::vector<uint8_t> encodeBufferHeader(CommandId cmd, uint16_t offset, uint8_t size) {
    auto report = makeReport(cmd);
    report[1] = static_cast<uint8_t>((offset >> 8) & 0xFF);
    report[2] = static_cast<uint8_t>(offset & 0xFF);
    report[3] = size;
    return report;
}

} // namespace

// --- Encode ------------------------------------------------------------

std::vector<uint8_t> encodeGetProtocolVersion() { return makeReport(CommandId::GetProtocolVersion); }
std::vector<uint8_t> encodeGetLayerCount() { return makeReport(CommandId::GetLayerCount); }
std::vector<uint8_t> encodeMacroGetCount() { return makeReport(CommandId::MacroGetCount); }
std::vector<uint8_t> encodeMacroGetBufferSize() { return makeReport(CommandId::MacroGetBufferSize); }
std::vector<uint8_t> encodeMacroReset() { return makeReport(CommandId::MacroReset); }

std::vector<uint8_t> encodeCustomGetValue(uint8_t channel, uint8_t valueId) {
    auto report = makeReport(CommandId::CustomGetValue);
    report[1] = channel;
    report[2] = valueId;
    return report;
}

Result<std::vector<uint8_t>> encodeCustomSetValue(uint8_t channel, uint8_t valueId,
                                                   const std::vector<uint8_t>& value) {
    if (value.size() > kMaxCustomValueSize) {
        return Error{ErrorCode::MalformedPacket,
                      "CustomSetValue payload exceeds report capacity"};
    }
    auto report = makeReport(CommandId::CustomSetValue);
    report[1] = channel;
    report[2] = valueId;
    for (size_t i = 0; i < value.size(); ++i) {
        report[3 + i] = value[i];
    }
    return report;
}

Result<std::vector<uint8_t>> encodeMacroGetBuffer(uint16_t offset, uint8_t size) {
    if (size > kMaxBufferChunk) {
        return Error{ErrorCode::MalformedPacket, "MacroGetBuffer size exceeds report capacity"};
    }
    return encodeBufferHeader(CommandId::MacroGetBuffer, offset, size);
}

Result<std::vector<uint8_t>> encodeMacroSetBuffer(uint16_t offset,
                                                   const std::vector<uint8_t>& data) {
    if (data.size() > kMaxBufferChunk) {
        return Error{ErrorCode::MalformedPacket, "MacroSetBuffer payload exceeds report capacity"};
    }
    auto report =
        encodeBufferHeader(CommandId::MacroSetBuffer, offset, static_cast<uint8_t>(data.size()));
    for (size_t i = 0; i < data.size(); ++i) {
        report[4 + i] = data[i];
    }
    return report;
}

Result<std::vector<uint8_t>> encodeDynamicKeymapGetBuffer(uint16_t offset, uint8_t size) {
    if (size > kMaxBufferChunk) {
        return Error{ErrorCode::MalformedPacket,
                      "DynamicKeymapGetBuffer size exceeds report capacity"};
    }
    return encodeBufferHeader(CommandId::DynamicKeymapGetBuffer, offset, size);
}

Result<std::vector<uint8_t>> encodeDynamicKeymapSetBuffer(uint16_t offset,
                                                           const std::vector<uint8_t>& data) {
    if (data.size() > kMaxBufferChunk) {
        return Error{ErrorCode::MalformedPacket,
                      "DynamicKeymapSetBuffer payload exceeds report capacity"};
    }
    auto report =
        encodeBufferHeader(CommandId::DynamicKeymapSetBuffer, offset,
                            static_cast<uint8_t>(data.size()));
    for (size_t i = 0; i < data.size(); ++i) {
        report[4 + i] = data[i];
    }
    return report;
}

// --- Decode --------------------------------------------------------------

Result<DecodedResponse> decode(uint8_t sentCommandByte, const std::vector<uint8_t>& raw) {
    if (raw.size() < kReportSize) {
        return Error{ErrorCode::MalformedPacket, "Response shorter than expected report size"};
    }

    // Error envelope: byte[0] is always 0x01, byte[2] is always 0x09 — but only
    // if we did NOT ourselves send 0x01 (GetProtocolVersion), whose genuine,
    // confirmed response also starts with 0x01, but with byte[2] == 0xFF,
    // not 0x09 (see PROTOCOL.md). This rule was derived and verified
    // experimentally byte-by-byte (a test with markers in the payload).
    const bool looksLikeErrorEnvelope =
        raw[0] == 0x01 && raw[2] == 0x09 && sentCommandByte != 0x01;

    if (looksLikeErrorEnvelope) {
        return DecodedResponse{true, std::vector<uint8_t>(raw.begin() + 1, raw.end())};
    }

    if (raw[0] != sentCommandByte) {
        return Error{ErrorCode::InvalidResponse,
                      "Response command byte does not match sent command"};
    }

    return DecodedResponse{false, std::vector<uint8_t>(raw.begin() + 1, raw.end())};
}

namespace {

// Common path for commands with no sub-fields (payload = [data...]): checks
// the error envelope and sufficient length, returns payload[0].
Result<uint8_t> decodeSingleByteReply(CommandId cmd, const std::vector<uint8_t>& raw) {
    auto decoded = decode(static_cast<uint8_t>(cmd), raw);
    if (decoded.hasError()) {
        return decoded.error();
    }
    if (decoded.value().isErrorEnvelope) {
        return Error{ErrorCode::UnsupportedCommand,
                      "Device does not implement this command (error envelope)"};
    }
    if (decoded.value().payload.empty()) {
        return Error{ErrorCode::MalformedPacket, "Response payload unexpectedly empty"};
    }
    return decoded.value().payload[0];
}

} // namespace

Result<uint8_t> decodeLayerCount(const std::vector<uint8_t>& raw) {
    return decodeSingleByteReply(CommandId::GetLayerCount, raw);
}

Result<uint8_t> decodeMacroCount(const std::vector<uint8_t>& raw) {
    return decodeSingleByteReply(CommandId::MacroGetCount, raw);
}

Result<uint8_t> decodeCustomGetValueByte(uint8_t channel, uint8_t valueId,
                                          const std::vector<uint8_t>& raw) {
    auto decoded = decode(static_cast<uint8_t>(CommandId::CustomGetValue), raw);
    if (decoded.hasError()) {
        return decoded.error();
    }
    if (decoded.value().isErrorEnvelope) {
        return Error{ErrorCode::UnsupportedCommand,
                      "Device does not implement this channel/value (error envelope)"};
    }
    const auto& payload = decoded.value().payload;
    if (payload.size() < 3) {
        return Error{ErrorCode::MalformedPacket, "CustomGetValue response too short"};
    }
    if (payload[0] != channel || payload[1] != valueId) {
        return Error{ErrorCode::InvalidResponse,
                      "CustomGetValue response does not echo requested channel/valueId"};
    }
    return payload[2];
}

Result<std::pair<uint8_t, uint8_t>> decodeCustomGetValueColor(uint8_t channel,
                                                               const std::vector<uint8_t>& raw) {
    auto decoded = decode(static_cast<uint8_t>(CommandId::CustomGetValue), raw);
    if (decoded.hasError()) {
        return decoded.error();
    }
    if (decoded.value().isErrorEnvelope) {
        return Error{ErrorCode::UnsupportedCommand,
                      "Device does not implement RGB color channel (error envelope)"};
    }
    const auto& payload = decoded.value().payload;
    if (payload.size() < 4) {
        return Error{ErrorCode::MalformedPacket, "CustomGetValue color response too short"};
    }
    if (payload[0] != channel || payload[1] != static_cast<uint8_t>(RgbMatrixValue::Color)) {
        return Error{ErrorCode::InvalidResponse,
                      "CustomGetValue response does not echo requested channel/valueId"};
    }
    return std::make_pair(payload[2], payload[3]);
}

Result<std::vector<uint8_t>> decodeBufferResponse(CommandId expectedCommand,
                                                   uint16_t expectedOffset, uint8_t expectedSize,
                                                   const std::vector<uint8_t>& raw) {
    auto decoded = decode(static_cast<uint8_t>(expectedCommand), raw);
    if (decoded.hasError()) {
        return decoded.error();
    }
    if (decoded.value().isErrorEnvelope) {
        return Error{ErrorCode::UnsupportedCommand,
                      "Device does not implement this buffer command (error envelope)"};
    }
    const auto& payload = decoded.value().payload;
    if (payload.size() < 3u + expectedSize) {
        return Error{ErrorCode::MalformedPacket, "Buffer response shorter than expected size"};
    }
    const auto echoedOffset =
        static_cast<uint16_t>((payload[0] << 8) | payload[1]);
    if (echoedOffset != expectedOffset || payload[2] != expectedSize) {
        return Error{ErrorCode::InvalidResponse,
                      "Buffer response does not echo requested offset/size"};
    }
    return std::vector<uint8_t>(payload.begin() + 3, payload.begin() + 3 + expectedSize);
}

} // namespace zuoya::core::protocol
