include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
)
# Don't override GoogleTest's compiler flags on top of the parent project's
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Profile (ui/models) doesn't depend on QGuiApplication/QML — only
# QJsonObject/QByteArray/QString — so it can be tested here without a
# full Qt Widgets/Qml environment; only Qt6::Core is needed.
find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(zuoya_core_tests
    unit/ResultTest.cpp
    unit/LoggerTest.cpp
    unit/MockKeyboardTransportTest.cpp
    unit/DeviceFilterTest.cpp
    unit/MockDeviceDiscoveryTest.cpp
    unit/KeyboardProtocolTest.cpp
    unit/MacroCodecTest.cpp
    unit/QmkKeycodesTest.cpp
    unit/ScreenProtocolTest.cpp
    unit/CommandQueueTest.cpp
    unit/DeviceManagerTest.cpp
    unit/ProfileTest.cpp
    ${CMAKE_SOURCE_DIR}/ui/models/Profile.cpp
    ${CMAKE_SOURCE_DIR}/ui/models/Profile.h
    # Profile::toJson() now uses confirmedZuoyaGmk104Layout() for a
    # human-readable list of bindings (see Profile.cpp) — also without a
    # dependency on QGuiApplication/QML, only std::/QByteArray.
    ${CMAKE_SOURCE_DIR}/ui/models/KeyboardLayout.cpp
    ${CMAKE_SOURCE_DIR}/ui/models/KeyboardLayout.h
)

target_link_libraries(zuoya_core_tests
    PRIVATE
        zuoya::core
        GTest::gtest_main
        Qt6::Core
)

if(ZUOYA_ENABLE_ASAN AND TARGET zuoya_sanitizers)
    # zuoya_core privately links zuoya_sanitizers, so the core's object
    # files are instrumented, but the -fsanitize=... linker flags don't
    # propagate PRIVATE-transitively — without an explicit link here the
    # test binary itself would link without the ASan runtime and fail with
    # "undefined symbol", or (worse) silently build without instrumentation.
    target_link_libraries(zuoya_core_tests PRIVATE zuoya_sanitizers)
endif()

target_include_directories(zuoya_core_tests PRIVATE ${CMAKE_SOURCE_DIR})

set_target_properties(zuoya_core_tests PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

include(GoogleTest)
gtest_discover_tests(zuoya_core_tests)
