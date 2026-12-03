#include "ui/viewmodels/ProfilesViewModel.h"

#include <algorithm>

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMetaObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>

#include "core/Protocol/ScreenProtocol.h"

namespace zuoya::ui {

ProfilesViewModel::ProfilesViewModel(std::shared_ptr<core::DeviceManager> manager, QObject* parent)
    : QAbstractListModel(parent), manager_(std::move(manager)) {
    setStatusMessage(tr("No profiles yet"));
}

QUrl ProfilesViewModel::defaultExportDirectory() const {
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QUrl::fromLocalFile(documents);
}

QString ProfilesViewModel::suggestedExportFileName() const {
    // machineHostName() is the only cross-platform way to get the
    // "computer name" via Qt without platform-specific code;
    // it may contain characters invalid in a filename (spaces are
    // still tolerable, but more exotic ones occur on some systems),
    // hence the explicit sanitization into a safe filename that follows.
    QString host = QSysInfo::machineHostName();
    if (host.isEmpty()) host = QStringLiteral("device");
    host.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")), QStringLiteral("-"));

    const QString date = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
    return QStringLiteral("gmk104-%1-%2.json").arg(host, date);
}

int ProfilesViewModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(profiles_.size());
}

QVariant ProfilesViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= profiles_.size()) return {};
    if (role == NameRole) return profiles_[index.row()].name;
    return {};
}

QHash<int, QByteArray> ProfilesViewModel::roleNames() const { return {{NameRole, "name"}}; }

void ProfilesViewModel::setCurrentIndex(int index) {
    if (index < -1 || index >= profiles_.size() || index == currentIndex_) return;
    currentIndex_ = index;
    emit currentIndexChanged();
}

bool ProfilesViewModel::canUseDeviceProfile() {
    if (manager_->state() != core::DeviceState::Ready) {
        setStatusMessage(tr("Device is not Ready"));
        return false;
    }
    if (manager_->capabilities().layerCount != Profile::kLayerCount) {
        setStatusMessage(tr("Profile operations require a keyboard with four layers"));
        return false;
    }
    return true;
}

void ProfilesViewModel::setLoading(bool loading) {
    if (loading_ == loading) return;
    loading_ = loading;
    emit loadingChanged();
}

void ProfilesViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

void ProfilesViewModel::addProfile(Profile profile) {
    const int row = static_cast<int>(profiles_.size());
    beginInsertRows(QModelIndex(), row, row);
    profiles_.push_back(std::move(profile));
    endInsertRows();
    setCurrentIndex(row);
}

void ProfilesViewModel::createFromDevice(const QString& name) {
    if (!canUseDeviceProfile()) return;
    setLoading(true);
    setStatusMessage(tr("Reading device state for new profile…"));

    auto profile = std::make_shared<Profile>();
    profile->name = name;

    // Read the 4 layout layers sequentially (each is already itself
    // read in chunks inside DeviceManager::readKeymapLayer), then RGB.
    auto readLayerPtr = std::make_shared<std::function<void(uint8_t)>>();
    *readLayerPtr = [this, profile, readLayerPtr](uint8_t layer) {
        manager_->readKeymapLayer(layer, [this, profile, readLayerPtr,
                                           layer](core::Result<std::vector<uint8_t>> result) {
            QMetaObject::invokeMethod(
                this,
                [this, profile, readLayerPtr, layer, result]() {
                    if (result.hasError()) {
                        setLoading(false);
                        setStatusMessage(tr("Failed to read layer %1: %2")
                                              .arg(layer)
                                              .arg(QString::fromStdString(
                                                  result.error().toLogString())));
                        return;
                    }
                    profile->keymapLayers[layer] =
                        QByteArray(reinterpret_cast<const char*>(result.value().data()),
                                   static_cast<int>(result.value().size()));

                    if (layer + 1 < Profile::kLayerCount) {
                        (*readLayerPtr)(static_cast<uint8_t>(layer + 1));
                        return;
                    }

                    // All 4 layers have been read — read RGB Matrix (interface C),
                    // then win-lock/underglow/LED (interface B, if the channel
                    // is connected — see DeviceManager::screenChannelAvailable())
                    // and finish.
                    manager_->getRgbState(
                        [this, profile](core::Result<core::DeviceManager::RgbState> rgbResult) {
                            QMetaObject::invokeMethod(
                                this,
                                [this, profile, rgbResult]() {
                                    if (rgbResult.hasValue()) {
                                        profile->hasLighting = true;
                                        profile->lighting.brightness = rgbResult.value().brightness;
                                        profile->lighting.effect = rgbResult.value().effect;
                                        profile->lighting.effectSpeed =
                                            rgbResult.value().effectSpeed;
                                        profile->lighting.hue = rgbResult.value().hue;
                                        profile->lighting.saturation = rgbResult.value().saturation;
                                    }

                                    // The entire macro buffer (all 16 slots) — per
                                    // user request: an exported
                                    // profile should allow restoring EVERYTHING
                                    // after a keyboard reset, including macros.
                                    manager_->readMacroBuffer(
                                        [this, profile](
                                            core::Result<std::vector<uint8_t>> macroResult) {
                                            QMetaObject::invokeMethod(
                                                this,
                                                [this, profile, macroResult]() {
                                                    if (macroResult.hasValue() &&
                                                        macroResult.value().size() ==
                                                            static_cast<size_t>(
                                                                Profile::kMacroBufferSizeBytes)) {
                                                        profile->hasMacros = true;
                                                        profile->macroBuffer = QByteArray(
                                                            reinterpret_cast<const char*>(
                                                                macroResult.value().data()),
                                                            static_cast<int>(
                                                                macroResult.value().size()));
                                                    }

                                                    if (!manager_->screenChannelAvailable()) {
                                                        setLoading(false);
                                                        addProfile(*profile);
                                                        setStatusMessage(
                                                            tr("Profile \"%1\" created from device")
                                                                .arg(profile->name));
                                                        return;
                                                    }

                                                    manager_->readScreenConfig(
                                                        [this, profile](
                                                            core::Result<core::protocol::ScreenConfig>
                                                                ksResult) {
                                                            QMetaObject::invokeMethod(
                                                                this,
                                                                [this, profile, ksResult]() {
                                                                    setLoading(false);
                                                                    if (ksResult.hasValue()) {
                                                                        const auto& cfg =
                                                                            ksResult.value();
                                                                        profile->hasKeyboardSettings =
                                                                            true;
                                                                        profile->keyboardSettings
                                                                            .winlock = cfg.winlock();
                                                                        profile->keyboardSettings
                                                                            .underglowEffect =
                                                                            cfg.underglowEffect();
                                                                        profile->keyboardSettings
                                                                            .underglowBrightness =
                                                                            cfg.underglowBrightness();
                                                                        profile->keyboardSettings
                                                                            .underglowSpeed =
                                                                            cfg.underglowSpeed();
                                                                        profile->keyboardSettings
                                                                            .underglowOrientation =
                                                                            cfg.underglowOrientation();
                                                                        profile->keyboardSettings
                                                                            .underglowRainbow =
                                                                            cfg.underglowRainbow();
                                                                        profile->keyboardSettings
                                                                            .underglowHueRed =
                                                                            cfg.underglowHueRed();
                                                                        profile->keyboardSettings
                                                                            .underglowHueGreen =
                                                                            cfg.underglowHueGreen();
                                                                        profile->keyboardSettings
                                                                            .underglowHueBlue =
                                                                            cfg.underglowHueBlue();
                                                                        profile->keyboardSettings
                                                                            .ledMode = cfg.ledMode();
                                                                        profile->keyboardSettings
                                                                            .ledSaturation =
                                                                            cfg.ledSaturation();
                                                                        profile->keyboardSettings
                                                                            .ledRainbow =
                                                                            cfg.ledRainbow();
                                                                        profile->keyboardSettings
                                                                            .ledColor = cfg.ledColor();
                                                                    }
                                                                    addProfile(*profile);
                                                                    setStatusMessage(
                                                                        tr("Profile \"%1\" created "
                                                                           "from device")
                                                                            .arg(profile->name));
                                                                },
                                                                Qt::QueuedConnection);
                                                        });
                                                },
                                                Qt::QueuedConnection);
                                        });
                                },
                                Qt::QueuedConnection);
                        });
                },
                Qt::QueuedConnection);
        });
    };
    (*readLayerPtr)(0);
}

void ProfilesViewModel::duplicateCurrent() {
    if (currentIndex_ < 0 || currentIndex_ >= profiles_.size()) return;
    Profile copy = profiles_[currentIndex_];
    copy.name = tr("%1 (copy)").arg(copy.name);
    addProfile(std::move(copy));
}

void ProfilesViewModel::renameCurrent(const QString& name) {
    if (currentIndex_ < 0 || currentIndex_ >= profiles_.size()) return;
    profiles_[currentIndex_].name = name;
    const QModelIndex idx = index(currentIndex_);
    emit dataChanged(idx, idx, {NameRole});
}

void ProfilesViewModel::deleteCurrent() {
    if (currentIndex_ < 0 || currentIndex_ >= profiles_.size()) return;
    beginRemoveRows(QModelIndex(), currentIndex_, currentIndex_);
    profiles_.remove(currentIndex_);
    endRemoveRows();
    currentIndex_ =
        profiles_.isEmpty() ? -1 : std::min(currentIndex_, static_cast<int>(profiles_.size()) - 1);
    emit currentIndexChanged();
}

void ProfilesViewModel::exportCurrent(const QUrl& fileUrl) {
    if (currentIndex_ < 0 || currentIndex_ >= profiles_.size()) return;
    const QString path = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setStatusMessage(tr("Failed to open file for writing: %1").arg(path));
        return;
    }
    const QJsonDocument doc(profiles_[currentIndex_].toJson());
    file.write(doc.toJson(QJsonDocument::Indented));
    setStatusMessage(tr("Exported to %1").arg(path));
}

void ProfilesViewModel::importProfile(const QUrl& fileUrl) {
    const QString path = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatusMessage(tr("Failed to open file: %1").arg(path));
        return;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        setStatusMessage(tr("Invalid profile file: %1").arg(parseError.errorString()));
        return;
    }
    bool ok = false;
    Profile profile = Profile::fromJson(doc.object(), ok);
    if (!ok) {
        setStatusMessage(tr("Profile file has an unexpected format (version/layer mismatch)"));
        return;
    }
    profile.name = QFileInfo(path).baseName();
    addProfile(std::move(profile));
    setStatusMessage(tr("Imported profile from %1").arg(path));
}

namespace {
// A list of independent RGB-apply "steps", executed in sequence.
// Each step is a function (DeviceManager*, Profile*, done-callback).
using ApplyStep = std::function<void(core::DeviceManager&, const Profile&,
                                      std::function<void(core::Result<void>)>)>;

QVector<ApplyStep> lightingSteps() {
    return {
        [](core::DeviceManager& mgr, const Profile& p, std::function<void(core::Result<void>)> done) {
            mgr.setRgbBrightness(p.lighting.brightness, std::move(done));
        },
        [](core::DeviceManager& mgr, const Profile& p, std::function<void(core::Result<void>)> done) {
            mgr.setRgbEffect(p.lighting.effect, std::move(done));
        },
        [](core::DeviceManager& mgr, const Profile& p, std::function<void(core::Result<void>)> done) {
            mgr.setRgbEffectSpeed(p.lighting.effectSpeed, std::move(done));
        },
        [](core::DeviceManager& mgr, const Profile& p, std::function<void(core::Result<void>)> done) {
            mgr.setRgbColor(p.lighting.hue, p.lighting.saturation, std::move(done));
        },
    };
}

// Win-lock/underglow/LED (interface B) — a single step, but itself a
// read-modify-write: reads the device's CURRENT config (so as not to overwrite
// the time/image/showImage, which the profile doesn't contain — see Profile.h),
// substitutes only the fields saved in the profile, writes it back.
QVector<ApplyStep> keyboardSettingsSteps() {
    return {
        [](core::DeviceManager& mgr, const Profile& p, std::function<void(core::Result<void>)> done) {
            mgr.readScreenConfig([&mgr, &p, done](core::Result<core::protocol::ScreenConfig> result) {
                if (result.hasError()) {
                    done(result.error());
                    return;
                }
                auto config = result.value();
                const auto& ks = p.keyboardSettings;
                config.setWinlock(ks.winlock);
                config.setUnderglowEffect(ks.underglowEffect);
                config.setUnderglowBrightness(ks.underglowBrightness);
                config.setUnderglowSpeed(ks.underglowSpeed);
                config.setUnderglowOrientation(ks.underglowOrientation);
                config.setUnderglowRainbow(ks.underglowRainbow);
                config.setUnderglowHue(ks.underglowHueRed, ks.underglowHueGreen, ks.underglowHueBlue);
                config.setLedMode(ks.ledMode);
                config.setLedSaturation(ks.ledSaturation);
                config.setLedRainbow(ks.ledRainbow);
                config.setLedColor(ks.ledColor);
                mgr.writeScreenConfig(std::move(config), done);
            });
        },
    };
}
// The entire macro buffer (all 16 slots) — a single step, rewrites the
// ENTIRE device buffer from scratch (same as MacrosViewModel::writeAllToDevice), RAM
// only (id_custom_save is not called).
//
// IMPORTANT: the device acknowledges macro writes (correct offset/size
// echo, no error), but in practice does NOT actually save the data —
// confirmed by a live test (write → immediate read within the same
// connection → buffer unchanged), see PROTOCOL.md. So here,
// just like in MacrosViewModel::writeAllToDevice, the step always reads the
// buffer back and compares it byte-for-byte before considering it a success — otherwise
// applyCurrentToDevice() would silently lie to the user about the macros
// having been restored.
QVector<ApplyStep> macroSteps() {
    return {
        [](core::DeviceManager& mgr, const Profile& p, std::function<void(core::Result<void>)> done) {
            auto expectedBuffer =
                std::make_shared<QByteArray>(p.macroBuffer);
            std::vector<uint8_t> buffer(p.macroBuffer.begin(), p.macroBuffer.end());
            mgr.writeMacroBuffer(std::move(buffer), [&mgr, expectedBuffer,
                                                       done](core::Result<void> writeResult) {
                if (writeResult.hasError()) {
                    done(writeResult);
                    return;
                }
                mgr.readMacroBuffer([expectedBuffer, done](core::Result<std::vector<uint8_t>> readResult) {
                    if (readResult.hasError()) {
                        done(readResult.error());
                        return;
                    }
                    const QByteArray actual(reinterpret_cast<const char*>(readResult.value().data()),
                                             static_cast<int>(readResult.value().size()));
                    if (actual != *expectedBuffer) {
                        done(core::Error{core::ErrorCode::InvalidResponse,
                                          "Device acknowledged the macro write but the buffer did "
                                          "not actually change when read back"});
                        return;
                    }
                    done(core::Result<void>{});
                });
            });
        },
    };
}

} // namespace

void ProfilesViewModel::applyCurrentToDevice() {
    if (currentIndex_ < 0 || currentIndex_ >= profiles_.size()) return;
    if (!canUseDeviceProfile()) return;
    setLoading(true);
    setStatusMessage(tr("Applying profile to device (RAM only, not saved to onboard memory)…"));

    auto profile = std::make_shared<Profile>(profiles_[currentIndex_]);

    // Step 2: apply lighting (if present in the profile) one field at a time,
    // then win-lock/underglow/LED (if present in the profile AND the channel is connected).
    auto steps = std::make_shared<QVector<ApplyStep>>();
    if (profile->hasLighting) *steps += lightingSteps();
    if (profile->hasKeyboardSettings && manager_->screenChannelAvailable()) {
        *steps += keyboardSettingsSteps();
    }
    if (profile->hasMacros && profile->macroBuffer.size() == Profile::kMacroBufferSizeBytes) {
        *steps += macroSteps();
    }
    auto stepIndex = std::make_shared<int>(0);
    auto runNextStep = std::make_shared<std::function<void()>>();
    *runNextStep = [this, profile, steps, stepIndex, runNextStep]() {
        if (*stepIndex >= steps->size()) {
            setLoading(false);
            setStatusMessage(profile->hasLighting || profile->hasKeyboardSettings || profile->hasMacros
                                  ? tr("Profile applied to device (RAM only)")
                                  : tr("Profile applied (keymap only — no lighting data)"));
            return;
        }
        (*steps)[*stepIndex](*manager_, *profile, [this, stepIndex, runNextStep](core::Result<void> result) {
            QMetaObject::invokeMethod(
                this,
                [this, stepIndex, runNextStep, result]() {
                    if (result.hasError()) {
                        setLoading(false);
                        setStatusMessage(tr("Applying profile settings failed: %1")
                                              .arg(QString::fromStdString(
                                                  result.error().toLogString())));
                        return;
                    }
                    ++(*stepIndex);
                    (*runNextStep)();
                },
                Qt::QueuedConnection);
        });
    };

    // Step 1: write the 4 layout layers in sequence, then move on to lighting.
    auto writeLayerPtr = std::make_shared<std::function<void(uint8_t)>>();
    *writeLayerPtr = [this, profile, writeLayerPtr, runNextStep](uint8_t layer) {
        const QByteArray& layerData = profile->keymapLayers[layer];
        std::vector<uint8_t> buffer(layerData.begin(), layerData.end());
        manager_->writeKeymapLayer(
            layer, std::move(buffer),
            [this, writeLayerPtr, runNextStep, layer](core::Result<void> result) {
                QMetaObject::invokeMethod(
                    this,
                    [this, writeLayerPtr, runNextStep, layer, result]() {
                        if (result.hasError()) {
                            setLoading(false);
                            setStatusMessage(tr("Failed to write layer %1: %2")
                                                  .arg(layer)
                                                  .arg(QString::fromStdString(
                                                      result.error().toLogString())));
                            return;
                        }
                        if (layer + 1 < Profile::kLayerCount) {
                            (*writeLayerPtr)(static_cast<uint8_t>(layer + 1));
                        } else {
                            (*runNextStep)();
                        }
                    },
                    Qt::QueuedConnection);
            });
    };
    (*writeLayerPtr)(0);
}

} // namespace zuoya::ui
