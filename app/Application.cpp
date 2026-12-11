#include "app/Application.h"

#include <QDir>
#include <QQmlContext>
#include <QStandardPaths>
#include <QUrl>

#include "core/DeviceDiscovery/MockDeviceDiscovery.h"
#include "core/Transport/MockKeyboardTransport.h"

#ifdef __APPLE__
#include "platform/macos/MacDeviceDiscovery.h"
#include "platform/macos/MacKeyboardTransport.h"
#elif defined(_WIN32)
#include "platform/windows/WindowsDeviceDiscovery.h"
#include "platform/windows/WindowsKeyboardTransport.h"
#endif

namespace zuoya::app {

Application::Application(int& argc, char** argv)
    : qtApp_(std::make_unique<QGuiApplication>(argc, argv))
    , engine_(std::make_unique<QQmlApplicationEngine>())
    , logger_(std::make_shared<core::Logger>()) {
    QGuiApplication::setOrganizationName("ZuoyaConfigurator");
    // Keep the application name used by QSettings and QStandardPaths for existing installations.
    QGuiApplication::setApplicationName("Zuoya Keyboard Configurator");
    QGuiApplication::setApplicationDisplayName(QStringLiteral(ZUOYA_APP_DISPLAY_NAME));
    QGuiApplication::setApplicationVersion(QStringLiteral(ZUOYA_APP_VERSION));

    initLogging();
    logger_->info("Application", ZUOYA_APP_DISPLAY_NAME " starting");

    languageManager_ = std::make_unique<LanguageManager>(qtApp_.get(), engine_.get());
    themeManager_ = std::make_unique<ThemeManager>();

    initDeviceManager();
}

Application::~Application() {
    if (deviceManager_) {
        deviceManager_->disconnect();
    }
    // Destroy the QML views while their context properties are still alive.
    engine_.reset();
    if (logger_) {
        logger_->info("Application", "Shutting down");
        logger_->flush();
    }
}

void Application::initLogging() {
    logger_->addSink(std::make_unique<core::ConsoleLogSink>());

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    const QString logPath = dataDir + "/zuoya-configurator.log";
    logger_->addSink(std::make_unique<core::FileLogSink>(logPath.toStdString()));
}

void Application::initDeviceManager() {
    core::DeviceManager::TransportFactory transportFactory;

#if defined(__APPLE__) && !defined(ZUOYA_USE_MOCK_DEVICE)
    // Real device on macOS: the same implementation that proved itself
    // in Phase 2/3 (IOKit HID Manager) and in all the experiments
    // documented in PROTOCOL.md.
    discovery_ = std::make_shared<zuoya::platform::macos::MacDeviceDiscovery>();
    transportFactory = []() -> std::unique_ptr<core::IKeyboardTransport> {
        return std::make_unique<zuoya::platform::macos::MacKeyboardTransport>();
    };
    logger_->info("Application", "Using real macOS HID transport (IOKit)");
#elif defined(_WIN32) && !defined(ZUOYA_USE_MOCK_DEVICE)
    discovery_ = std::make_shared<zuoya::platform::windows::WindowsDeviceDiscovery>();
    transportFactory = []() -> std::unique_ptr<core::IKeyboardTransport> {
        return std::make_unique<zuoya::platform::windows::WindowsKeyboardTransport>();
    };
    logger_->info("Application", "Using real Windows HID transport (SetupAPI + hid.dll)");
#else
    // ZUOYA_USE_MOCK_DEVICE, or a platform without a transport implementation
    // (Windows/Linux, Phase 12) — use Mock so the UI can be
    // developed and run without a physical device (spec, section 35).
    auto mockDiscovery = std::make_shared<core::MockDeviceDiscovery>();

    core::DeviceInfo mockDevice;
    mockDevice.vendorId = 0x320F;
    mockDevice.productId = 0x5055;
    mockDevice.usagePage = 0xFF60;
    mockDevice.usage = 0x61;
    mockDevice.manufacturer = "RDR";
    mockDevice.product = "ZUOYA GMK104 (mock)";
    mockDevice.interfacePath = "mock:1";
    mockDiscovery->setDevices({mockDevice});
    discovery_ = mockDiscovery;

    transportFactory = []() -> std::unique_ptr<core::IKeyboardTransport> {
        auto transport = std::make_unique<core::MockKeyboardTransport>();
        auto* raw = transport.get();
        // Echo behavior based on confirmed (PROTOCOL.md) bytes from the
        // real device — NOT invented: 0x01->protocol version,
        // 0x11->layer count=4, everything else -> error envelope.
        raw->setWriteObserver([raw](const std::vector<uint8_t>& tx) {
            std::vector<uint8_t> rx(32, 0);
            if (!tx.empty() && tx[0] == 0x01) {
                rx[0] = 0x01;
                rx[2] = 0xFF;
            } else if (!tx.empty() && tx[0] == 0x11) {
                rx[0] = 0x11;
                rx[1] = 0x04;
            } else {
                rx[0] = 0x01;
                rx[2] = 0x09;
            }
            raw->queueInboundReport(rx);
        });
        return transport;
    };
    logger_->info("Application", "Using MockKeyboardTransport (no real HID access on this build)");
#endif

    deviceManager_ = std::make_shared<core::DeviceManager>(discovery_, std::move(transportFactory),
                                                             logger_);
    deviceViewModel_ = std::make_unique<ui::DeviceViewModel>(deviceManager_);
    keyboardLayoutModel_ = std::make_unique<ui::KeyboardLayoutModel>();
    keymapViewModel_ =
        std::make_unique<ui::KeymapViewModel>(deviceManager_, keyboardLayoutModel_.get());
    lightingViewModel_ = std::make_unique<ui::LightingViewModel>(deviceManager_);
    macrosViewModel_ = std::make_unique<ui::MacrosViewModel>(deviceManager_);
    screenViewModel_ = std::make_unique<ui::ScreenViewModel>(deviceManager_);
    profilesViewModel_ = std::make_unique<ui::ProfilesViewModel>(deviceManager_);
    keyboardSettingsViewModel_ = std::make_unique<ui::KeyboardSettingsViewModel>(deviceManager_);

    // As soon as the device is ready — load the current layout (Phase 6)
    // and the current lighting state (Phase 7). DeviceManager only supports
    // a single state-changed callback (already taken by DeviceViewModel),
    // so we subscribe to its Qt signal instead — the standard way to
    // have several independent observers in Qt.
    QObject::connect(deviceViewModel_.get(), &ui::DeviceViewModel::connectionStateChanged,
                      keymapViewModel_.get(), [this]() {
                          if (deviceViewModel_->isReady()) {
                              keymapViewModel_->reload();
                              lightingViewModel_->reload();
                              // Macros are NOT loaded automatically on
                              // (re)connect — unlike the other ViewModels
                              // above, MacrosViewModel holds an independent
                              // local editor (see its class-level comment),
                              // and silently overwriting unsaved local edits
                              // with device content on every reconnect
                              // would surprise the user. The user
                              // presses "Load from Device" themselves when needed.
                              keyboardSettingsViewModel_->reload();
                              screenViewModel_->refreshDeviceTime();
                          }
                      });
}

int Application::run() {
    engine_->rootContext()->setContextProperty("appDisplayName",
                                               QGuiApplication::applicationDisplayName());
    engine_->rootContext()->setContextProperty("appDeviceViewModel", deviceViewModel_.get());
    engine_->rootContext()->setContextProperty("appKeyboardLayoutModel", keyboardLayoutModel_.get());
    engine_->rootContext()->setContextProperty("appKeymapViewModel", keymapViewModel_.get());
    engine_->rootContext()->setContextProperty("appLightingViewModel", lightingViewModel_.get());
    engine_->rootContext()->setContextProperty("appMacrosViewModel", macrosViewModel_.get());
    engine_->rootContext()->setContextProperty("appScreenViewModel", screenViewModel_.get());
    engine_->rootContext()->setContextProperty("appProfilesViewModel", profilesViewModel_.get());
    engine_->rootContext()->setContextProperty("appKeyboardSettingsViewModel",
                                                 keyboardSettingsViewModel_.get());
    engine_->rootContext()->setContextProperty("appLanguageManager", languageManager_.get());
    engine_->rootContext()->setContextProperty("appThemeManager", themeManager_.get());
    engine_->rootContext()->setContextProperty("appVersion", QGuiApplication::applicationVersion());

    engine_->load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));

    if (engine_->rootObjects().isEmpty()) {
        logger_->critical("Application", "Failed to load QML root object");
        return 1;
    }

    return QGuiApplication::exec();
}

} // namespace zuoya::app
