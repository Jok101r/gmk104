if(NOT APPLE)
    message(STATUS "Diagnostics CLI is currently implemented for macOS only (Phase 2); skipping on this platform.")
    return()
endif()

add_executable(zuoya-diagnostics
    main.cpp
)

target_link_libraries(zuoya-diagnostics
    PRIVATE
        zuoya::core
        zuoya::platform
        zuoya_compiler_warnings
)

set_target_properties(zuoya-diagnostics PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)
