#include "ui/viewmodels/LightingViewModel.h"

#include <QMetaObject>

namespace zuoya::ui {

namespace {
constexpr int kDebounceMs = 120;
}

LightingViewModel::LightingViewModel(std::shared_ptr<core::DeviceManager> manager, QObject* parent)
    : QObject(parent), manager_(std::move(manager)) {
    for (QTimer* timer : {&brightnessDebounce_, &effectDebounce_, &effectSpeedDebounce_,
                           &colorDebounce_}) {
        timer->setSingleShot(true);
        timer->setInterval(kDebounceMs);
    }
    connect(&brightnessDebounce_, &QTimer::timeout, this, &LightingViewModel::sendBrightness);
    connect(&effectDebounce_, &QTimer::timeout, this, &LightingViewModel::sendEffect);
    connect(&effectSpeedDebounce_, &QTimer::timeout, this, &LightingViewModel::sendEffectSpeed);
    connect(&colorDebounce_, &QTimer::timeout, this, &LightingViewModel::sendColor);
}

void LightingViewModel::setLoading(bool loading) {
    if (loading_ == loading) return;
    loading_ = loading;
    emit loadingChanged();
}

void LightingViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

QColor LightingViewModel::previewColor() const {
    // VIA-like Hue/Saturation — both 0-255 (confirmed, PROTOCOL.md),
    // not 0-360/0-100. Value (the preview's own brightness, NOT device brightness)
    // is fixed at maximum — this is a color preview, not the current
    // keyboard lighting brightness (see spec section 21 — the UI preview isn't required
    // to literally mirror the device's physical brightness).
    return QColor::fromHsv(static_cast<int>(hue_ * 359.0 / 255.0), saturation_, 255);
}

void LightingViewModel::reload() {
    setLoading(true);
    setStatusMessage(tr("Reading lighting state…"));
    manager_->getRgbState([this](core::Result<core::DeviceManager::RgbState> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                setLoading(false);
                if (result.hasError()) {
                    setStatusMessage(tr("Failed to read lighting state: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                    return;
                }
                const auto& state = result.value();
                brightness_ = state.brightness;
                effect_ = state.effect;
                effectSpeed_ = state.effectSpeed;
                hue_ = state.hue;
                saturation_ = state.saturation;
                loaded_ = true;
                setStatusMessage(tr("Lighting state loaded"));
                emit stateChanged();
            },
            Qt::QueuedConnection);
    });
}

void LightingViewModel::setBrightness(int value) {
    brightness_ = value;
    emit stateChanged();
    brightnessDebounce_.start();
}

void LightingViewModel::setEffect(int value) {
    effect_ = value;
    emit stateChanged();
    effectDebounce_.start();
}

void LightingViewModel::setEffectSpeed(int value) {
    effectSpeed_ = value;
    emit stateChanged();
    effectSpeedDebounce_.start();
}

void LightingViewModel::setColor(int hue, int saturation) {
    hue_ = hue;
    saturation_ = saturation;
    emit stateChanged();
    colorDebounce_.start();
}

void LightingViewModel::sendBrightness() {
    manager_->setRgbBrightness(static_cast<uint8_t>(brightness_), [this](core::Result<void> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) {
                    setStatusMessage(tr("Brightness not applied: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                }
            },
            Qt::QueuedConnection);
    });
}

void LightingViewModel::sendEffect() {
    manager_->setRgbEffect(static_cast<uint8_t>(effect_), [this](core::Result<void> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) {
                    setStatusMessage(
                        tr("Effect not applied: %1")
                            .arg(QString::fromStdString(result.error().toLogString())));
                }
            },
            Qt::QueuedConnection);
    });
}

void LightingViewModel::sendEffectSpeed() {
    manager_->setRgbEffectSpeed(static_cast<uint8_t>(effectSpeed_),
                                 [this](core::Result<void> result) {
                                     QMetaObject::invokeMethod(
                                         this,
                                         [this, result]() {
                                             if (result.hasError()) {
                                                 setStatusMessage(
                                                     tr("Speed not applied: %1")
                                                         .arg(QString::fromStdString(
                                                             result.error().toLogString())));
                                             }
                                         },
                                         Qt::QueuedConnection);
                                 });
}

void LightingViewModel::sendColor() {
    manager_->setRgbColor(static_cast<uint8_t>(hue_), static_cast<uint8_t>(saturation_),
                           [this](core::Result<void> result) {
                               QMetaObject::invokeMethod(
                                   this,
                                   [this, result]() {
                                       if (result.hasError()) {
                                           setStatusMessage(
                                               tr("Color not applied: %1")
                                                   .arg(QString::fromStdString(
                                                       result.error().toLogString())));
                                       }
                                   },
                                   Qt::QueuedConnection);
                           });
}

} // namespace zuoya::ui
