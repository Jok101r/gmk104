#include "ui/viewmodels/ScreenViewModel.h"

#include <algorithm>
#include <utility>
#include <vector>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMetaObject>
#include <QPainter>
#include <QStandardPaths>

#include "core/Protocol/ScreenProtocol.h"

namespace zuoya::ui {

namespace {

// Estimate of the RGB565 buffer size (2 bytes per pixel) — a demonstration of the
// "Pixel format conversion" pipeline step (spec, section 23-24). The actual format
// expected by the device is NOT confirmed — RGB565 was chosen as an illustration
// of one of the formats the architecture supports (spec, section 24).
qint64 estimateRgb565Bytes(int width, int height) { return static_cast<qint64>(width) * height * 2; }

QString previewCacheDir() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/screen_preview";
    QDir().mkpath(dir);
    return dir;
}

} // namespace

ScreenViewModel::ScreenViewModel(std::shared_ptr<core::DeviceManager> deviceManager,
                                  QObject* parent)
    : QObject(parent), deviceManager_(std::move(deviceManager)) {
    setStatusMessage(tr("No image loaded"));

    // Ticks continuously (not only while the Screen page is visible) — it's cheap
    // (a string format once per second), and deviceTime isn't
    // displayed anyway until deviceTimeBaseline_ is set by the first
    // successful refreshDeviceTime().
    tickTimer_.setInterval(1000);
    connect(&tickTimer_, &QTimer::timeout, this, &ScreenViewModel::updateTickingDeviceTimeDisplay);
    tickTimer_.start();
}

void ScreenViewModel::updateTickingDeviceTimeDisplay() {
    if (!deviceTimeBaseline_.isValid()) return;
    const qint64 elapsedMs = deviceTimeBaselineCapturedAt_.msecsTo(QDateTime::currentDateTime());
    const QDateTime ticking = deviceTimeBaseline_.addMSecs(elapsedMs);
    const QDate d = ticking.date();
    const QTime t = ticking.time();
    deviceTime_ = QStringLiteral("%1:%2:%3, %4.%5.%6")
                       .arg(t.hour(), 2, 10, QChar('0'))
                       .arg(t.minute(), 2, 10, QChar('0'))
                       .arg(t.second(), 2, 10, QChar('0'))
                       .arg(d.day(), 2, 10, QChar('0'))
                       .arg(d.month(), 2, 10, QChar('0'))
                       .arg(d.year());
    emit deviceTimeChanged();
}

void ScreenViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

void ScreenViewModel::setUploading(bool uploading) {
    if (uploading_ == uploading) return;
    uploading_ = uploading;
    emit uploadingChanged();
}

void ScreenViewModel::setScaleMode(QString mode) {
    if (scaleMode_ == mode) return;
    scaleMode_ = std::move(mode);
    emit scaleModeChanged();
    regeneratePreview();
}

void ScreenViewModel::setTargetWidth(int width) {
    width = std::max(8, width);
    if (targetWidth_ == width) return;
    targetWidth_ = width;
    emit targetSizeChanged();
    regeneratePreview();
}

void ScreenViewModel::setTargetHeight(int height) {
    height = std::max(8, height);
    if (targetHeight_ == height) return;
    targetHeight_ = height;
    emit targetSizeChanged();
    regeneratePreview();
}

void ScreenViewModel::loadImage(const QUrl& fileUrl) {
    const QString path = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();

    QImageReader reader(path);
    reader.setAutoTransform(true);
    frameCount_ = 1;
    frames_.clear();

    // GIF/animation: actually read ALL frames (not just count them) —
    // they're needed for the real upload to the device (uploadToDevice()), not
    // only for displaying the counter (spec, section 26).
    if (reader.supportsAnimation()) {
        while (reader.canRead()) {
            const QImage frame = reader.read();
            if (frame.isNull()) break;
            frames_.push_back(frame);
            if (frames_.size() > 36) break; // max total frames, see PROTOCOL.md/DeviceManager::uploadImage
        }
    }
    if (frames_.size() > 1) {
        frameCount_ = static_cast<int>(frames_.size());
    } else {
        // Static image — re-read from scratch with a separate reader
        // (the previous reader may already have been exhausted by the loop above).
        frames_.clear();
        QImageReader singleReader(path);
        singleReader.setAutoTransform(true);
        const QImage single = singleReader.read();
        if (!single.isNull()) {
            frames_.push_back(single);
        }
    }

    const QImage image = frames_.isEmpty() ? QImage() : frames_.front();
    if (image.isNull()) {
        setStatusMessage(tr("Failed to load image: %1").arg(reader.errorString()));
        return;
    }

    sourceImage_ = image;

    if (frameCount_ > 1) {
        const qint64 estimatedBytes =
            estimateRgb565Bytes(targetWidth_, targetHeight_) * frameCount_;
        gifInfo_ = tr("Frames: %1 · Estimated memory (RGB565 @ %2x%3): %4 KB")
                       .arg(frameCount_)
                       .arg(targetWidth_)
                       .arg(targetHeight_)
                       .arg(estimatedBytes / 1024);
    } else {
        gifInfo_.clear();
    }

    setStatusMessage(tr("Loaded %1x%2 image").arg(image.width()).arg(image.height()));
    regeneratePreview();
}

QImage ScreenViewModel::applyScaleMode(const QImage& source, int width, int height) const {
    const QSize target(width, height);
    if (scaleMode_ == QStringLiteral("Stretch")) {
        return source.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (scaleMode_ == QStringLiteral("Fill")) {
        QImage scaled =
            source.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int x = (scaled.width() - target.width()) / 2;
        const int y = (scaled.height() - target.height()) / 2;
        return scaled.copy(x, y, target.width(), target.height());
    }
    if (scaleMode_ == QStringLiteral("Crop")) {
        // Simple centered crop without scaling (spec, section
        // 23) — interactive crop area selection from the UI is out of scope
        // for this phase.
        const int x = std::max(0, (source.width() - target.width()) / 2);
        const int y = std::max(0, (source.height() - target.height()) / 2);
        return source.copy(x, y, std::min(target.width(), source.width()),
                            std::min(target.height(), source.height()));
    }
    // Fit (default): scale to fit while preserving aspect ratio, pad with bars.
    QImage scaled = source.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage canvas(target, QImage::Format_RGB888);
    canvas.fill(Qt::black);
    QPainter painter(&canvas);
    painter.drawImage((target.width() - scaled.width()) / 2, (target.height() - scaled.height()) / 2,
                       scaled);
    return canvas;
}

void ScreenViewModel::regeneratePreview() {
    if (sourceImage_.isNull()) return;

    const QImage processed = applyScaleMode(sourceImage_, targetWidth_, targetHeight_);

    const QString path =
        previewCacheDir() + QStringLiteral("/preview_%1.png").arg(QDateTime::currentMSecsSinceEpoch());
    if (processed.save(path, "PNG")) {
        previewSource_ = QUrl::fromLocalFile(path).toString();
    }

    const qint64 rgb888Bytes =
        static_cast<qint64>(processed.width()) * processed.height() * 3;
    const qint64 rgb565Bytes = estimateRgb565Bytes(processed.width(), processed.height());
    pipelineInfo_ = tr("%1x%2 → %3x%4 (%5) · RGB888 ≈ %6 KB · RGB565 ≈ %7 KB")
                         .arg(sourceImage_.width())
                         .arg(sourceImage_.height())
                         .arg(processed.width())
                         .arg(processed.height())
                         .arg(scaleMode_)
                         .arg(rgb888Bytes / 1024)
                         .arg(rgb565Bytes / 1024);

    emit imageChanged();
}

namespace {
// QImage -> RGB565 big-endian, zero-padded up to
// protocol::kScreenFrameSize — format confirmed from real
// captured traffic of the official app on this GMK104 (see
// PROTOCOL.md).
std::vector<uint8_t> encodeFrameRgb565(const QImage& frame) {
    const QImage rgb = frame.convertToFormat(QImage::Format_RGB888);
    std::vector<uint8_t> buffer(core::protocol::kScreenFrameSize, 0);
    size_t idx = 0;
    for (int y = 0; y < rgb.height(); ++y) {
        const uchar* line = rgb.constScanLine(y);
        for (int x = 0; x < rgb.width(); ++x) {
            const uchar r = line[x * 3 + 0];
            const uchar g = line[x * 3 + 1];
            const uchar b = line[x * 3 + 2];
            const uint16_t value = core::protocol::toRgb565(r, g, b);
            if (idx + 1 < buffer.size()) {
                buffer[idx++] = static_cast<uint8_t>((value >> 8) & 0xFF);
                buffer[idx++] = static_cast<uint8_t>(value & 0xFF);
            }
        }
    }
    return buffer;
}
} // namespace

void ScreenViewModel::uploadToDevice(int slot) {
    if (frames_.isEmpty()) {
        setStatusMessage(tr("No image loaded"));
        return;
    }
    if (!deviceManager_) {
        setStatusMessage(tr("Device manager unavailable"));
        return;
    }
    if (slot != 0 && slot != 1) {
        setStatusMessage(tr("Invalid slot: %1").arg(slot));
        return;
    }

    std::vector<std::vector<uint8_t>> encodedFrames;
    encodedFrames.reserve(static_cast<size_t>(frames_.size()));
    for (const QImage& frame : frames_) {
        const QImage resized =
            applyScaleMode(frame, core::protocol::kDisplayWidth, core::protocol::kDisplayHeight);
        encodedFrames.push_back(encodeFrameRgb565(resized));
    }

    // showImage: 1 -> slot 0, 2 -> slot 1. The OTHER slot is re-sent from the
    // local cache (see the class comment at lastUploadedSlot0Frames_/
    // lastUploadedSlot1Frames_ in the header) — the only way not to
    // overwrite it with emptiness, since pixels can't be read back from the device.
    // frameDuration=100ms — the same default value used by
    // the official app/gmk87-node (DEFAULT_ANIMATION_DELAY_MS in
    // reference.py).
    std::vector<std::vector<uint8_t>>& otherSlotCache =
        slot == 0 ? lastUploadedSlot1Frames_ : lastUploadedSlot0Frames_;

    const size_t totalFrames = encodedFrames.size() + otherSlotCache.size();
    if (totalFrames > 36) {
        setStatusMessage(tr("Too many frames combined with slot %1 (%2 + %3 = %4, max 36) — "
                             "see PROTOCOL.md")
                              .arg(slot == 0 ? 1 : 0)
                              .arg(encodedFrames.size())
                              .arg(otherSlotCache.size())
                              .arg(totalFrames));
        return;
    }

    setUploading(true);
    if (!otherSlotCache.empty()) {
        setStatusMessage(tr("Uploading %1 frame(s) to slot %2 (re-sending %3 cached frame(s) "
                             "for slot %4 so it isn't cleared)…")
                              .arg(encodedFrames.size())
                              .arg(slot)
                              .arg(otherSlotCache.size())
                              .arg(slot == 0 ? 1 : 0));
    } else {
        setStatusMessage(tr("Uploading %1 frame(s) to device screen (slot %2)…")
                              .arg(encodedFrames.size())
                              .arg(slot));
    }

    std::vector<std::vector<uint8_t>> slot0Frames = slot == 0 ? encodedFrames : otherSlotCache;
    std::vector<std::vector<uint8_t>> slot1Frames = slot == 1 ? encodedFrames : otherSlotCache;
    const uint8_t showImage = slot == 0 ? 1 : 2;

    deviceManager_->uploadImage(
        std::move(slot0Frames), std::move(slot1Frames), /*frameDurationMs=*/100, showImage,
        [this, slot, encodedFrames](core::Result<void> result) {
            QMetaObject::invokeMethod(
                this,
                [this, slot, encodedFrames, result]() {
                    setUploading(false);
                    if (result.hasError()) {
                        setStatusMessage(tr("Upload failed: %1")
                                              .arg(QString::fromStdString(
                                                  result.error().toLogString())));
                        return;
                    }
                    // Success — remember what's actually now sitting in this
                    // slot on the device, for the next upload to the OTHER
                    // slot (see the class comment).
                    if (slot == 0) {
                        lastUploadedSlot0Frames_ = encodedFrames;
                    } else {
                        lastUploadedSlot1Frames_ = encodedFrames;
                    }
                    setStatusMessage(tr("Upload complete — image sent to device screen"));
                },
                Qt::QueuedConnection);
        });
}

void ScreenViewModel::syncDeviceTime() {
    if (!deviceManager_) {
        setStatusMessage(tr("Device manager unavailable"));
        return;
    }
    setStatusMessage(tr("Syncing device time…"));
    deviceManager_->syncTime([this](core::Result<void> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) {
                    setStatusMessage(tr("Time sync failed: %1")
                                          .arg(QString::fromStdString(result.error().toLogString())));
                    return;
                }
                setStatusMessage(tr("Device time synced"));
                refreshDeviceTime();
            },
            Qt::QueuedConnection);
    });
}

void ScreenViewModel::refreshDeviceTime() {
    if (!deviceManager_) return;
    deviceManager_->readScreenConfig([this](core::Result<core::protocol::ScreenConfig> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasError()) return;
                const auto t = result.value().time();
                // Reference point for the "tick" — see updateTickingDeviceTimeDisplay()
                // and the class comment at deviceTimeBaseline_ in the header.
                deviceTimeBaseline_ =
                    QDateTime(QDate(t.year, t.month, t.date), QTime(t.hour, t.minute, t.second));
                deviceTimeBaselineCapturedAt_ = QDateTime::currentDateTime();
                updateTickingDeviceTimeDisplay();
            },
            Qt::QueuedConnection);
    });
}

} // namespace zuoya::ui
