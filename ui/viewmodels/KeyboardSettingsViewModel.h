#pragma once

#include <memory>
#include <optional>

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "core/DeviceManager/DeviceManager.h"
#include "core/Protocol/ScreenProtocol.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// KeyboardSettingsViewModel (Phase 13, fills in the previously empty
// "Keyboard" section — a placeholder since Phase 5, spec section 13).
//
// Bridge between QML and the fields of the second HID channel (0xFF1C/0x92,
// core::protocol::ScreenConfig), which belong neither to RGB Matrix
// per-key lighting (interface C, LightingViewModel) nor to the screen
// (ScreenViewModel): win-lock, underglow lighting (around the
// case perimeter — a zone separate from the per-key RGB Matrix), and the "big" LED
// indicator. All fields are confirmed — see PROTOCOL.md, "Screen/lighting/
// time: the GMK87 protocol is CONFIRMED on this GMK104".
//
// Like LightingViewModel — read-modify-write with a ~120ms debounce per
// field group (underglow/led change together via a SINGLE WriteConfig
// packet, so they're debounced together rather than individually — otherwise
// parallel writes to the same 48-byte buffer would race
// each other). Win-lock is an instant toggle, no debounce needed.
// ---------------------------------------------------------------------------
class KeyboardSettingsViewModel final : public QObject {
    // See the comment at KeymapViewModel.h — the tr() context here is
    // "zuoya::ui::KeyboardSettingsViewModel" (with namespace).
    Q_OBJECT

    Q_PROPERTY(bool winlock READ winlock NOTIFY stateChanged)

    Q_PROPERTY(int underglowEffect READ underglowEffect NOTIFY stateChanged)
    Q_PROPERTY(int underglowBrightness READ underglowBrightness NOTIFY stateChanged)
    Q_PROPERTY(int underglowSpeed READ underglowSpeed NOTIFY stateChanged)
    Q_PROPERTY(int underglowOrientation READ underglowOrientation NOTIFY stateChanged)
    Q_PROPERTY(bool underglowRainbow READ underglowRainbow NOTIFY stateChanged)
    Q_PROPERTY(int underglowHueRed READ underglowHueRed NOTIFY stateChanged)
    Q_PROPERTY(int underglowHueGreen READ underglowHueGreen NOTIFY stateChanged)
    Q_PROPERTY(int underglowHueBlue READ underglowHueBlue NOTIFY stateChanged)
    Q_PROPERTY(QColor underglowPreviewColor READ underglowPreviewColor NOTIFY stateChanged)

    Q_PROPERTY(int ledMode READ ledMode NOTIFY stateChanged)
    Q_PROPERTY(int ledSaturation READ ledSaturation NOTIFY stateChanged)
    Q_PROPERTY(bool ledRainbow READ ledRainbow NOTIFY stateChanged)
    Q_PROPERTY(int ledColor READ ledColor NOTIFY stateChanged)

    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    explicit KeyboardSettingsViewModel(std::shared_ptr<core::DeviceManager> manager,
                                        QObject* parent = nullptr);

    [[nodiscard]] bool winlock() const;

    [[nodiscard]] int underglowEffect() const;
    [[nodiscard]] int underglowBrightness() const;
    [[nodiscard]] int underglowSpeed() const;
    [[nodiscard]] int underglowOrientation() const;
    [[nodiscard]] bool underglowRainbow() const;
    [[nodiscard]] int underglowHueRed() const;
    [[nodiscard]] int underglowHueGreen() const;
    [[nodiscard]] int underglowHueBlue() const;
    [[nodiscard]] QColor underglowPreviewColor() const;

    [[nodiscard]] int ledMode() const;
    [[nodiscard]] int ledSaturation() const;
    [[nodiscard]] bool ledRainbow() const;
    [[nodiscard]] int ledColor() const;

    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] bool loaded() const { return config_.has_value(); }
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }

    // List of preset names (see applyPreset()) — for display in QML
    // as a clickable list of lighting options.
    Q_INVOKABLE QStringList presetNames() const;

public slots:
    void reload();

    void setWinlock(bool value);

    void setUnderglowEffect(int value);
    void setUnderglowBrightness(int value);
    void setUnderglowSpeed(int value);
    void setUnderglowOrientation(int value);
    void setUnderglowRainbow(bool value);
    void setUnderglowColor(int r, int g, int b);

    void setLedMode(int value);
    void setLedSaturation(int value);
    void setLedRainbow(bool value);
    void setLedColor(int value);

    // Named sets of underglow/LED values — analogous to
    // presets.json from the third-party gmk87-node (combinations of already
    // CONFIRMED numeric fields of this device, not made-up
    // effect names — see presetNames()). Entry point for the "lighting
    // options list" that was missing from the UI (requested by the user).
    void applyPreset(const QString& name);

signals:
    void stateChanged();
    void loadingChanged();
    void statusMessageChanged();

private:
    void setLoading(bool loading);
    void setStatusMessage(QString message);
    void sendWinlock();
    void sendUnderglowAndLed();

    std::shared_ptr<core::DeviceManager> manager_;
    std::optional<core::protocol::ScreenConfig> config_;
    bool loading_ = false;
    QString statusMessage_;

    QTimer winlockDebounce_;
    QTimer underglowLedDebounce_;
};

} // namespace zuoya::ui
