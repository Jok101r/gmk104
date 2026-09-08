#pragma once

#include <memory>

#include <QColor>
#include <QObject>
#include <QString>
#include <QTimer>

#include "core/DeviceManager/DeviceManager.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// LightingViewModel (Phase 7, spec section 18/19)
//
// Bridge between QML and the confirmed (PROTOCOL.md, round-trip verified on
// real hardware) RGB Matrix channel DeviceManager::getRgbState/
// setRgb*. Values are applied "live" (the device supports live
// preview — see PROTOCOL.md), with a ~120ms debounce per field, to avoid
// flooding the CommandQueue while dragging a slider (the device is
// confirmed to have unreliable timing — see "Device timing
// unreliability").
//
// The brightness/effect/effectSpeed/hue/saturation ranges are NOT artificially
// restricted here — the device validates and rejects invalid
// values itself (confirmed: an attempted brightness=200 was ignored).
// Effect names are NOT made up (spec, section 48, item 13) — the effect is displayed
// as a numeric index rather than as "Breathing"/"Rainbow" etc., until
// the semantics of specific indices are confirmed experimentally.
// ---------------------------------------------------------------------------
class LightingViewModel final : public QObject {
    // See the comment at KeymapViewModel.h — the tr() context here is
    // "zuoya::ui::LightingViewModel" (with namespace).
    Q_OBJECT

    Q_PROPERTY(int brightness READ brightness NOTIFY stateChanged)
    Q_PROPERTY(int effect READ effect NOTIFY stateChanged)
    Q_PROPERTY(int effectSpeed READ effectSpeed NOTIFY stateChanged)
    Q_PROPERTY(int hue READ hue NOTIFY stateChanged)
    Q_PROPERTY(int saturation READ saturation NOTIFY stateChanged)
    Q_PROPERTY(QColor previewColor READ previewColor NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    explicit LightingViewModel(std::shared_ptr<core::DeviceManager> manager,
                                QObject* parent = nullptr);

    [[nodiscard]] int brightness() const { return brightness_; }
    [[nodiscard]] int effect() const { return effect_; }
    [[nodiscard]] int effectSpeed() const { return effectSpeed_; }
    [[nodiscard]] int hue() const { return hue_; }
    [[nodiscard]] int saturation() const { return saturation_; }
    [[nodiscard]] QColor previewColor() const;
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] bool loaded() const { return loaded_; }
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }

public slots:
    void reload();
    void setBrightness(int value);
    void setEffect(int value);
    void setEffectSpeed(int value);
    void setColor(int hue, int saturation);

signals:
    void stateChanged();
    void loadingChanged();
    void statusMessageChanged();

private:
    void setLoading(bool loading);
    void setStatusMessage(QString message);
    void sendBrightness();
    void sendEffect();
    void sendEffectSpeed();
    void sendColor();

    std::shared_ptr<core::DeviceManager> manager_;

    int brightness_ = 0;
    int effect_ = 0;
    int effectSpeed_ = 0;
    int hue_ = 0;
    int saturation_ = 0;
    bool loading_ = false;
    bool loaded_ = false;
    QString statusMessage_;

    QTimer brightnessDebounce_;
    QTimer effectDebounce_;
    QTimer effectSpeedDebounce_;
    QTimer colorDebounce_;
};

} // namespace zuoya::ui
