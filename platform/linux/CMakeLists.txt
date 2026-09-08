# ---------------------------------------------------------------------------
# platform/linux — Phase 12 scaffolding.
#
# Built only when platform/CMakeLists.txt takes the
# UNIX AND NOT APPLE branch. The implementation inside is deliberate stubs
# (ErrorCode::NotImplemented), see the comments in LinuxDeviceDiscovery.h/
# LinuxKeyboardTransport.h: no access to a real Linux machine with the
# device, to build/verify real hidraw/udev code.
#
# Once a real implementation on top of bare hidraw+udev exists, this will
# need something like:
#   find_package(PkgConfig REQUIRED)
#   pkg_check_modules(UDEV REQUIRED libudev)
#   target_link_libraries(zuoya_platform_linux PRIVATE ${UDEV_LIBRARIES})
# (or, if going the libhidapi route — find_package(hidapi) instead).
# ---------------------------------------------------------------------------
add_library(zuoya_platform_linux STATIC
    LinuxDeviceDiscovery.cpp
    LinuxDeviceDiscovery.h
    LinuxKeyboardTransport.cpp
    LinuxKeyboardTransport.h
)

add_library(zuoya::platform_linux ALIAS zuoya_platform_linux)

target_include_directories(zuoya_platform_linux PUBLIC ${CMAKE_SOURCE_DIR})

target_link_libraries(zuoya_platform_linux
    PUBLIC
        zuoya::core
        zuoya_compiler_warnings
)

target_compile_features(zuoya_platform_linux PUBLIC cxx_std_20)
