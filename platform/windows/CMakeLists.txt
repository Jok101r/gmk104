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
    PRIVATE
        setupapi
        hid
)

target_compile_features(zuoya_platform_windows PUBLIC cxx_std_20)