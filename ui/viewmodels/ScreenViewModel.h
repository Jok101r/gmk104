#pragma once

#include <memory>

#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVector>

#include "core/DeviceManager/DeviceManager.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// ScreenViewModel (Phase 9 local pipeline; Phase 13 — real upload
// to the device and time synchronization)
//
// Implements the image processing pipeline (spec, section 23: Load -> Crop/Fit/
// Fill -> Resize -> Color conversion -> Pixel format conversion) and, starting
// with Phase 13, the REAL upload to the device via the second HID channel
// (usagePage=0xFF1C/usage=0x92).
//
// HISTORY: in Phase 9 the screen protocol had not been found (only the
// custom_get_value channels of interface C had been checked), so upload was disabled.
// In Phase 13 the user provided a real `.pcapng` traffic capture
// of the official app on this same GMK104 — a SECOND,
// fully separate HID interface with this protocol was discovered (see PROTOCOL.md,
// "Screen/backlight/time: the GMK87 protocol CONFIRMED on this GMK104") —
// confirmed both directly (reading config + read-modify-write of the time) and via
// captured traffic (uploading images).
//
// The real screen resolution is 240×135 (protocol::kDisplayWidth/Height,
// confirmed) — targetWidth/targetHeight remain configurable for the
// PREVIEW (the user can crop differently before fitting to the
// final size), but uploadToDevice() always brings the frame to the device's
// actual resolution before sending, regardless of the current values of
// these properties.
// ---------------------------------------------------------------------------
class ScreenViewModel final : public QObject {
    // See the comment at KeymapViewModel.h — the tr() context here is
    // "zuoya::ui::ScreenViewModel" (with namespace).
    Q_OBJECT

    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageChanged)
    Q_PROPERTY(QString previewSource READ previewSource NOTIFY imageChanged)
    Q_PROPERTY(QString scaleMode READ scaleMode WRITE setScaleMode NOTIFY scaleModeChanged)
    Q_PROPERTY(int targetWidth READ targetWidth WRITE setTargetWidth NOTIFY targetSizeChanged)
    Q_PROPERTY(int targetHeight READ targetHeight WRITE setTargetHeight NOTIFY targetSizeChanged)
    Q_PROPERTY(QString pipelineInfo READ pipelineInfo NOTIFY imageChanged)
    Q_PROPERTY(bool isAnimated READ isAnimated NOTIFY imageChanged)
    Q_PROPERTY(QString gifInfo READ gifInfo NOTIFY imageChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(bool uploading READ uploading NOTIFY uploadingChanged)
    Q_PROPERTY(QString deviceTime READ deviceTime NOTIFY deviceTimeChanged)

public:
    explicit ScreenViewModel(std::shared_ptr<core::DeviceManager> deviceManager,
                              QObject* parent = nullptr);

    [[nodiscard]] bool hasImage() const { return !sourceImage_.isNull(); }
    [[nodiscard]] QString previewSource() const { return previewSource_; }
    [[nodiscard]] QString scaleMode() const { return scaleMode_; }
    void setScaleMode(QString mode);
    [[nodiscard]] int targetWidth() const { return targetWidth_; }
    void setTargetWidth(int width);
    [[nodiscard]] int targetHeight() const { return targetHeight_; }
    void setTargetHeight(int height);
    [[nodiscard]] QString pipelineInfo() const { return pipelineInfo_; }
    [[nodiscard]] bool isAnimated() const { return frameCount_ > 1; }
    [[nodiscard]] QString gifInfo() const { return gifInfo_; }
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }
    [[nodiscard]] bool uploading() const { return uploading_; }
    [[nodiscard]] QString deviceTime() const { return deviceTime_; }

public slots:
    void loadImage(const QUrl& fileUrl);

    // Brings the loaded image/GIF to the device's actual
    // resolution (240×135, protocol::kDisplayWidth/Height) using the current
    // scaleMode and sends it to the specified slot (0 or 1) via
    // DeviceManager::uploadImage() (READY/FRAME_DATA/COMMIT — confirmed
    // via traffic from the official app on this device, see
    // PROTOCOL.md).
    //
    // The OTHER slot is re-sent FROM THE LOCAL CACHE (see
    // lastUploadedSlot0Frames_/lastUploadedSlot1Frames_) — whatever was actually
    // uploaded IN THIS SAME app session, if anything. This is not the
    // same as "reading from the device": the protocol offers no way to
    // read back the pixels of an already-uploaded image, so if the other
    // slot was last uploaded NOT through this app (the official
    // software, a previous run, etc.) or was never uploaded during this
    // session, it will be sent empty and its current content will
    // be lost. The cache only solves "don't lose your own recent
    // upload", nothing more.
    void uploadToDevice(int slot = 0);

    // Reads the device's current config and replaces only the time field
    // with the current system time (DeviceManager::syncTime() — a personally
    // verified round-trip, see PROTOCOL.md). Updates deviceTime on
    // completion.
    void syncDeviceTime();

    // Reads the current time from the device (without changing it) and updates
    // deviceTime — called automatically when the device becomes ready and
    // after syncDeviceTime().
    void refreshDeviceTime();

signals:
    void imageChanged();
    void scaleModeChanged();
    void targetSizeChanged();
    void statusMessageChanged();
    void uploadingChanged();
    void deviceTimeChanged();

private:
    void setStatusMessage(QString message);
    void regeneratePreview();
    [[nodiscard]] QImage applyScaleMode(const QImage& source, int width, int height) const;
    void setUploading(bool uploading);

    // Recomputes the displayed deviceTime_ string from deviceTimeBaseline_ +
    // the time elapsed since it was captured (deviceTimeBaselineCapturedAt_)
    // — called both right after reading from the device and once per second from
    // tickTimer_ (see below), so the clock in the UI actually "ticks" between
    // actual device reads, instead of standing still until the next
    // manual/automatic refreshDeviceTime().
    void updateTickingDeviceTimeDisplay();

    std::shared_ptr<core::DeviceManager> deviceManager_;

    QImage sourceImage_;
    QVector<QImage> frames_; // all GIF frames (or a single static frame)
    QString previewSource_;
    QString scaleMode_ = QStringLiteral("Fit"); // Fit|Fill|Stretch|Crop (spec, section 23)
    int targetWidth_ = 240;  // preview — may differ from the device's actual resolution
    int targetHeight_ = 135; // (updated to the confirmed 240×135 default resolution)
    QString pipelineInfo_;
    int frameCount_ = 1;
    QString gifInfo_;
    QString statusMessage_;
    bool uploading_ = false;
    QString deviceTime_;

    // A local "ticking" clone of the device time — see updateTickingDeviceTimeDisplay().
    // The device time is only read on an actual call to refreshDeviceTime()
    // (an HID round-trip); between reads, seconds are counted locally from this
    // reference point — there is NO actual polling of the device once per second.
    QDateTime deviceTimeBaseline_;
    QDateTime deviceTimeBaselineCapturedAt_;
    QTimer tickTimer_;

    // Cache of the last ENCODED (RGB565) frames actually sent to
    // each slot IN THIS app SESSION — see uploadToDevice(). Needed
    // because a single upload session overwrites BOTH slots at once, and
    // reading back the pixels of an already-uploaded image from the device is impossible
    // (see the class comment) — the only way not to overwrite the other
    // slot with emptiness on every upload. Does NOT survive an app
    // restart and doesn't know that someone else might have uploaded to
    // the device (the official software, etc.) — see the warning in uploadToDevice().
    std::vector<std::vector<uint8_t>> lastUploadedSlot0Frames_;
    std::vector<std::vector<uint8_t>> lastUploadedSlot1Frames_;
};

} // namespace zuoya::ui
