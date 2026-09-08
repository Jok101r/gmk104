#include "core/Protocol/MacroCodec.h"

namespace zuoya::core::protocol {

namespace {

constexpr uint8_t kSsPrefix = 0x01;
constexpr uint8_t kSsTap = 0x01;
constexpr uint8_t kSsDown = 0x02;
constexpr uint8_t kSsUp = 0x03;
constexpr uint8_t kSsDelay = 0x04;
constexpr uint8_t kDelayTerminator = '|';
constexpr uint8_t kMacroTerminator = 0x00;

[[nodiscard]] bool isPrintableAscii(char c) {
    const auto b = static_cast<uint8_t>(c);
    return b >= 0x20 && b <= 0x7E;
}

} // namespace

Result<std::vector<uint8_t>> encodeMacroActions(const std::vector<MacroAction>& actions) {
    std::vector<uint8_t> out;
    for (const auto& action : actions) {
        switch (action.type) {
            case MacroActionType::Tap:
            case MacroActionType::Down:
            case MacroActionType::Up: {
                if (action.keycode == 0x00 || action.keycode == kSsPrefix) {
                    return Error{ErrorCode::MalformedPacket,
                                 "macro keycode 0x00/0x01 is reserved and cannot be encoded"};
                }
                out.push_back(kSsPrefix);
                out.push_back(action.type == MacroActionType::Tap    ? kSsTap
                               : action.type == MacroActionType::Down ? kSsDown
                                                                       : kSsUp);
                out.push_back(action.keycode);
                break;
            }
            case MacroActionType::Delay: {
                out.push_back(kSsPrefix);
                out.push_back(kSsDelay);
                const std::string digits = std::to_string(action.delayMs);
                for (char c : digits) out.push_back(static_cast<uint8_t>(c));
                out.push_back(kDelayTerminator);
                break;
            }
            case MacroActionType::Text: {
                for (char c : action.text) {
                    if (!isPrintableAscii(c)) {
                        return Error{ErrorCode::MalformedPacket,
                                     "macro text contains a non-printable-ASCII character"};
                    }
                    out.push_back(static_cast<uint8_t>(c));
                }
                break;
            }
        }
    }
    return out;
}

std::vector<MacroAction> decodeMacroActions(const std::vector<uint8_t>& bytes) {
    std::vector<MacroAction> actions;
    std::string pendingText;

    auto flushText = [&]() {
        if (!pendingText.empty()) {
            actions.push_back(MacroAction::makeText(pendingText));
            pendingText.clear();
        }
    };

    size_t i = 0;
    while (i < bytes.size()) {
        if (bytes[i] != kSsPrefix) {
            pendingText.push_back(static_cast<char>(bytes[i]));
            ++i;
            continue;
        }

        // Found the special-code prefix byte — but if this is the last byte or
        // the next subtype/argument is missing, parsing further cannot be
        // done reliably (see the class comment in MacroCodec.h) —
        // stop here instead of guessing.
        if (i + 1 >= bytes.size()) break;
        const uint8_t subtype = bytes[i + 1];

        if (subtype == kSsTap || subtype == kSsDown || subtype == kSsUp) {
            if (i + 2 >= bytes.size()) break; // no keycode byte
            flushText();
            const uint8_t keycode = bytes[i + 2];
            actions.push_back(subtype == kSsTap    ? MacroAction::makeTap(keycode)
                               : subtype == kSsDown ? MacroAction::makeDown(keycode)
                                                     : MacroAction::makeUp(keycode));
            i += 3;
        } else if (subtype == kSsDelay) {
            size_t j = i + 2;
            std::string digits;
            while (j < bytes.size() && bytes[j] != kDelayTerminator) {
                if (bytes[j] < '0' || bytes[j] > '9') {
                    // Not a digit before the '|' terminator — not a format we
                    // can reliably parse. Stop here.
                    j = bytes.size() + 1; // "not found" signal
                    break;
                }
                digits.push_back(static_cast<char>(bytes[j]));
                ++j;
            }
            if (j >= bytes.size() || digits.empty()) break; // '|' terminator not found
            flushText();
            actions.push_back(MacroAction::makeDelay(static_cast<uint32_t>(std::stoul(digits))));
            i = j + 1;
        } else {
            // Unknown subtype — outside the confirmed set (1-4).
            // Stop here rather than guess.
            break;
        }
    }
    flushText();
    return actions;
}

Result<std::array<uint8_t, kMacroBufferSize>> encodeMacroBuffer(
    const std::array<std::vector<MacroAction>, kMacroSlotCount>& slots) {
    std::array<uint8_t, kMacroBufferSize> buffer{};
    buffer.fill(kMacroTerminator);

    size_t pos = 0;
    for (const auto& slot : slots) {
        auto encoded = encodeMacroActions(slot);
        if (encoded.hasError()) return encoded.error();

        const size_t needed = encoded.value().size() + 1; // +1 terminator
        if (pos + needed > kMacroBufferSize) {
            return Error{ErrorCode::MalformedPacket,
                         "encoded macros exceed the 512-byte device macro buffer"};
        }
        std::copy(encoded.value().begin(), encoded.value().end(), buffer.begin() + static_cast<long>(pos));
        pos += encoded.value().size();
        buffer[pos] = kMacroTerminator;
        pos += 1;
    }
    return buffer;
}

std::array<std::vector<MacroAction>, kMacroSlotCount> decodeMacroBuffer(
    const std::array<uint8_t, kMacroBufferSize>& buffer) {
    std::array<std::vector<MacroAction>, kMacroSlotCount> slots{};

    size_t segmentStart = 0;
    int slot = 0;
    for (size_t i = 0; i < buffer.size() && slot < kMacroSlotCount; ++i) {
        if (buffer[i] == kMacroTerminator) {
            std::vector<uint8_t> segment(buffer.begin() + static_cast<long>(segmentStart),
                                          buffer.begin() + static_cast<long>(i));
            slots[static_cast<size_t>(slot)] = decodeMacroActions(segment);
            ++slot;
            segmentStart = i + 1;
        }
    }
    // Slots for which no terminator was found (buffer erased/corrupted)
    // remain empty by default — see the class comment.
    return slots;
}

} // namespace zuoya::core::protocol
