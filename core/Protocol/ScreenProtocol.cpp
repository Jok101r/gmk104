#include "core/Protocol/ScreenProtocol.h"

namespace zuoya::core::protocol {

namespace {

uint16_t checksum(const std::vector<uint8_t>& buf) {
    uint32_t sum = 0;
    for (size_t i = 3; i < kScreenReportSize; ++i) {
        sum += buf[i];
    }
    return static_cast<uint16_t>(sum & 0xFFFF);
}

} // namespace

Result<std::vector<uint8_t>> encodeScreenCommand(ScreenCommandId cmd,
                                                  const std::vector<uint8_t>& data, uint32_t pos) {
    if (data.size() > kMaxScreenDataChunk) {
        return Error{ErrorCode::MalformedPacket, "Screen command payload exceeds report capacity"};
    }

    std::vector<uint8_t> buf(kScreenReportSize, 0);
    buf[0] = 0x04;
    buf[3] = static_cast<uint8_t>(cmd);
    buf[4] = static_cast<uint8_t>(data.size());
    buf[5] = static_cast<uint8_t>(pos & 0xFF);
    buf[6] = static_cast<uint8_t>((pos >> 8) & 0xFF);
    buf[7] = static_cast<uint8_t>((pos >> 16) & 0xFF);
    std::copy(data.begin(), data.end(), buf.begin() + 8);

    const uint16_t chk = checksum(buf);
    buf[1] = static_cast<uint8_t>(chk & 0xFF);
    buf[2] = static_cast<uint8_t>((chk >> 8) & 0xFF);

    return buf;
}

Result<std::array<uint8_t, 4>> decodeScreenResponse(ScreenCommandId expectedCmd,
                                                     const std::vector<uint8_t>& raw) {
    if (raw.size() < kScreenResponseSize) {
        return Error{ErrorCode::MalformedPacket, "Screen response shorter than expected report size"};
    }
    if (raw[3] != static_cast<uint8_t>(expectedCmd)) {
        return Error{ErrorCode::InvalidResponse,
                      "Screen response command byte does not match sent command"};
    }
    std::array<uint8_t, 4> data{};
    std::copy(raw.begin() + 4, raw.begin() + 8, data.begin());
    return data;
}

Result<ScreenConfig> ScreenConfig::fromBytes(std::vector<uint8_t> bytes) {
    if (bytes.size() != kScreenConfigSize) {
        return Error{ErrorCode::MalformedPacket, "Screen config must be exactly 48 bytes"};
    }
    return ScreenConfig(std::move(bytes));
}

ScreenConfig::Time ScreenConfig::time() const {
    Time t;
    t.second = fromBcd(raw_[35]);
    t.minute = fromBcd(raw_[36]);
    t.hour = fromBcd(raw_[37]);
    t.dayOfWeek = raw_[38];
    t.date = fromBcd(raw_[39]);
    t.month = fromBcd(raw_[40]);
    t.year = 2000 + fromBcd(raw_[41]);
    return t;
}

void ScreenConfig::setTime(const Time& t) {
    raw_[35] = toBcd(t.second);
    raw_[36] = toBcd(t.minute);
    raw_[37] = toBcd(t.hour);
    raw_[38] = static_cast<uint8_t>(t.dayOfWeek);
    raw_[39] = toBcd(t.date);
    raw_[40] = toBcd(t.month);
    raw_[41] = toBcd(t.year % 100);
}

} // namespace zuoya::core::protocol
