#pragma once

namespace zuoya::core {

// ---------------------------------------------------------------------------
// DeviceCapabilities
//
// See TZ (spec), section 12. The UI must hide any feature that is not present
// in this struct — no interface feature may be based on
// unresolved assumptions (TZ, section 48, item 13).
// ---------------------------------------------------------------------------
struct DeviceCapabilities {
    bool rgbLighting = false;
    bool perKeyLighting = false;
    bool screen = false;
    bool screenGif = false;
    bool screenCustomImage = false;
    bool macros = false;
    bool multipleLayers = false;
    bool onboardProfiles = false;
    bool batteryInfo = false;
    bool wirelessMode = false;

    // The keymap layer count and macro slot count are known
    // only when multipleLayers/macros == true respectively (0 otherwise).
    unsigned int layerCount = 0;
    unsigned int macroSlotCount = 0;

    // -------------------------------------------------------------------
    // forConfirmedZuoyaGmk104()
    //
    // Carries over the findings from real-device research (PROTOCOL.md)
    // PLUS two facts confirmed directly by the seller/manufacturer of the
    // product (not by the protocol): the presence of a TFT-LCD screen+knob and
    // tri-mode wireless connectivity (BT5.0/2.4G/Type-C). It is essential to
    // distinguish "the device is physically capable of X" from "we know how to
    // enable X via the protocol" — these are NOT the same thing (TZ, section
    // 48, item 13: the UI may only expose what actually works, not what
    // "should" work).
    //
    //   - rgbLighting=true        — PROTOCOL confirmed via round-trip
    //                               (brightness/effect/speed/color, ch=0x03)
    //   - perKeyLighting=false    — NO separate per-key color addressing was
    //                               found through this protocol
    //   - screen=true             — PHYSICALLY confirmed AND the control
    //                               protocol is confirmed (see PROTOCOL.md,
    //                               "Screen/backlight/time: the GMK87
    //                               protocol is CONFIRMED on this GMK104") —
    //                               a separate HID interface
    //                               (usagePage=0xFF1C/
    //                               usage=0x92, independent of the VIA-like
    //                               channel at 0xFF60/0x61), 64-byte packet
    //                               format. Reading the configuration and a
    //                               full read-modify-write round-trip (time
    //                               sync) were personally verified on real
    //                               hardware through DeviceManager.
    //   - screenGif/
    //     screenCustomImage=true  — the image upload protocol (READY/
    //                               FRAME_DATA) is confirmed by real
    //                               captured traffic from the official
    //                               application on this same device
    //                               (`gmk104.pcapng`) — a round-trip test
    //                               by this code itself has not been run yet
    //                               (see PROTOCOL.md, "Status: WRITE confirmed
    //                               only indirectly").
    //   - macros=true             — the macro buffer is actually readable
    //                               (id_dynamic_keymap_macro_get_buffer),
    //                               16 slots confirmed; the buffer is
    //                               currently empty (0xFF); writing was not verified
    //   - multipleLayers=true     — 4 layers confirmed
    //                               (id_dynamic_keymap_get_layer_count),
    //                               the full keymap buffer was read
    //   - onboardProfiles=false   — no separate profile mechanism (beyond
    //                               the 4 keymap layers) was found via the
    //                               protocol
    //   - batteryInfo=false       — no battery-level read command was found
    //                               through the already-confirmed channel
    //   - wirelessMode=true       — PHYSICALLY confirmed (tri-mode
    //                               BT5.0/2.4G/Type-C per the product
    //                               description). The protocol for switching/
    //                               detecting the connection mode was NOT
    //                               found (testing was only done over the
    //                               wired connection) — as with the screen,
    //                               "is capable of" != "we can control it".
    //
    // Also known (not command-level, a physical keyboard feature): a hardware
    // switch for Win/Mac modifier mode. The protocol command to read/switch
    // this mode has not been identified —
    // it is not included in capabilities until a corresponding field appears
    // and the mechanism is confirmed.
    //
    // If another device/firmware revision appears in the future,
    // revisit this after new research rather than relying on these
    // "default" values for all Zuoya-compatible keyboards.
    // -------------------------------------------------------------------
    [[nodiscard]] static DeviceCapabilities forConfirmedZuoyaGmk104() {
        DeviceCapabilities caps;
        caps.rgbLighting = true;
        caps.perKeyLighting = false;
        caps.screen = true;
        caps.screenGif = true;          // protocol confirmed — see comment above
        caps.screenCustomImage = true;  // protocol confirmed — see comment above
        caps.macros = true;
        caps.multipleLayers = true;
        caps.onboardProfiles = false;
        caps.batteryInfo = false;
        caps.wirelessMode = true;       // physically confirmed, switching protocol not found
        caps.layerCount = 4;
        caps.macroSlotCount = 16;
        return caps;
    }
};

} // namespace zuoya::core
