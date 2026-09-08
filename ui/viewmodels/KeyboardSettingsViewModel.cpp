#include "ui/viewmodels/KeyboardSettingsViewModel.h"

#include <QMetaObject>

namespace zuoya::ui {

namespace {
constexpr int kDebounceMs = 120;
}

KeyboardSettingsViewModel::KeyboardSettingsViewModel(std::shared_ptr<core::DeviceManager> manager,
                                                       QObject* parent)
    : QObject(parent), manager_(std::move(manager)) {
    for (QTimer* timer : {&winlockDebounce_, &underglowLedDebounce_}) {
        timer->setSingleShot(true);
        timer->setInterval(kDebounceMs);
    }
    connect(&winlockDebounce_, &QTimer::timeout, this, &KeyboardSettingsViewModel::sendWinlock);
    connect(&underglowLedDebounce_, &QTimer::timeout, this,
            &KeyboardSettingsViewModel::sendUnderglowAndLed);
}

void KeyboardSettingsViewModel::setLoading(bool loading) {
    if (loading_ == loading) return;
    loading_ = loading;
    emit loadingChanged();
}

void KeyboardSettingsViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

bool KeyboardSettingsViewModel::winlock() const { return config_ ? config_->winlock() : false; }

int KeyboardSettingsViewModel::underglowEffect() const {
    return config_ ? config_->underglowEffect() : 0;
}
int KeyboardSettingsViewModel::underglowBrightness() const {
    return config_ ? config_->underglowBrightness() : 0;
}
int KeyboardSettingsViewModel::underglowSpeed() const {
    return config_ ? config_->underglowSpeed() : 0;
}
int KeyboardSettingsViewModel::underglowOrientation() const {
    return config_ ? config_->underglowOrientation() : 0;
}
bool KeyboardSettingsViewModel::underglowRainbow() const {
    return config_ ? config_->underglowRainbow() : false;
}
int KeyboardSettingsViewModel::underglowHueRed() const {
    return config_ ? config_->underglowHueRed() : 0;
}
int KeyboardSettingsViewModel::underglowHueGreen() const {
    return config_ ? config_->underglowHueGreen() : 0;
}
int KeyboardSettingsViewModel::underglowHueBlue() const {
    return config_ ? config_->underglowHueBlue() : 0;
}
QColor KeyboardSettingsViewModel::underglowPreviewColor() const {
    if (!config_) return QColor(Qt::black);
    return QColor(config_->underglowHueRed(), config_->underglowHueGreen(),
                  config_->underglowHueBlue());
}

int KeyboardSettingsViewModel::ledMode() const { return config_ ? config_->ledMode() : 0; }
int KeyboardSettingsViewModel::ledSaturation() const {
    return config_ ? config_->ledSaturation() : 0;
}
bool KeyboardSettingsViewModel::ledRainbow() const { return config_ ? config_->ledRainbow() : false; }
int KeyboardSettingsViewModel::ledColor() const { return config_ ? config_->ledColor() : 0; }

void KeyboardSettingsViewModel::reload() {
    setLoading(true);
    setStatusMessage(tr("Reading keyboard settings…"));
    manager_->readScreenConfig([this](core::Result<core::protocol::ScreenConfig> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                setLoading(false);
                if (result.hasError()) {
                    setStatusMessage(tr("Failed to read keyboard settings: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                    return;
                }
                config_ = result.value();
                setStatusMessage(tr("Keyboard settings loaded"));
                emit stateChanged();
            },
            Qt::QueuedConnection);
    });
}

void KeyboardSettingsViewModel::setWinlock(bool value) {
    if (!config_) return;
    config_->setWinlock(value);
    emit stateChanged();
    winlockDebounce_.start();
}

void KeyboardSettingsViewModel::setUnderglowEffect(int value) {
    if (!config_) return;
    config_->setUnderglowEffect(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setUnderglowBrightness(int value) {
    if (!config_) return;
    config_->setUnderglowBrightness(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setUnderglowSpeed(int value) {
    if (!config_) return;
    config_->setUnderglowSpeed(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setUnderglowOrientation(int value) {
    if (!config_) return;
    config_->setUnderglowOrientation(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setUnderglowRainbow(bool value) {
    if (!config_) return;
    config_->setUnderglowRainbow(value);
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setUnderglowColor(int r, int g, int b) {
    if (!config_) return;
    config_->setUnderglowHue(static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                              static_cast<uint8_t>(b));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setLedMode(int value) {
    if (!config_) return;
    config_->setLedMode(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setLedSaturation(int value) {
    if (!config_) return;
    config_->setLedSaturation(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setLedRainbow(bool value) {
    if (!config_) return;
    config_->setLedRainbow(value);
    emit stateChanged();
    underglowLedDebounce_.start();
}

void KeyboardSettingsViewModel::setLedColor(int value) {
    if (!config_) return;
    config_->setLedColor(static_cast<uint8_t>(value));
    emit stateChanged();
    underglowLedDebounce_.start();
}

namespace {

// Named sets of underglow/led/winlock values — adapted from
// presets.json of the third-party gmk87-node project (same vendor/VID/PID,
// see PROTOCOL.md); NOT made-up effect names: every field here is
// a numeric channel already confirmed on our device (effect/
// brightness/speed/hue etc.), a preset is just a pre-chosen
// combination of their values, no different in principle from
// what a user could set manually via sliders/picker one at a time.
struct Preset {
    const char* name;
    uint8_t underglowEffect;
    uint8_t underglowBrightness;
    uint8_t underglowSpeed;
    uint8_t underglowOrientation;
    bool underglowRainbow;
    uint8_t hueR, hueG, hueB;
    uint8_t ledMode;
    uint8_t ledSaturation;
    bool ledRainbow;
    uint8_t ledColor;
};

constexpr Preset kPresets[] = {
    {"Gaming", 5, 9, 1, 1, false, 255, 0, 0, 3, 9, false, 0},
    {"Relaxed", 5, 3, 7, 1, false, 0, 255, 255, 3, 3, false, 4},
    {"Party", 12, 9, 0, 1, true, 255, 255, 255, 1, 9, true, 0},
    {"Minimal", 0, 0, 5, 1, false, 0, 0, 0, 3, 0, false, 8},
    {"Productivity", 6, 4, 5, 1, false, 255, 255, 255, 3, 5, false, 7},
    {"Purple Wave", 16, 6, 4, 1, false, 128, 0, 255, 3, 6, false, 6},
    {"Matrix", 15, 7, 2, 1, false, 0, 255, 0, 3, 7, false, 3},
    {"Sunset", 5, 6, 6, 1, false, 255, 128, 0, 3, 6, false, 1},
};

} // namespace

QStringList KeyboardSettingsViewModel::presetNames() const {
    QStringList names;
    for (const auto& preset : kPresets) {
        names << QString::fromLatin1(preset.name);
    }
    return names;
}

void KeyboardSettingsViewModel::applyPreset(const QString& name) {
    if (!config_) {
        setStatusMessage(tr("Not loaded yet"));
        return;
    }
    const Preset* found = nullptr;
    for (const auto& preset : kPresets) {
        if (name == QString::fromLatin1(preset.name)) {
            found = &preset;
            break;
        }
    }
    if (!found) {
        setStatusMessage(tr("Unknown preset: %1").arg(name));
        return;
    }

    config_->setUnderglowEffect(found->underglowEffect);
    config_->setUnderglowBrightness(found->underglowBrightness);
    config_->setUnderglowSpeed(found->underglowSpeed);
    config_->setUnderglowOrientation(found->underglowOrientation);
    config_->setUnderglowRainbow(found->underglowRainbow);
    config_->setUnderglowHue(found->hueR, found->hueG, found->hueB);
    config_->setLedMode(found->ledMode);
    config_->setLedSaturation(found->ledSaturation);
    config_->setLedRainbow(found->ledRainbow);
    config_->setLedColor(found->ledColor);
    emit stateChanged();

    setStatusMessage(tr("Applying preset \"%1\"…").arg(name));
    manager_->writeScreenConfig(*config_, [this](core::Result<void> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) {
                    setStatusMessage(tr("Preset not applied: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                    return;
                }
                setStatusMessage(tr("Preset applied"));
            },
            Qt::QueuedConnection);
    });
}

void KeyboardSettingsViewModel::sendWinlock() {
    if (!config_) return;
    manager_->writeScreenConfig(*config_, [this](core::Result<void> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) {
                    setStatusMessage(tr("Win-lock not applied: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                }
            },
            Qt::QueuedConnection);
    });
}

void KeyboardSettingsViewModel::sendUnderglowAndLed() {
    if (!config_) return;
    manager_->writeScreenConfig(*config_, [this](core::Result<void> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) {
                    setStatusMessage(tr("Setting not applied: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                }
            },
            Qt::QueuedConnection);
    });
}

} // namespace zuoya::ui
