add_library(zuoya_platform_macos STATIC
    MacDeviceDiscovery.cpp
    MacKeyboardTransport.cpp
)

add_library(zuoya::platform_macos ALIAS zuoya_platform_macos)

target_include_directories(zuoya_platform_macos PUBLIC ${CMAKE_SOURCE_DIR})

find_library(IOKIT_FRAMEWORK IOKit REQUIRED)
find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)

target_link_libraries(zuoya_platform_macos
    PUBLIC
        zuoya::core
        zuoya_compiler_warnings
    PRIVATE
        ${IOKIT_FRAMEWORK}
        ${COREFOUNDATION_FRAMEWORK}
)

target_compile_features(zuoya_platform_macos PUBLIC cxx_std_20)
