# ---------------------------------------------------------------------------
# platform/windows — Phase 12 scaffolding.
#
# Built only when platform/CMakeLists.txt takes the WIN32 branch.
# The implementation inside is deliberate stubs (ErrorCode::NotImplemented), see
# the comments in WindowsDeviceDiscovery.h/WindowsKeyboardTransport.h: we
# have no access to a real Windows machine, to build/verify real
# hid.dll/SetupAPI code, so we do not pretend it's ready.
#
# Once a real implementation exists, this will need to add:
#   target_link_libraries(zuoya_platform_windows PRIVATE setupapi hid)
# ---------------------------------------------------------------------------
add_library(zuoya_platform_windows STATIC
    WindowsDeviceDiscovery.cpp
    WindowsDeviceDiscovery.h
    WindowsKeyboardTransport.cpp
    WindowsKeyboardTransport.h
)

add_library(zuoya::platform_windows ALIAS zuoya_platform_windows)

target_include_directories(zuoya_platform_windows PUBLIC ${CMAKE_SOURCE_DIR})

target_link_libraries(zuoya_platform_windows
    PUBLIC
        zuoya::core
        zuoya_compiler_warnings
)

target_compile_features(zuoya_platform_windows PUBLIC cxx_std_20)
