// Zuoya Diagnostics CLI (Phase 2/3).
//
// Purpose (see spec, section 5): a separate diagnostic/debug tool for
// investigating the real HID protocol of the Zuoya GMK104, WITHOUT any
// assumptions about the device's command format. All this tool does is
// low-level transport operations (list/open/read/write/
// feature get/set) with hex logging, as the spec requires.
//
// Built only on macOS as part of Phase 2 (uses
// zuoya::platform::macos directly). Porting the diagnostic CLI to
// Windows/Linux is deferred to Phase 12, when the
// corresponding platform implementations become available.

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "core/Logging/Logger.h"
#include "core/Transport/DeviceFilter.h"
#include "platform/macos/MacDeviceDiscovery.h"
#include "platform/macos/MacKeyboardTransport.h"

using zuoya::core::DeviceFilter;
using zuoya::core::DeviceInfo;
using zuoya::core::toHexString;
using zuoya::platform::macos::MacDeviceDiscovery;
using zuoya::platform::macos::MacKeyboardTransport;

namespace {

void printUsage(const char* argv0) {
    std::cout
        << "Zuoya Diagnostics - HID research CLI (Phase 2/3)\n\n"
        << "Usage:\n"
        << "  " << argv0 << " list [--filter <substring>]\n"
        << "  " << argv0 << " watch <index> [--duration <seconds>] [--log <path>]\n"
        << "  " << argv0 << " send <index> <hex bytes, e.g. 01 02 10 00>\n"
        << "  " << argv0 << " feature-get <index> <reportId> <size>\n"
        << "  " << argv0 << " feature-set <index> <hex bytes>\n\n"
        << "Notes:\n"
        << "  - <index> refers to the position printed by the most recent 'list' run.\n"
        << "  - This tool intentionally does NOT assume any Zuoya-specific command\n"
        << "    format - it only exposes raw transport-level HID operations, exactly\n"
        << "    as required for real protocol research (see PROTOCOL.md).\n";
}

std::optional<std::string> hexField(uint16_t value) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::setw(4) << std::setfill('0') << value;
    return oss.str();
}

std::vector<DeviceInfo> listAllDevices() {
    MacDeviceDiscovery discovery;
    auto result = discovery.listDevices();
    if (result.hasError()) {
        std::cerr << "Failed to enumerate HID devices: " << result.error().toLogString() << "\n";
        return {};
    }
    return result.value();
}

void printDeviceTable(const std::vector<DeviceInfo>& devices) {
    for (size_t i = 0; i < devices.size(); ++i) {
        const auto& d = devices[i];
        std::cout << "[" << i << "] "
                   << "VID=" << *hexField(d.vendorId) << " PID=" << *hexField(d.productId)
                   << " manufacturer=\"" << d.manufacturer << "\""
                   << " product=\"" << d.product << "\""
                   << " serial=\"" << d.serialNumber << "\""
                   << " usagePage=" << (d.usagePage ? std::to_string(*d.usagePage) : "-")
                   << " usage=" << (d.usage ? std::to_string(*d.usage) : "-")
                   << " inLen=" << (d.reportInputLength ? std::to_string(*d.reportInputLength) : "-")
                   << " outLen="
                   << (d.reportOutputLength ? std::to_string(*d.reportOutputLength) : "-")
                   << " featLen="
                   << (d.reportFeatureLength ? std::to_string(*d.reportFeatureLength) : "-")
                   << " interface=" << d.interfacePath << "\n";
    }
    if (devices.empty()) {
        std::cout << "(no HID devices found)\n";
    }
}

std::optional<std::vector<uint8_t>> parseHexBytes(const std::vector<std::string>& tokens) {
    std::vector<uint8_t> bytes;
    bytes.reserve(tokens.size());
    for (const auto& token : tokens) {
        try {
            size_t consumed = 0;
            const unsigned long value = std::stoul(token, &consumed, 16);
            if (consumed != token.size() || value > 0xFF) {
                return std::nullopt;
            }
            bytes.push_back(static_cast<uint8_t>(value));
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }
    return bytes;
}

// Opens a connection to the device by index from the most recent list().
// Returns nullptr on error (the message has already been printed to stderr).
std::unique_ptr<MacKeyboardTransport> openByIndex(const std::vector<DeviceInfo>& devices,
                                                   size_t index) {
    if (index >= devices.size()) {
        std::cerr << "Index " << index << " out of range (found " << devices.size()
                   << " devices)\n";
        return nullptr;
    }

    auto transport = std::make_unique<MacKeyboardTransport>();
    auto result = transport->open(devices[index]);
    if (result.hasError()) {
        std::cerr << "Failed to open device: " << result.error().toLogString() << "\n";
        return nullptr;
    }
    return transport;
}

// --- Commands --------------------------------------------------------------

int cmdList(int argc, char** argv) {
    DeviceFilter filter;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--filter" && i + 1 < argc) {
            filter.nameContains = argv[++i];
        }
    }

    auto devices = listAllDevices();
    if (filter.nameContains) {
        std::vector<DeviceInfo> filtered;
        for (const auto& d : devices) {
            if (filter.matches(d)) {
                filtered.push_back(d);
            }
        }
        devices = std::move(filtered);
    }

    printDeviceTable(devices);
    return 0;
}

int cmdWatch(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "watch requires <index>\n";
        return 1;
    }
    const size_t index = static_cast<size_t>(std::stoul(argv[2]));

    int durationSeconds = 30;
    std::optional<std::string> logPath;
    for (int i = 3; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--duration" && i + 1 < argc) {
            durationSeconds = std::stoi(argv[++i]);
        } else if (arg == "--log" && i + 1 < argc) {
            logPath = argv[++i];
        }
    }

    auto devices = listAllDevices();
    auto transport = openByIndex(devices, index);
    if (!transport) {
        return 1;
    }

    std::ofstream logFile;
    if (logPath) {
        logFile.open(*logPath, std::ios::out | std::ios::app);
        if (!logFile.is_open()) {
            std::cerr << "Failed to open log file: " << *logPath << "\n";
        }
    }

    std::cout << "Watching input reports for " << durationSeconds
               << "s (Ctrl+C to stop early)...\n";

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(durationSeconds);
    while (std::chrono::steady_clock::now() < deadline) {
        auto result = transport->read(std::chrono::milliseconds(500));
        if (result.hasValue()) {
            const std::string line = "[RX] " + toHexString(result.value());
            std::cout << line << "\n";
            if (logFile.is_open()) {
                logFile << line << "\n";
            }
        }
        // Timeout is expected/normal while idle - just keep polling.
    }

    if (logFile.is_open()) {
        logFile.flush();
    }
    return 0;
}

int cmdSend(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "send requires <index> <hex bytes...>\n";
        return 1;
    }
    const size_t index = static_cast<size_t>(std::stoul(argv[2]));

    std::vector<std::string> tokens;
    for (int i = 3; i < argc; ++i) {
        tokens.emplace_back(argv[i]);
    }
    auto bytes = parseHexBytes(tokens);
    if (!bytes) {
        std::cerr << "Failed to parse hex bytes\n";
        return 1;
    }

    auto devices = listAllDevices();
    auto transport = openByIndex(devices, index);
    if (!transport) {
        return 1;
    }

    std::cout << "[TX] " << toHexString(*bytes) << "\n";
    auto result = transport->write(*bytes);
    if (result.hasError()) {
        std::cerr << "Write failed: " << result.error().toLogString() << "\n";
        return 1;
    }
    std::cout << "Write succeeded.\n";
    return 0;
}

int cmdFeatureGet(int argc, char** argv) {
    if (argc < 5) {
        std::cerr << "feature-get requires <index> <reportId> <size>\n";
        return 1;
    }
    const size_t index = static_cast<size_t>(std::stoul(argv[2]));
    const auto reportId = static_cast<uint8_t>(std::stoul(argv[3], nullptr, 0));
    const auto size = static_cast<size_t>(std::stoul(argv[4]));

    auto devices = listAllDevices();
    auto transport = openByIndex(devices, index);
    if (!transport) {
        return 1;
    }

    auto result = transport->getFeatureReport(reportId, size);
    if (result.hasError()) {
        std::cerr << "getFeatureReport failed: " << result.error().toLogString() << "\n";
        return 1;
    }
    std::cout << "[RX-FEATURE] " << toHexString(result.value()) << "\n";
    return 0;
}

int cmdFeatureSet(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "feature-set requires <index> <hex bytes...>\n";
        return 1;
    }
    const size_t index = static_cast<size_t>(std::stoul(argv[2]));

    std::vector<std::string> tokens;
    for (int i = 3; i < argc; ++i) {
        tokens.emplace_back(argv[i]);
    }
    auto bytes = parseHexBytes(tokens);
    if (!bytes) {
        std::cerr << "Failed to parse hex bytes\n";
        return 1;
    }

    auto devices = listAllDevices();
    auto transport = openByIndex(devices, index);
    if (!transport) {
        return 1;
    }

    std::cout << "[TX-FEATURE] " << toHexString(*bytes) << "\n";
    auto result = transport->setFeatureReport(*bytes);
    if (result.hasError()) {
        std::cerr << "setFeatureReport failed: " << result.error().toLogString() << "\n";
        return 1;
    }
    std::cout << "setFeatureReport succeeded.\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    zuoya::core::Logger::instance().addSink(std::make_unique<zuoya::core::ConsoleLogSink>());
    zuoya::core::Logger::instance().setMinLevel(zuoya::core::LogLevel::Info);

    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    const std::string command = argv[1];
    try {
        if (command == "list") {
            return cmdList(argc, argv);
        }
        if (command == "watch") {
            return cmdWatch(argc, argv);
        }
        if (command == "send") {
            return cmdSend(argc, argv);
        }
        if (command == "feature-get") {
            return cmdFeatureGet(argc, argv);
        }
        if (command == "feature-set") {
            return cmdFeatureSet(argc, argv);
        }
        if (command == "--help" || command == "-h") {
            printUsage(argv[0]);
            return 0;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    std::cerr << "Unknown command: " << command << "\n\n";
    printUsage(argv[0]);
    return 1;
}
