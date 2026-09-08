#include "core/Protocol/QmkKeycodes.h"

#include <algorithm>

namespace zuoya::core::protocol {

namespace {

std::vector<KeycodeInfo> buildCatalog() {
    std::vector<KeycodeInfo> table;
    auto add = [&table](uint16_t code, std::string name, std::string label, KeyCategory cat) {
        table.push_back(KeycodeInfo{code, std::move(name), std::move(label), cat});
    };

    // --- Letters -----------------------------------------------------------
    const char* letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    for (int i = 0; i < 26; ++i) {
        const uint16_t code = static_cast<uint16_t>(0x04 + i);
        const std::string ch(1, letters[i]);
        add(code, "KC_" + ch, ch, KeyCategory::Standard);
    }

    // --- Digits (HID order: 1..9,0) ----------------------------------------
    const char* digitLabels[10] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int i = 0; i < 10; ++i) {
        const uint16_t code = static_cast<uint16_t>(0x1E + i);
        add(code, std::string("KC_") + digitLabels[i], digitLabels[i], KeyCategory::Standard);
    }

    add(0x28, "KC_ENTER", "Enter", KeyCategory::Standard);
    add(0x29, "KC_ESCAPE", "Esc", KeyCategory::Standard);
    add(0x2A, "KC_BSPACE", "Backspace", KeyCategory::Standard);
    add(0x2B, "KC_TAB", "Tab", KeyCategory::Standard);
    add(0x2C, "KC_SPACE", "Space", KeyCategory::Standard);
    add(0x2D, "KC_MINUS", "-", KeyCategory::Standard);
    add(0x2E, "KC_EQUAL", "=", KeyCategory::Standard);
    add(0x2F, "KC_LBRACKET", "[", KeyCategory::Standard);
    add(0x30, "KC_RBRACKET", "]", KeyCategory::Standard);
    add(0x31, "KC_BSLASH", "\\", KeyCategory::Standard);
    add(0x33, "KC_SCOLON", ";", KeyCategory::Standard);
    add(0x34, "KC_QUOTE", "'", KeyCategory::Standard);
    add(0x35, "KC_GRAVE", "`", KeyCategory::Standard);
    add(0x36, "KC_COMMA", ",", KeyCategory::Standard);
    add(0x37, "KC_DOT", ".", KeyCategory::Standard);
    add(0x38, "KC_SLASH", "/", KeyCategory::Standard);
    add(0x39, "KC_CAPSLOCK", "Caps Lock", KeyCategory::System);

    for (int i = 0; i < 12; ++i) {
        const uint16_t code = static_cast<uint16_t>(0x3A + i);
        const std::string label = "F" + std::to_string(i + 1);
        add(code, "KC_" + label, label, KeyCategory::Standard);
    }

    add(0x46, "KC_PSCREEN", "Print Screen", KeyCategory::System);
    add(0x47, "KC_SCROLLLOCK", "Scroll Lock", KeyCategory::System);
    add(0x48, "KC_PAUSE", "Pause", KeyCategory::System);
    add(0x49, "KC_INSERT", "Insert", KeyCategory::System);
    add(0x4A, "KC_HOME", "Home", KeyCategory::System);
    add(0x4B, "KC_PGUP", "Page Up", KeyCategory::System);
    add(0x4C, "KC_DELETE", "Delete", KeyCategory::System);
    add(0x4D, "KC_END", "End", KeyCategory::System);
    add(0x4E, "KC_PGDOWN", "Page Down", KeyCategory::System);
    add(0x4F, "KC_RIGHT", "→", KeyCategory::System);
    add(0x50, "KC_LEFT", "←", KeyCategory::System);
    add(0x51, "KC_DOWN", "↓", KeyCategory::System);
    add(0x52, "KC_UP", "↑", KeyCategory::System);

    // --- Numpad ------------------------------------------------------------
    add(0x53, "KC_NUMLOCK", "Num Lock", KeyCategory::Numpad);
    add(0x54, "KC_KP_SLASH", "Num /", KeyCategory::Numpad);
    add(0x55, "KC_KP_ASTERISK", "Num *", KeyCategory::Numpad);
    add(0x56, "KC_KP_MINUS", "Num -", KeyCategory::Numpad);
    add(0x57, "KC_KP_PLUS", "Num +", KeyCategory::Numpad);
    add(0x58, "KC_KP_ENTER", "Num Enter", KeyCategory::Numpad);
    add(0x59, "KC_KP_1", "Num 1", KeyCategory::Numpad);
    add(0x5A, "KC_KP_2", "Num 2", KeyCategory::Numpad);
    add(0x5B, "KC_KP_3", "Num 3", KeyCategory::Numpad);
    add(0x5C, "KC_KP_4", "Num 4", KeyCategory::Numpad);
    add(0x5D, "KC_KP_5", "Num 5", KeyCategory::Numpad);
    add(0x5E, "KC_KP_6", "Num 6", KeyCategory::Numpad);
    add(0x5F, "KC_KP_7", "Num 7", KeyCategory::Numpad);
    add(0x60, "KC_KP_8", "Num 8", KeyCategory::Numpad);
    add(0x61, "KC_KP_9", "Num 9", KeyCategory::Numpad);
    add(0x62, "KC_KP_0", "Num 0", KeyCategory::Numpad);
    add(0x63, "KC_KP_DOT", "Num .", KeyCategory::Numpad);
    add(0x64, "KC_NUBS", "\\ (ISO)", KeyCategory::Standard);
    add(0x65, "KC_APPLICATION", "Menu", KeyCategory::System);

    // --- Modifiers -----------------------------------------------------------
    add(0xE0, "KC_LCTRL", "Left Ctrl", KeyCategory::Modifier);
    add(0xE1, "KC_LSHIFT", "Left Shift", KeyCategory::Modifier);
    add(0xE2, "KC_LALT", "Left Alt", KeyCategory::Modifier);
    add(0xE3, "KC_LGUI", "Left Win/Cmd", KeyCategory::Modifier);
    add(0xE4, "KC_RCTRL", "Right Ctrl", KeyCategory::Modifier);
    add(0xE5, "KC_RSHIFT", "Right Shift", KeyCategory::Modifier);
    add(0xE6, "KC_RALT", "Right Alt", KeyCategory::Modifier);
    add(0xE7, "KC_RGUI", "Right Win/Cmd", KeyCategory::Modifier);

    // --- Media/system (see PROTOCOL.md — confirmed by decoding the real
    // layout: the positions of these codes physically match the expected
    // media row) ----------------------------------------------------------
    add(0xA8, "KC_MUTE", "Mute", KeyCategory::Media);
    add(0xA9, "KC_VOLUP", "Volume Up", KeyCategory::Media);
    add(0xAA, "KC_VOLDOWN", "Volume Down", KeyCategory::Media);
    add(0xAB, "KC_MNEXT", "Next Track", KeyCategory::Media);
    add(0xAC, "KC_MPRV", "Previous Track", KeyCategory::Media);
    add(0xAE, "KC_MPLY", "Play / Pause", KeyCategory::Media);
    add(0xB1, "KC_MAIL", "Mail", KeyCategory::Media);
    add(0xB2, "KC_CALC", "Calculator", KeyCategory::Media);
    add(0xB4, "KC_WSCH", "Web Search", KeyCategory::Media);
    add(0xB5, "KC_WHOM", "Web Home", KeyCategory::Media);

    return table;
}

// See the comment on rgbControlKeycodeCatalog() in the header — sources and
// confirmation level for each value.
std::vector<KeycodeInfo> buildRgbControlCatalog() {
    std::vector<KeycodeInfo> table;
    auto add = [&table](uint16_t code, std::string name, std::string label) {
        table.push_back(KeycodeInfo{code, std::move(name), std::move(label), KeyCategory::RgbControl});
    };

    // Confirmed by BOTH sources (real device dump + QMK).
    add(0x7820, "RGB_TOG", "Underglow On/Off");
    add(0x7821, "RGB_MOD", "Underglow Mode +");
    add(0x7829, "RGB_SPI", "Underglow Speed +");
    add(0x782A, "RGB_SPD", "Underglow Speed -");

    // From the QMK source only (the same table that gave the 4/4 match
    // above) — see the caveat in the header.
    add(0x7822, "RGB_RMOD", "Underglow Mode -");
    add(0x7823, "RGB_HUI", "Underglow Hue +");
    add(0x7824, "RGB_HUD", "Underglow Hue -");
    add(0x7825, "RGB_SAI", "Underglow Saturation +");
    add(0x7826, "RGB_SAD", "Underglow Saturation -");
    add(0x7827, "RGB_VAI", "Underglow Brightness +");
    add(0x7828, "RGB_VAD", "Underglow Brightness -");

    return table;
}

// See the comment on macroKeycodeCatalog() in the header — base is 0x7702
// (NOT 0x7700), confirmed by a live playback test on real hardware.
std::vector<KeycodeInfo> buildMacroCatalog() {
    std::vector<KeycodeInfo> table;
    table.reserve(16);
    for (int i = 0; i < 16; ++i) {
        const uint16_t code = static_cast<uint16_t>(0x7702 + i);
        table.push_back(KeycodeInfo{code, "QK_MACRO" + std::to_string(i),
                                     "Macro " + std::to_string(i + 1), KeyCategory::Macro});
    }
    return table;
}

} // namespace

const std::vector<KeycodeInfo>& confirmedKeycodeCatalog() {
    static const std::vector<KeycodeInfo> catalog = buildCatalog();
    return catalog;
}

const std::vector<KeycodeInfo>& rgbControlKeycodeCatalog() {
    static const std::vector<KeycodeInfo> catalog = buildRgbControlCatalog();
    return catalog;
}

const std::vector<KeycodeInfo>& macroKeycodeCatalog() {
    static const std::vector<KeycodeInfo> catalog = buildMacroCatalog();
    return catalog;
}

std::optional<KeycodeInfo> findKeycode(uint16_t code) {
    auto search = [code](const std::vector<KeycodeInfo>& catalog) -> std::optional<KeycodeInfo> {
        auto it = std::find_if(catalog.begin(), catalog.end(),
                                [code](const KeycodeInfo& info) { return info.code == code; });
        return it == catalog.end() ? std::nullopt : std::optional<KeycodeInfo>(*it);
    };
    if (auto found = search(confirmedKeycodeCatalog())) return found;
    if (auto found = search(rgbControlKeycodeCatalog())) return found;
    return search(macroKeycodeCatalog());
}

} // namespace zuoya::core::protocol
