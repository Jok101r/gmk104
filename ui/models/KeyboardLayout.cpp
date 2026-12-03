#include "ui/models/KeyboardLayout.h"

namespace zuoya::ui {

namespace {

KeyDefinition key(std::string id, std::string label, float x, float y, float w, float h,
                   int visualRow, int visualColumn, std::optional<uint16_t> offset) {
    KeyDefinition k;
    k.id = std::move(id);
    k.label = std::move(label);
    k.x = x;
    k.y = y;
    k.width = w;
    k.height = h;
    k.visualRow = visualRow;
    k.visualColumn = visualColumn;
    k.layerBufferOffset = offset;
    return k;
}

// -----------------------------------------------------------------------
// Building the table. Source of the offsets — PROTOCOL.md, section
// "Key layout" (direct read of Layer 0 via id_dynamic_keymap_
// get_buffer). Geometry — standard ANSI full-size layout (units:
// 1.0 = width of a regular alphanumeric key).
//
// Positions with an ambiguous/unconfirmed offset (several
// quantum-keycode keys in the bottom-right cluster, plus Esc — see
// the comment at KeyDefinition::layerBufferOffset in the header) get
// offset=std::nullopt: shown in the UI for layout completeness, but not
// available for reading/writing until the offset is confirmed separately.
//
// Cross-checked against a real photo of the user's keyboard (Mac
// keycap layout) — confirmed:
//   - "M1"/"M2" (offset 6/8) are physically labeled F3/F4, but the user
//     confirmed that macros are CURRENTLY bound there — kept as
//     M1/M2 (reflects the current functional assignment, not the keycap print).
//   - "Esc" (offset not confirmed) is physically a key with the Apple logo;
//     per the user this is just keycap decoration, the label
//     "Esc" is left as-is.
//   - To the right of F12 on this keyboard there are 3 "easter egg" keys
//     (Mac/iPod/"hello", in the spirit of classic Apple products) — per
//     the user these are PrintScreen/ScrollLock/Pause respectively (as
//     done on many keyboards). PrintScreen (offset 26) had already been
//     independently confirmed by decoding a real dump; ScrollLock
//     (offset 210) — found independently earlier, while investigating RGB
//     Hotkeys (see PROTOCOL.md) — both match the user's claim,
//     which mutually confirms them. Pause is at offset 212: it reports
//     RGB_MOD on layer 0 and KC_PAUSE on layers 1–3. There is also a
//     "Mute" key (offset 28, independently confirmed by decoding the
//     byte) — its correspondence to any specific visible icon key
//     is not established, shown as a separate position.
//   - To the right of these keys, on the real keyboard, there is an LCD
//     screen, indicators, and a rotary knob (encoder) — these are NOT
//     keys (they don't participate in the layout buffer) and are not
//     represented here as KeyDefinition; a purely visual block for them
//     is drawn separately in VirtualKeyboard.qml.
// -----------------------------------------------------------------------
std::vector<KeyDefinition> buildLayout() {
    std::vector<KeyDefinition> keys;
    keys.reserve(110);

    int row = 0;
    int col = 0;

    // --- Row 0: Esc + F-row + 2 macro keys (in place of F3/F4) + PrtSc/Mute
    // Gap after Esc increased from 0.25 to 1.0 unit — in the user's photo
    // the key with the Apple logo is physically noticeably separated from F1-F4, not
    // nearly flush as it was before.
    keys.push_back(key("ESC", "Esc", 0.0F, 0.0F, 1.0F, 1.0F, row, col++, std::nullopt));
    keys.push_back(key("F1", "F1", 2.0F, 0.0F, 1.0F, 1.0F, row, col++, 2));
    keys.push_back(key("F2", "F2", 3.0F, 0.0F, 1.0F, 1.0F, row, col++, 4));
    keys.push_back(key("M1", "M1", 4.0F, 0.0F, 1.0F, 1.0F, row, col++, 6));
    keys.push_back(key("M2", "M2", 5.0F, 0.0F, 1.0F, 1.0F, row, col++, 8));
    keys.push_back(key("F5", "F5", 6.5F, 0.0F, 1.0F, 1.0F, row, col++, 10));
    keys.push_back(key("F6", "F6", 7.5F, 0.0F, 1.0F, 1.0F, row, col++, 12));
    keys.push_back(key("F7", "F7", 8.5F, 0.0F, 1.0F, 1.0F, row, col++, 14));
    keys.push_back(key("F8", "F8", 9.5F, 0.0F, 1.0F, 1.0F, row, col++, 16));
    keys.push_back(key("F9", "F9", 11.0F, 0.0F, 1.0F, 1.0F, row, col++, 18));
    keys.push_back(key("F10", "F10", 12.0F, 0.0F, 1.0F, 1.0F, row, col++, 20));
    keys.push_back(key("F11", "F11", 13.0F, 0.0F, 1.0F, 1.0F, row, col++, 22));
    keys.push_back(key("F12", "F12", 14.0F, 0.0F, 1.0F, 1.0F, row, col++, 24));
    // Exactly 3 "easter egg" keys here (cross-checked against the user's photo) —
    // PrtSc/ScrLk/Pause. The user clarified the exact column mapping:
    // PrtSc sits EXACTLY above Insert (offset 214, x=16 in Row 1) — which means
    // ScrLk/Pause sit above Home(17)/PageUp(18), the same triple right below
    // them. "Mute" (offset 28, confirmed by decoding the byte — see
    // PROTOCOL.md) is NOT added here: it has no confirmed visible
    // position on this keyboard (the photo shows exactly 3 keys in this
    // corner, not 4) — the fact that "offset 28 = AudioMute" remains
    // documented in PROTOCOL.md, it's just not tied to any
    // visible key in this model yet.
    keys.push_back(key("PRTSC", "PrtSc", 16.0F, 0.0F, 1.0F, 1.0F, row, col++, 26));
    keys.push_back(key("SCRLK", "ScrLk", 17.0F, 0.0F, 1.0F, 1.0F, row, col++, 210));
    keys.push_back(key("PAUSE", "Pause", 18.0F, 0.0F, 1.0F, 1.0F, row, col++, 212));
    // 2 more keys to the left of the screen (confirmed by the user from the photo —
    // they exist on the real device, initially mistaken for
    // indicators/decoration). Purpose unknown — offset not confirmed.
    // Positioned ONE ABOVE THE OTHER (one column, half-height each).
    keys.push_back(key("SCREENBTN1", "?", 19.5F, 0.0F, 1.0F, 0.48F, row, col++, std::nullopt));
    keys.push_back(key("SCREENBTN2", "?", 19.5F, 0.52F, 1.0F, 0.48F, row, col++, std::nullopt));

    // --- Row 1: number row + Grave + Backspace + Insert/Home/PageUp + NumLock block
    row = 1;
    col = 0;
    const float y1 = 1.5F;
    keys.push_back(key("GRAVE", "`", 0.0F, y1, 1.0F, 1.0F, row, col++, 30));
    keys.push_back(key("1", "1", 1.0F, y1, 1.0F, 1.0F, row, col++, 32));
    keys.push_back(key("2", "2", 2.0F, y1, 1.0F, 1.0F, row, col++, 34));
    keys.push_back(key("3", "3", 3.0F, y1, 1.0F, 1.0F, row, col++, 36));
    keys.push_back(key("4", "4", 4.0F, y1, 1.0F, 1.0F, row, col++, 38));
    keys.push_back(key("5", "5", 5.0F, y1, 1.0F, 1.0F, row, col++, 40));
    keys.push_back(key("6", "6", 6.0F, y1, 1.0F, 1.0F, row, col++, 42));
    keys.push_back(key("7", "7", 7.0F, y1, 1.0F, 1.0F, row, col++, 44));
    keys.push_back(key("8", "8", 8.0F, y1, 1.0F, 1.0F, row, col++, 46));
    keys.push_back(key("9", "9", 9.0F, y1, 1.0F, 1.0F, row, col++, 48));
    keys.push_back(key("0", "0", 10.0F, y1, 1.0F, 1.0F, row, col++, 50));
    keys.push_back(key("MINUS", "-", 11.0F, y1, 1.0F, 1.0F, row, col++, 52));
    keys.push_back(key("EQUAL", "=", 12.0F, y1, 1.0F, 1.0F, row, col++, 54));
    keys.push_back(key("BACKSPACE", "Backspace", 13.0F, y1, 2.0F, 1.0F, row, col++, 56));
    keys.push_back(key("INSERT", "Ins", 16.0F, y1, 1.0F, 1.0F, row, col++, 214));
    keys.push_back(key("HOME", "Home", 17.0F, y1, 1.0F, 1.0F, row, col++, 216));
    keys.push_back(key("PAGEUP", "PgUp", 18.0F, y1, 1.0F, 1.0F, row, col++, 222));
    keys.push_back(key("NUMLOCK", "Num", 20.0F, y1, 1.0F, 1.0F, row, col++, 180));
    keys.push_back(key("KP_SLASH", "/", 21.0F, y1, 1.0F, 1.0F, row, col++, 182));
    keys.push_back(key("KP_ASTERISK", "*", 22.0F, y1, 1.0F, 1.0F, row, col++, 184));
    keys.push_back(key("KP_MINUS", "-", 23.0F, y1, 1.0F, 1.0F, row, col++, 186));

    // --- Row 2: QWERTY + Delete/End/PageDown + 7/8/9/+
    row = 2;
    col = 0;
    const float y2 = 2.5F;
    keys.push_back(key("TAB", "Tab", 0.0F, y2, 1.5F, 1.0F, row, col++, 60));
    keys.push_back(key("Q", "Q", 1.5F, y2, 1.0F, 1.0F, row, col++, 62));
    keys.push_back(key("W", "W", 2.5F, y2, 1.0F, 1.0F, row, col++, 64));
    keys.push_back(key("E", "E", 3.5F, y2, 1.0F, 1.0F, row, col++, 66));
    keys.push_back(key("R", "R", 4.5F, y2, 1.0F, 1.0F, row, col++, 68));
    keys.push_back(key("T", "T", 5.5F, y2, 1.0F, 1.0F, row, col++, 70));
    keys.push_back(key("Y", "Y", 6.5F, y2, 1.0F, 1.0F, row, col++, 72));
    keys.push_back(key("U", "U", 7.5F, y2, 1.0F, 1.0F, row, col++, 74));
    keys.push_back(key("I", "I", 8.5F, y2, 1.0F, 1.0F, row, col++, 76));
    keys.push_back(key("O", "O", 9.5F, y2, 1.0F, 1.0F, row, col++, 78));
    keys.push_back(key("P", "P", 10.5F, y2, 1.0F, 1.0F, row, col++, 80));
    keys.push_back(key("LBRACKET", "[", 11.5F, y2, 1.0F, 1.0F, row, col++, 82));
    keys.push_back(key("RBRACKET", "]", 12.5F, y2, 1.0F, 1.0F, row, col++, 84));
    keys.push_back(key("BACKSLASH", "\\", 13.5F, y2, 1.5F, 1.0F, row, col++, 86));
    keys.push_back(key("DELETE", "Del", 16.0F, y2, 1.0F, 1.0F, row, col++, 218));
    keys.push_back(key("END", "End", 17.0F, y2, 1.0F, 1.0F, row, col++, 220));
    keys.push_back(key("PAGEDOWN", "PgDn", 18.0F, y2, 1.0F, 1.0F, row, col++, 224));
    keys.push_back(key("KP_7", "7", 20.0F, y2, 1.0F, 1.0F, row, col++, 188));
    keys.push_back(key("KP_8", "8", 21.0F, y2, 1.0F, 1.0F, row, col++, 190));
    keys.push_back(key("KP_9", "9", 22.0F, y2, 1.0F, 1.0F, row, col++, 192));
    keys.push_back(key("KP_PLUS", "+", 23.0F, y2, 1.0F, 2.0F, row, col++, 200));

    // --- Row 3: home row + 4/5/6
    row = 3;
    col = 0;
    const float y3 = 3.5F;
    keys.push_back(key("CAPSLOCK", "Caps Lock", 0.0F, y3, 1.75F, 1.0F, row, col++, 90));
    keys.push_back(key("A", "A", 1.75F, y3, 1.0F, 1.0F, row, col++, 92));
    keys.push_back(key("S", "S", 2.75F, y3, 1.0F, 1.0F, row, col++, 94));
    keys.push_back(key("D", "D", 3.75F, y3, 1.0F, 1.0F, row, col++, 96));
    keys.push_back(key("F", "F", 4.75F, y3, 1.0F, 1.0F, row, col++, 98));
    keys.push_back(key("G", "G", 5.75F, y3, 1.0F, 1.0F, row, col++, 100));
    keys.push_back(key("H", "H", 6.75F, y3, 1.0F, 1.0F, row, col++, 102));
    keys.push_back(key("J", "J", 7.75F, y3, 1.0F, 1.0F, row, col++, 104));
    keys.push_back(key("K", "K", 8.75F, y3, 1.0F, 1.0F, row, col++, 106));
    keys.push_back(key("L", "L", 9.75F, y3, 1.0F, 1.0F, row, col++, 108));
    keys.push_back(key("SEMICOLON", ";", 10.75F, y3, 1.0F, 1.0F, row, col++, 110));
    keys.push_back(key("QUOTE", "'", 11.75F, y3, 1.0F, 1.0F, row, col++, 112));
    keys.push_back(key("ENTER", "Enter", 12.75F, y3, 2.25F, 1.0F, row, col++, 116));
    keys.push_back(key("KP_4", "4", 20.0F, y3, 1.0F, 1.0F, row, col++, 194));
    keys.push_back(key("KP_5", "5", 21.0F, y3, 1.0F, 1.0F, row, col++, 196));
    keys.push_back(key("KP_6", "6", 22.0F, y3, 1.0F, 1.0F, row, col++, 198));

    // --- Row 4: bottom letter row + Up arrow + 1/2/3/KPEnter
    row = 4;
    col = 0;
    const float y4 = 4.5F;
    keys.push_back(key("LSHIFT", "Shift", 0.0F, y4, 2.25F, 1.0F, row, col++, 120));
    keys.push_back(key("Z", "Z", 2.25F, y4, 1.0F, 1.0F, row, col++, 124));
    keys.push_back(key("X", "X", 3.25F, y4, 1.0F, 1.0F, row, col++, 126));
    keys.push_back(key("C", "C", 4.25F, y4, 1.0F, 1.0F, row, col++, 128));
    keys.push_back(key("V", "V", 5.25F, y4, 1.0F, 1.0F, row, col++, 130));
    keys.push_back(key("B", "B", 6.25F, y4, 1.0F, 1.0F, row, col++, 132));
    keys.push_back(key("N", "N", 7.25F, y4, 1.0F, 1.0F, row, col++, 134));
    keys.push_back(key("M", "M", 8.25F, y4, 1.0F, 1.0F, row, col++, 136));
    keys.push_back(key("COMMA", ",", 9.25F, y4, 1.0F, 1.0F, row, col++, 138));
    keys.push_back(key("DOT", ".", 10.25F, y4, 1.0F, 1.0F, row, col++, 140));
    keys.push_back(key("SLASH", "/", 11.25F, y4, 1.0F, 1.0F, row, col++, 142));
    keys.push_back(key("RSHIFT", "Shift", 12.25F, y4, 2.75F, 1.0F, row, col++, 146));
    keys.push_back(key("UP", "↑", 17.0F, y4, 1.0F, 1.0F, row, col++, 226));
    keys.push_back(key("KP_1", "1", 20.0F, y4, 1.0F, 1.0F, row, col++, 228));
    keys.push_back(key("KP_2", "2", 21.0F, y4, 1.0F, 1.0F, row, col++, 202));
    keys.push_back(key("KP_3", "3", 22.0F, y4, 1.0F, 1.0F, row, col++, 204));
    keys.push_back(key("KP_ENTER", "Enter", 23.0F, y4, 1.0F, 2.0F, row, col++, 236));

    // --- Row 5: bottom modifier row + arrows + 0/.
    row = 5;
    col = 0;
    const float y5 = 5.5F;
    keys.push_back(key("LCTRL", "Ctrl", 0.0F, y5, 1.25F, 1.0F, row, col++, 150));
    keys.push_back(key("LGUI", "Win", 1.25F, y5, 1.25F, 1.0F, row, col++, 152));
    keys.push_back(key("LALT", "Alt", 2.5F, y5, 1.25F, 1.0F, row, col++, 154));
    keys.push_back(key("SPACE", "", 3.75F, y5, 6.25F, 1.0F, row, col++, 160));
    keys.push_back(key("RALT", "Alt", 10.0F, y5, 1.25F, 1.0F, row, col++, 168));
    // Offsets 158/162/164/166/170 correspond to several quantum/
    // ambiguous codes (see PROTOCOL.md) — shown as Fn/Menu without
    // a tie to a specific offset, until the semantics are confirmed.
    keys.push_back(key("FN", "Fn", 11.25F, y5, 1.25F, 1.0F, row, col++, std::nullopt));
    keys.push_back(key("MENU", "Menu", 12.5F, y5, 1.25F, 1.0F, row, col++, std::nullopt));
    keys.push_back(key("RCTRL", "Ctrl", 13.75F, y5, 1.25F, 1.0F, row, col++, 174));
    keys.push_back(key("LEFT", "←", 16.0F, y5, 1.0F, 1.0F, row, col++, 176));
    keys.push_back(key("DOWN", "↓", 17.0F, y5, 1.0F, 1.0F, row, col++, 230));
    keys.push_back(key("RIGHT", "→", 18.0F, y5, 1.0F, 1.0F, row, col++, 232));
    keys.push_back(key("KP_0", "0", 20.0F, y5, 2.0F, 1.0F, row, col++, 206));
    keys.push_back(key("KP_DOT", ".", 22.0F, y5, 1.0F, 1.0F, row, col++, 234));

    return keys;
}

} // namespace

const std::vector<KeyDefinition>& confirmedZuoyaGmk104Layout() {
    static const std::vector<KeyDefinition> layout = buildLayout();
    return layout;
}

} // namespace zuoya::ui
