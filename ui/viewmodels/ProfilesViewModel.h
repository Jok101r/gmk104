#pragma once

#include <memory>

#include <QAbstractListModel>
#include <QString>
#include <QUrl>
#include <QVector>

#include "core/DeviceManager/DeviceManager.h"
#include "ui/models/Profile.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// ProfilesViewModel (Phase 10, spec section 27-28)
//
// "Save to Device" is implemented as an actual write of the confirmed parts
// of the profile (key layout via writeKeymapLayer, RGB Matrix via
// setRgb*) — NOT as switching the device's hardware "profile slot"
// (no such mechanism has been found, see DeviceCapabilities::onboardProfiles
// = false). Macros/screen in the profile are not yet applied to the device, for
// the same reason as in MacrosViewModel/ScreenViewModel — the protocol is not
// confirmed.
// ---------------------------------------------------------------------------
class ProfilesViewModel final : public QAbstractListModel {
    // See the comment at KeymapViewModel.h — the tr() context here is
    // "zuoya::ui::ProfilesViewModel" (with namespace).
    Q_OBJECT

    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1 };
    Q_ENUM(Roles)

    explicit ProfilesViewModel(std::shared_ptr<core::DeviceManager> manager,
                                QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int currentIndex() const { return currentIndex_; }
    void setCurrentIndex(int index);
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }

    // Per user request: export by default suggests saving to
    // Documents, under a name that immediately shows what the file is and when it
    // was made ("[profiles] that I set up, could apply them later in case the
    // keyboard gets reset") — without this, export files would be hard to tell
    // apart from each other in the downloads folder.
    Q_INVOKABLE QUrl defaultExportDirectory() const;
    // "gmk104-<computer name>-<YYYY-MM-DD>.json" — computer name via
    // QSysInfo::machineHostName() (cross-platform, no platform-specific code),
    // characters unprintable in a filename (/ \ : etc.) are replaced with "-".
    Q_INVOKABLE QString suggestedExportFileName() const;

public slots:
    void createFromDevice(const QString& name);
    void duplicateCurrent();
    void renameCurrent(const QString& name);
    void deleteCurrent();
    void exportCurrent(const QUrl& fileUrl);
    void importProfile(const QUrl& fileUrl);
    void applyCurrentToDevice();

signals:
    void currentIndexChanged();
    void loadingChanged();
    void statusMessageChanged();

private:
    void setLoading(bool loading);
    void setStatusMessage(QString message);
    void addProfile(Profile profile);
    [[nodiscard]] bool canOperateOnDevice() const;

    std::shared_ptr<core::DeviceManager> manager_;
    QVector<Profile> profiles_;
    int currentIndex_ = -1;
    bool loading_ = false;
    QString statusMessage_;
};

} // namespace zuoya::ui
