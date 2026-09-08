find_package(Threads REQUIRED)

add_library(zuoya_core STATIC
    Logging/Logger.cpp
    Transport/MockKeyboardTransport.cpp
    DeviceDiscovery/MockDeviceDiscovery.cpp
    Protocol/KeyboardProtocol.cpp
    Protocol/MacroCodec.cpp
    Protocol/QmkKeycodes.cpp
    Protocol/ScreenProtocol.cpp
    Queue/CommandQueue.cpp
    DeviceManager/DeviceManager.cpp
)

add_library(zuoya::core ALIAS zuoya_core)

target_include_directories(zuoya_core
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(zuoya_core PUBLIC cxx_std_20)

target_link_libraries(zuoya_core
    PUBLIC
        zuoya_compiler_warnings
        Threads::Threads
)

if(ZUOYA_ENABLE_ASAN AND TARGET zuoya_sanitizers)
    target_link_libraries(zuoya_core PRIVATE zuoya_sanitizers)
endif()
