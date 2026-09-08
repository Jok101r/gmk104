#pragma once

#include <memory>

#include <QObject>
#include <QString>

#include "core/DeviceManager/DeviceManager.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// DeviceViewModel
//
// The single point of contact between QML and core::DeviceManager. Responsible
// for:
//   - calling connect()/disconnect() on UI request;
//   - marshaling DeviceManager callbacks (which run on ITS
//     own threads, see ARCHITECTURE.md "Threading model") onto the
//     Qt UI thread via QMetaObject::invokeMethod(..., Qt::QueuedConnection)
//     — the only place in the project where the core layer "meets" the Qt
//     threading model, as required by the "core/ knows nothing about Qt" principle.
//
// Contains NO protocol logic — only connection state and
// values already decoded by DeviceManager.
// ---------------------------------------------------------------------------
class DeviceViewModel final : public QObject {
    // See the comment at KeymapViewModel.h — the tr() context here is
    // "zuoya::ui::DeviceViewModel" (with namespace, not "DeviceViewModel").
    Q_OBJECT

    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(bool isReady READ isReady NOTIFY connectionStateChanged)
    Q_PROPERTY(bool isBusy READ isBusy NOTIFY connectionStateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceInfoChanged)
    Q_PROPERTY(QString manufacturer READ manufacturer NOTIFY deviceInfoChanged)
    Q_PROPERTY(QString vendorIdHex READ vendorIdHex NOTIFY deviceInfoChanged)
    Q_PROPERTY(QString productIdHex READ productIdHex NOTIFY deviceInfoChanged)

    Q_PROPERTY(QString protocolVersionHex READ protocolVersionHex NOTIFY protocolInfoChanged)
    Q_PROPERTY(int layerCount READ layerCount NOTIFY protocolInfoChanged)

    Q_PROPERTY(bool rgbLightingSupported READ rgbLightingSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool perKeyLightingSupported READ perKeyLightingSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool screenSupported READ screenSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool macrosSupported READ macrosSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool multipleLayersSupported READ multipleLayersSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool wirelessCapable READ wirelessCapable NOTIFY capabilitiesChanged)

public:
    explicit DeviceViewModel(std::shared_ptr<core::DeviceManager> manager,
                              QObject* parent = nullptr);
    ~DeviceViewModel() override;

    [[nodiscard]] QString connectionState() const;
    [[nodiscard]] bool isReady() const;
    [[nodiscard]] bool isBusy() const;
    [[nodiscard]] QString statusMessage() const;

    [[nodiscard]] QString deviceName() const;
    [[nodiscard]] QString manufacturer() const;
    [[nodiscard]] QString vendorIdHex() const;
    [[nodiscard]] QString productIdHex() const;

    [[nodiscard]] QString protocolVersionHex() const;
    [[nodiscard]] int layerCount() const;

    [[nodiscard]] bool rgbLightingSupported() const;
    [[nodiscard]] bool perKeyLightingSupported() const;
    [[nodiscard]] bool screenSupported() const;
    [[nodiscard]] bool macrosSupported() const;
    [[nodiscard]] bool multipleLayersSupported() const;
    [[nodiscard]] bool wirelessCapable() const;

public slots:
    void connectToDevice();
    void disconnectFromDevice();

signals:
    void connectionStateChanged();
    void statusMessageChanged();
    void deviceInfoChanged();
    void protocolInfoChanged();
    void capabilitiesChanged();

private:
    void setState(core::DeviceState state);
    void setStatusMessage(QString message);
    void refreshProtocolInfo();

    std::shared_ptr<core::DeviceManager> manager_;

    core::DeviceState state_ = core::DeviceState::Disconnected;
    QString statusMessage_;

    QString deviceName_;
    QString manufacturer_;
    QString vendorIdHex_;
    QString productIdHex_;

    QString protocolVersionHex_ = QStringLiteral("—");
    int layerCount_ = 0;

    core::DeviceCapabilities capabilities_;
};

} // namespace zuoya::ui
