find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

qt_add_executable(zuoya-configurator
    main.cpp
    Application.cpp
    Application.h
    LanguageManager.cpp
    LanguageManager.h
    ThemeManager.cpp
    ThemeManager.h
    ${CMAKE_SOURCE_DIR}/ui/models/KeyboardLayout.cpp
    ${CMAKE_SOURCE_DIR}/ui/models/KeyboardLayout.h
    ${CMAKE_SOURCE_DIR}/ui/models/KeyboardLayoutModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/models/KeyboardLayoutModel.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/DeviceViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/DeviceViewModel.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/KeymapViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/KeymapViewModel.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/LightingViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/LightingViewModel.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/KeyboardSettingsViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/KeyboardSettingsViewModel.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/MacrosViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/MacrosViewModel.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/ScreenViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/ScreenViewModel.h
    ${CMAKE_SOURCE_DIR}/ui/models/Profile.cpp
    ${CMAKE_SOURCE_DIR}/ui/models/Profile.h
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/ProfilesViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/viewmodels/ProfilesViewModel.h
    # A .qrc added directly to the target's source list is handled
    # automatically via RCC by the Qt6 CMake API — a separate
    # qt_add_resources(... FILES <qrc-file>) call for the WHOLE .qrc is not
    # needed and (in this Qt version) registers resources under the wrong
    # paths, which caused QQmlApplicationEngine to fail to find
    # qrc:/qml/Main.qml (found and fixed during the first real build in
    # Phase 5 — the project had never before been built via a real
    # cmake+Qt6 pipeline).
    ${CMAKE_SOURCE_DIR}/resources/resources.qrc
)

target_include_directories(zuoya-configurator PRIVATE ${CMAKE_SOURCE_DIR})

# The single source of truth for the version — PROJECT_VERSION from the root
# CMakeLists.txt (used both here for the UI and for
# MACOSX_BUNDLE_*_VERSION below) — so the version number never diverges
# between places.
target_compile_definitions(zuoya-configurator PRIVATE
    ZUOYA_APP_VERSION="${PROJECT_VERSION}"
    ZUOYA_APP_DISPLAY_NAME="${ZUOYA_APP_DISPLAY_NAME}"
)

target_link_libraries(zuoya-configurator
    PRIVATE
        zuoya::core
        zuoya::platform
        zuoya_compiler_warnings
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
)

set_target_properties(zuoya-configurator PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

if(ZUOYA_USE_MOCK_DEVICE)
    target_compile_definitions(zuoya-configurator PRIVATE ZUOYA_USE_MOCK_DEVICE)
endif()

if(APPLE)
    set_target_properties(zuoya-configurator PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "${ZUOYA_APP_DISPLAY_NAME}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.zuoyaconfigurator.app"
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_ICON_FILE gmk104.icns
    )
    # The .icns is added as a source with MACOSX_PACKAGE_LOCATION "Resources" —
    # CMake itself copies it into the bundle's Contents/Resources/, and this
    # is the only thing needed in addition to MACOSX_BUNDLE_ICON_FILE above
    # for Info.plist to correctly reference the file. The source for
    # regeneration is resources/icons/gmk104.svg; the steps for rebuilding
    # the .icns are in resources/icons/README.md.
    target_sources(zuoya-configurator PRIVATE ${CMAKE_SOURCE_DIR}/resources/icons/gmk104.icns)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/resources/icons/gmk104.icns PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
endif()

if(WIN32)
    # The .exe icon — via an .rc resource (analogous to MACOSX_BUNDLE_ICON_FILE
    # above for macOS): windres/rc compiles app_icon.rc into .res/.o,
    # which is linked directly into the executable. The .ico comes from the
    # same raster master as the .icns (see resources/icons/README.md).
    target_sources(zuoya-configurator PRIVATE ${CMAKE_SOURCE_DIR}/app/resources/win/app_icon.rc)
endif()
