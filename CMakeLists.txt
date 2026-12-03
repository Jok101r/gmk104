cmake_minimum_required(VERSION 3.21)

project(ZuoyaConfigurator
    VERSION 1.1.0
    DESCRIPTION "Configuration application for Zuoya GMK104 keyboard"
    LANGUAGES CXX
)

set(ZUOYA_APP_DISPLAY_NAME "GMK104 Zuoya Configurator")

# ---------------------------------------------------------------------------
# Global project options
# ---------------------------------------------------------------------------
option(ZUOYA_BUILD_TESTS "Build unit/integration tests" ON)
option(ZUOYA_ENABLE_DIAGNOSTICS "Build diagnostic/protocol-research tooling" ON)
option(ZUOYA_USE_MOCK_DEVICE "Force use of MockKeyboardTransport regardless of platform" OFF)
option(ZUOYA_ENABLE_ASAN "Enable AddressSanitizer/UBSan on Debug builds" OFF)

# ---------------------------------------------------------------------------
# Language standard
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Common compiler warnings (shared via interface target)
# ---------------------------------------------------------------------------
add_library(zuoya_compiler_warnings INTERFACE)

if(MSVC)
    target_compile_options(zuoya_compiler_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(zuoya_compiler_warnings INTERFACE
        -Wall -Wextra -Wpedantic
        -Wshadow -Wnon-virtual-dtor -Wold-style-cast
        -Wcast-align -Woverloaded-virtual -Wconversion
        -Wsign-conversion -Wnull-dereference -Wdouble-promotion
    )
endif()

if(ZUOYA_ENABLE_ASAN AND NOT MSVC)
    add_library(zuoya_sanitizers INTERFACE)
    target_compile_options(zuoya_sanitizers INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(zuoya_sanitizers INTERFACE -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Subdirectories
# ---------------------------------------------------------------------------
add_subdirectory(core)
add_subdirectory(platform)
add_subdirectory(app)

if(ZUOYA_ENABLE_DIAGNOSTICS)
    add_subdirectory(diagnostics)
endif()

if(ZUOYA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "==============================================")
message(STATUS "${ZUOYA_APP_DISPLAY_NAME} ${PROJECT_VERSION}")
message(STATUS "  Build type:        ${CMAKE_BUILD_TYPE}")
message(STATUS "  Build tests:       ${ZUOYA_BUILD_TESTS}")
message(STATUS "  Diagnostics:       ${ZUOYA_ENABLE_DIAGNOSTICS}")
message(STATUS "  Force mock device: ${ZUOYA_USE_MOCK_DEVICE}")
message(STATUS "==============================================")
