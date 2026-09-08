# ---------------------------------------------------------------------------
# platform/
#
# zuoya::platform - the single entry point for app/ and diagnostics/: they
# link against zuoya::platform and never know which specific platform
# implementation of IKeyboardTransport/IDeviceDiscovery is used under the hood.
#
# Phase 2: the macOS branch (IOHIDManager) is implemented. Windows/Linux - Phase 12:
# see platform/windows/, platform/linux/ — a compilable scaffolding
# implementation (IKeyboardTransport/IDeviceDiscovery, ErrorCode::NotImplemented
# on every method), not working HID code: we have no access to real
# Windows/Linux machines with the device, to build and (more importantly)
# verify a real implementation — see the comments in the corresponding
# headers for a detailed plan of exactly which platform APIs
# need to be called.
# ---------------------------------------------------------------------------

add_library(zuoya_platform INTERFACE)
add_library(zuoya::platform ALIAS zuoya_platform)

target_link_libraries(zuoya_platform INTERFACE zuoya::core)

if(APPLE)
    add_subdirectory(macos)
    target_link_libraries(zuoya_platform INTERFACE zuoya::platform_macos)
elseif(WIN32)
    add_subdirectory(windows)
    target_link_libraries(zuoya_platform INTERFACE zuoya::platform_windows)
    message(STATUS "Windows platform support is scaffolding only (Phase 12) — "
                    "IKeyboardTransport/IDeviceDiscovery compile but return NotImplemented; "
                    "app will fall back to ZUOYA_USE_MOCK_DEVICE-style usage until a real "
                    "implementation is written and tested on Windows hardware.")
elseif(UNIX)
    add_subdirectory(linux)
    target_link_libraries(zuoya_platform INTERFACE zuoya::platform_linux)
    message(STATUS "Linux platform support is scaffolding only (Phase 12) — "
                    "IKeyboardTransport/IDeviceDiscovery compile but return NotImplemented; "
                    "app will fall back to ZUOYA_USE_MOCK_DEVICE-style usage until a real "
                    "implementation is written and tested on Linux hardware.")
endif()
