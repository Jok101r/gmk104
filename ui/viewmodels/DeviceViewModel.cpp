#include "ui/viewmodels/DeviceViewModel.h"

#include <sstream>

#include <QMetaObject>

namespace zuoya::ui {

using core::DeviceState;

namespace {

QString hex16(uint16_t value) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << value;
    return QString::fromStdString(oss.str());
}

} // namespace

DeviceViewModel::DeviceViewModel(std::shared_ptr<core::DeviceManager> manager, QObject* parent)
    : QObject(parent), manager_(std::move(manager)) {
    // IMPORTANT: this callback is invoked by DeviceManager on ITS OWN
    // thread (connectThread_ or the CommandQueue worker), NOT on the Qt UI thread.
    // QMetaObject::invokeMethod with Qt::QueuedConnection moves execution
    // to the thread that owns `this` (the Qt UI thread, since
    // DeviceViewModel is created in Application on the main thread).
    manager_->setStateChangedCallback([this](DeviceState state) {
        QMetaObject::invokeMethod(this, [this, state]() { setState(state); },
                                   Qt::QueuedConnection);
    });
}

DeviceViewModel::~DeviceViewModel() {
    if (manager_) {
        manager_->setStateChangedCallback(nullptr);
    }
}

void DeviceViewModel::setState(core::DeviceState state) {
    state_ = state;

    if (state == DeviceState::Disconnected || state == DeviceState::Error) {
        deviceName_.clear();
        manufacturer_.clear();
        vendorIdHex_.clear();
        productIdHex_.clear();
        protocolVersionHex_ = QStringLiteral("—");
        layerCount_ = 0;
        capabilities_ = core::DeviceCapabilities{};
        emit deviceInfoChanged();
        emit protocolInfoChanged();
        emit capabilitiesChanged();
    }

    switch (state) {
        case DeviceState::Disconnected:
            setStatusMessage(tr("No keyboard connected"));
            break;
        case DeviceState::Discovering:
            setStatusMessage(tr("Looking for the keyboard…"));
            break;
        case DeviceState::Connecting:
            setStatusMessage(tr("Connecting…"));
            break;
        case DeviceState::Connected:
            setStatusMessage(tr("Connected, reading device info…"));
            break;
        case DeviceState::Synchronizing:
            setStatusMessage(tr("Synchronizing…"));
            break;
        case DeviceState::Ready: {
            if (auto device = manager_->currentDevice()) {
                deviceName_ = QString::fromStdString(device->product);
                manufacturer_ = QString::fromStdString(device->manufacturer);
                vendorIdHex_ = hex16(device->vendorId);
                productIdHex_ = hex16(device->productId);
                emit deviceInfoChanged();
            }
            capabilities_ = manager_->capabilities();
            emit capabilitiesChanged();
            refreshProtocolInfo();
            setStatusMessage(tr("Keyboard settings are up to date"));
            break;
        }
        case DeviceState::Updating:
            setStatusMessage(tr("Firmware update is not supported yet"));
            break;
        case DeviceState::Error:
            setStatusMessage(tr("Connection failed. Please reconnect the keyboard and try again."));
            break;
        case DeviceState::Reconnecting:
            setStatusMessage(tr("Connection lost. Trying to reconnect…"));
            break;
    }

    emit connectionStateChanged();
}

void DeviceViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

void DeviceViewModel::refreshProtocolInfo() {
    manager_->getProtocolVersion([this](core::Result<uint16_t> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasValue()) {
                    protocolVersionHex_ = hex16(result.value());
                    emit protocolInfoChanged();
                }
            },
            Qt::QueuedConnection);
    });
    manager_->getLayerCount([this](core::Result<uint8_t> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                if (result.hasValue()) {
                    layerCount_ = result.value();
                    emit protocolInfoChanged();
                }
            },
            Qt::QueuedConnection);
    });
}

void DeviceViewModel::connectToDevice() {
    manager_->connect(core::DeviceManager::confirmedZuoyaGmk104Filter());
}

void DeviceViewModel::disconnectFromDevice() { manager_->disconnect(); }

QString DeviceViewModel::connectionState() const {
    return QString::fromUtf8(core::toString(state_));
}

bool DeviceViewModel::isReady() const { return state_ == DeviceState::Ready; }

bool DeviceViewModel::isBusy() const {
    return state_ == DeviceState::Discovering || state_ == DeviceState::Connecting ||
           state_ == DeviceState::Connected || state_ == DeviceState::Synchronizing ||
           state_ == DeviceState::Reconnecting;
}

QString DeviceViewModel::statusMessage() const { return statusMessage_; }
QString DeviceViewModel::deviceName() const { return deviceName_; }
QString DeviceViewModel::manufacturer() const { return manufacturer_; }
QString DeviceViewModel::vendorIdHex() const { return vendorIdHex_; }
QString DeviceViewModel::productIdHex() const { return productIdHex_; }
QString DeviceViewModel::protocolVersionHex() const { return protocolVersionHex_; }
int DeviceViewModel::layerCount() const { return layerCount_; }

bool DeviceViewModel::rgbLightingSupported() const { return capabilities_.rgbLighting; }
bool DeviceViewModel::perKeyLightingSupported() const { return capabilities_.perKeyLighting; }
bool DeviceViewModel::screenSupported() const { return capabilities_.screen; }
bool DeviceViewModel::macrosSupported() const { return capabilities_.macros; }
bool DeviceViewModel::multipleLayersSupported() const { return capabilities_.multipleLayers; }
bool DeviceViewModel::wirelessCapable() const { return capabilities_.wirelessMode; }

} // namespace zuoya::ui
