#pragma once

#include <memory>

#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include "app/LanguageManager.h"
#include "app/ThemeManager.h"
#include "core/DeviceManager/DeviceManager.h"
#include "core/Logging/Logger.h"
#include "ui/models/KeyboardLayoutModel.h"
#include "ui/viewmodels/DeviceViewModel.h"
#include "ui/viewmodels/KeyboardSettingsViewModel.h"
#include "ui/viewmodels/KeymapViewModel.h"
#include "ui/viewmodels/LightingViewModel.h"
#include "ui/viewmodels/MacrosViewModel.h"
#include "ui/viewmodels/ProfilesViewModel.h"
#include "ui/viewmodels/ScreenViewModel.h"

namespace zuoya::app {

// ---------------------------------------------------------------------------
// Application
//
// A thin wrapper over QGuiApplication + QQmlApplicationEngine, plus (since
// Phase 5) — the owner of the DeviceManager and the ViewModel layer, which
// is exposed to QML via context properties. Application is the only place
// in the project that knows the SPECIFIC platform transport implementation
// (zuoya::platform::macos::* or MockKeyboardTransport) — DeviceManager
// itself receives it via TransportFactory, knowing nothing about the
// platform (see ARCHITECTURE.md).
// ---------------------------------------------------------------------------
class Application {
public:
    Application(int& argc, char** argv);
    ~Application();

    int run();

private:
    void initLogging();
    void initDeviceManager();

    std::unique_ptr<QGuiApplication> qtApp_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    std::shared_ptr<core::Logger> logger_;
    std::unique_ptr<LanguageManager> languageManager_;
    std::unique_ptr<ThemeManager> themeManager_;

    std::shared_ptr<core::IDeviceDiscovery> discovery_;
    std::shared_ptr<core::DeviceManager> deviceManager_;

    std::unique_ptr<ui::DeviceViewModel> deviceViewModel_;
    std::unique_ptr<ui::KeyboardLayoutModel> keyboardLayoutModel_;
    std::unique_ptr<ui::KeymapViewModel> keymapViewModel_;
    std::unique_ptr<ui::LightingViewModel> lightingViewModel_;
    std::unique_ptr<ui::MacrosViewModel> macrosViewModel_;
    std::unique_ptr<ui::ScreenViewModel> screenViewModel_;
    std::unique_ptr<ui::ProfilesViewModel> profilesViewModel_;
    std::unique_ptr<ui::KeyboardSettingsViewModel> keyboardSettingsViewModel_;
};

} // namespace zuoya::app
