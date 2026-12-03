#pragma once

#include <memory>
#include <vector>

#include <QObject>
#include <QString>
#include <QVariantList>

#include "core/DeviceManager/DeviceManager.h"
#include "ui/models/KeyboardLayoutModel.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// KeymapViewModel (Phase 6, spec section 15/16)
//
// Bridge between QML and core::DeviceManager::readKeymapLayer/writeKeymapEntry.
// Holds the current layer (0..layerCount-1), updates KeyboardLayoutModel
// with labels of the current assignments, applies new assignments to the SELECTED
// keys (there can be several — multi-selection, spec section 14).
//
// IMPORTANT: writes go ONLY to the device's volatile memory (see
// DeviceManager::writeKeymapEntry — id_custom_save is deliberately not
// called). After the keyboard loses power, unsaved
// changes will be lost — this is expected at this stage (spec, section
// 48, "don't send unknown/unverified commands"; save-to-device
// will appear only after separate confirmation of the save protocol).
// ---------------------------------------------------------------------------
class KeymapViewModel final : public QObject {
    // IMPORTANT: tr() in this class uses the FULL namespace-qualified name
    // ("zuoya::ui::KeymapViewModel") as the translation context — MOC generates
    // className() with the namespace (Qt6, full support for nested namespaces), while
    // Q_DECLARE_TR_FUNCTIONS conflicts with tr(), which Q_OBJECT itself already
    // declares (redeclaration). So all .ts files use the context
    // "zuoya::ui::KeymapViewModel" (with namespace), not the bare class name —
    // see resources/translations/*.ts and PROTOCOL.md/project memory
    // (discovered 2026-09-04: C++ tr() translations were silently not working because of
    // this mismatch).
    Q_OBJECT

    Q_PROPERTY(int currentLayer READ currentLayer NOTIFY currentLayerChanged)
    Q_PROPERTY(int layerCount READ layerCount NOTIFY layerCountChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(bool layerLoaded READ layerLoaded NOTIFY assignedBindingsChanged)
    Q_PROPERTY(QVariantList assignedBindings READ assignedBindings NOTIFY assignedBindingsChanged)

    Q_PROPERTY(int selectedKeyCount READ selectedKeyCount NOTIFY selectionInfoChanged)
    Q_PROPERTY(QString selectedKeyLabel READ selectedKeyLabel NOTIFY selectionInfoChanged)
    Q_PROPERTY(QString selectedKeyBinding READ selectedKeyBinding NOTIFY selectionInfoChanged)
    Q_PROPERTY(bool selectedKeyAssignable READ selectedKeyAssignable NOTIFY selectionInfoChanged)

public:
    KeymapViewModel(std::shared_ptr<core::DeviceManager> manager, KeyboardLayoutModel* layoutModel,
                     QObject* parent = nullptr);

    [[nodiscard]] int currentLayer() const { return currentLayer_; }
    [[nodiscard]] int layerCount() const { return layerCount_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }
    [[nodiscard]] bool layerLoaded() const { return !currentLayerBuffer_.empty(); }
    [[nodiscard]] QVariantList assignedBindings() const { return assignedBindings_; }

    [[nodiscard]] int selectedKeyCount() const;
    [[nodiscard]] QString selectedKeyLabel() const;
    [[nodiscard]] QString selectedKeyBinding() const;
    [[nodiscard]] bool selectedKeyAssignable() const;

    // A flat confirmed code catalog for the UI selection palette (spec,
    // section 15): [{code, name, label, categoryName}, ...]. Only codes with
    // a confirmed value (see core::protocol::confirmedKeycodeCatalog) —
    // Mouse/Macro/Special Function are deliberately NOT represented here, since
    // there's no confirmed protocol for them yet (see PROTOCOL.md).
    Q_INVOKABLE QVariantList keycodeCatalog() const;

    // A separate catalog of underglow/RGB-lighting "hotkey" quantum keycodes
    // (0x7820-0x782A) — per user request, see core::protocol::
    // rgbControlKeycodeCatalog() for a detailed breakdown of the provenance of
    // each value (two independent sources vs QMK-only). Deliberately not
    // merged with keycodeCatalog() above — different level of
    // evidentiary confidence.
    Q_INVOKABLE QVariantList rgbControlKeycodeCatalog() const;

public slots:
    void setCurrentLayer(int layer);
    void reload();
    void assignKeycodeToSelection(int code);

signals:
    void currentLayerChanged();
    void layerCountChanged();
    void loadingChanged();
    void statusMessageChanged();
    void assignedBindingsChanged();
    void selectionInfoChanged();

private:
    void applyLayerBuffer(const std::vector<uint8_t>& buffer);
    void setLoading(bool loading);
    void setStatusMessage(QString message);

    std::shared_ptr<core::DeviceManager> manager_;
    KeyboardLayoutModel* layoutModel_; // not owned — lifetime managed by Application

    int currentLayer_ = 0;
    int layerCount_ = 0;
    bool loading_ = false;
    QString statusMessage_;

    std::vector<uint8_t> currentLayerBuffer_;
    QVariantList assignedBindings_;
};

} // namespace zuoya::ui
