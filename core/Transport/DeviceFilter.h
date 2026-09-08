#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>

#include "core/Transport/DeviceInfo.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// DeviceFilter
//
// IMPORTANT (see spec, section 48, items 1-2): as of Phase 2, the actual
// VID/PID of the Zuoya GMK104 keyboard have not yet been confirmed
// experimentally. Therefore the filter supports two independent, optional
// criteria:
//
//   1. vendorId/productId — exact match. Use ONLY after the values have
//      been confirmed via the diagnostic tool and recorded in
//      PROTOCOL.md (Phase 3).
//   2. nameContains — case-insensitive substring, searched for in
//      manufacturer OR product. A temporary, "safe" way to help the
//      user identify the device among a list of ALL HID devices,
//      without assuming anything about the protocol.
//
// An empty filter (all fields unset) matches any device.
// ---------------------------------------------------------------------------
struct DeviceFilter {
    std::optional<uint16_t> vendorId;
    std::optional<uint16_t> productId;
    std::optional<std::string> nameContains;

    // usagePage/usage — needed when a device exposes several HID
    // interfaces under one VID/PID (a confirmed case for the Zuoya
    // GMK104: 4 interfaces, of which only one is the working command
    // channel, see PROTOCOL.md, section "HID interfaces"). Without these
    // fields DeviceFilter cannot tell the needed interface apart from
    // the rest.
    std::optional<uint16_t> usagePage;
    std::optional<uint16_t> usage;

    [[nodiscard]] bool matches(const DeviceInfo& device) const {
        if (vendorId && device.vendorId != *vendorId) {
            return false;
        }
        if (productId && device.productId != *productId) {
            return false;
        }
        if (usagePage && device.usagePage != *usagePage) {
            return false;
        }
        if (usage && device.usage != *usage) {
            return false;
        }
        if (nameContains &&
            !containsIgnoreCase(device.manufacturer, *nameContains) &&
            !containsIgnoreCase(device.product, *nameContains)) {
            return false;
        }
        return true;
    }

private:
    [[nodiscard]] static bool containsIgnoreCase(const std::string& haystack,
                                                  const std::string& needle) {
        if (needle.empty()) {
            return true;
        }
        auto toLower = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(),
                            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        };
        const std::string h = toLower(haystack);
        const std::string n = toLower(needle);
        return h.find(n) != std::string::npos;
    }
};

} // namespace zuoya::core
