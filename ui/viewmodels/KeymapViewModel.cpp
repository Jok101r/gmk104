#include "ui/viewmodels/KeymapViewModel.h"

#include <algorithm>

#include <QMap>
#include <QMetaObject>
#include <QVariantMap>

#include "core/Protocol/QmkKeycodes.h"
#include "ui/models/KeyboardLayout.h"

namespace zuoya::ui {

using core::protocol::KeyCategory;

namespace {

QString categoryName(KeyCategory category) {
    switch (category) {
        case KeyCategory::Standard: return QStringLiteral("Standard");
        case KeyCategory::Modifier: return QStringLiteral("Modifiers");
        case KeyCategory::Media: return QStringLiteral("Media");
        case KeyCategory::System: return QStringLiteral("System");
        case KeyCategory::Numpad: return QStringLiteral("Numpad");
        case KeyCategory::RgbControl: return QStringLiteral("Underglow (RGB) Hotkeys");
        case KeyCategory::Macro: return QStringLiteral("Macros");
        case KeyCategory::Unknown: return QStringLiteral("Other");
    }
    return QStringLiteral("Other");
}

} // namespace

KeymapViewModel::KeymapViewModel(std::shared_ptr<core::DeviceManager> manager,
                                  KeyboardLayoutModel* layoutModel, QObject* parent)
    : QObject(parent), manager_(std::move(manager)), layoutModel_(layoutModel) {
    if (layoutModel_) {
        connect(layoutModel_, &KeyboardLayoutModel::selectionChanged, this,
                &KeymapViewModel::selectionInfoChanged);
    }
}

void KeymapViewModel::setLoading(bool loading) {
    if (loading_ == loading) return;
    loading_ = loading;
    emit loadingChanged();
}

void KeymapViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

void KeymapViewModel::setCurrentLayer(int layer) {
    if (loading_ || layer < 0 || layer >= layerCount_ || layer == currentLayer_) {
        return;
    }
    currentLayer_ = layer;
    emit currentLayerChanged();
    reload();
}

void KeymapViewModel::reload() {
    setLoading(true);
    const int layerCount = static_cast<int>(manager_->capabilities().layerCount);
    if (layerCount_ != layerCount) {
        layerCount_ = layerCount;
        emit layerCountChanged();
    }
    if (currentLayer_ >= layerCount_) {
        currentLayer_ = 0;
        emit currentLayerChanged();
    }
    const int layer = currentLayer_;
    setStatusMessage(tr("Reading layer %1 from the keyboard…").arg(layer));

    manager_->readKeymapLayer(
        static_cast<uint8_t>(layer), [this, layer](core::Result<std::vector<uint8_t>> result) {
            QMetaObject::invokeMethod(
                this,
                [this, layer, result]() {
                    if (layer != currentLayer_) return;
                    if (result.hasError()) {
                        applyLayerBuffer({});
                        setStatusMessage(tr("Failed to read layer %1: %2")
                                              .arg(layer)
                                              .arg(QString::fromStdString(
                                                  result.error().toLogString())));
                    } else {
                        applyLayerBuffer(result.value());
                        setStatusMessage(tr("Layer %1 loaded").arg(layer));
                    }
                    setLoading(false);
                },
                Qt::QueuedConnection);
        });
}

void KeymapViewModel::applyLayerBuffer(const std::vector<uint8_t>& buffer) {
    currentLayerBuffer_ = buffer;
    const auto& layout = confirmedZuoyaGmk104Layout();
    QVariantList assignments;
    QMap<int, QString> labels;
    for (size_t offset = 0; offset + 1 < buffer.size(); offset += 2) {
        const auto code = static_cast<uint16_t>((buffer[offset] << 8) | buffer[offset + 1]);
        const auto info = core::protocol::findKeycode(code);
        QString label;
        if (info && info->category == KeyCategory::Macro) {
            // Translated label — same logic as in keycodeCatalog()
            // below (not info->label from the C++ catalog directly), otherwise
            // the "Current:" field here showed the untranslated English "Macro N",
            // while the Macros page showed the localized "Macro N" (e.g. Russian
            // "Макрос N") for the same slot (user complaint). Base 0x7702, NOT 0x7700 — see
            // QmkKeycodes.h.
            label = tr("Macro %1").arg(code - 0x7702 + 1);
        } else if (info) {
            label = QString::fromStdString(info->label);
        } else {
            label = code == 0 ? QStringLiteral("—") : tr("0x%1").arg(code, 4, 16, QChar('0'));
        }
        labels[static_cast<int>(offset)] = label;

        if (info && (info->category == KeyCategory::RgbControl ||
                     info->category == KeyCategory::Macro)) {
            const auto key = std::find_if(layout.begin(), layout.end(), [offset](const auto& entry) {
                return entry.layerBufferOffset == offset;
            });
            const auto keyLabel = key == layout.end()
                ? tr("Matrix slot %1").arg(offset / 2 + 1)
                : QString::fromStdString(key->label);
            assignments.append(QVariantMap{{"keyLabel", keyLabel}, {"bindingLabel", label}});
        }
    }
    if (layoutModel_) {
        layoutModel_->setBindingLabels(labels);
    }
    assignedBindings_ = std::move(assignments);
    emit assignedBindingsChanged();
    emit selectionInfoChanged();
}

int KeymapViewModel::selectedKeyCount() const {
    return layoutModel_ ? static_cast<int>(layoutModel_->selectedRows().size()) : 0;
}

QString KeymapViewModel::selectedKeyLabel() const {
    if (!layoutModel_) return {};
    const auto rows = layoutModel_->selectedRows();
    if (rows.size() != 1) {
        return rows.isEmpty() ? QString() : tr("%1 keys selected").arg(rows.size());
    }
    return layoutModel_->data(layoutModel_->index(rows.first()), KeyboardLayoutModel::LabelRole)
        .toString();
}

QString KeymapViewModel::selectedKeyBinding() const {
    if (!layoutModel_) return {};
    const auto rows = layoutModel_->selectedRows();
    if (rows.size() != 1) return {};
    return layoutModel_->data(layoutModel_->index(rows.first()), KeyboardLayoutModel::BindingLabelRole)
        .toString();
}

bool KeymapViewModel::selectedKeyAssignable() const {
    if (!layoutModel_) return false;
    const auto rows = layoutModel_->selectedRows();
    if (rows.isEmpty()) return false;
    for (int row : rows) {
        if (!layoutModel_->data(layoutModel_->index(row), KeyboardLayoutModel::HasOffsetRole)
                 .toBool()) {
            return false;
        }
    }
    return true;
}

QVariantList KeymapViewModel::keycodeCatalog() const {
    QVariantList result;
    for (const auto& info : core::protocol::confirmedKeycodeCatalog()) {
        QVariantMap entry;
        entry["code"] = info.code;
        entry["name"] = QString::fromStdString(info.name);
        entry["label"] = QString::fromStdString(info.label);
        entry["categoryName"] = categoryName(info.category);
        result.push_back(entry);
    }
    // Macros (0x7702-0x7711, base 0x7702 — NOT 0x7700, see
    // macroKeycodeCatalog() in QmkKeycodes.h) — can be assigned to any
    // key just like regular codes, so they go right here rather than in a
    // separate palette (unlike RgbControl, which has its own page).
    for (const auto& info : core::protocol::macroKeycodeCatalog()) {
        QVariantMap entry;
        entry["code"] = info.code;
        entry["name"] = QString::fromStdString(info.name);
        // Translated label (not info.label from the C++ catalog directly,
        // as for the other categories) — otherwise this showed the English
        // "Macro N", while the Macros page showed the localized "Macro N"
        // (e.g. Russian "Макрос N") for the very same slot (user complaint: "macro 1 doesn't
        // match Макрос 1"). code - 0x7702 gives the slot index (0-15), the label on
        // the Macros page is built as index+1 the same way.
        entry["label"] = tr("Macro %1").arg(info.code - 0x7702 + 1);
        entry["categoryName"] = categoryName(info.category);
        result.push_back(entry);
    }
    return result;
}

QVariantList KeymapViewModel::rgbControlKeycodeCatalog() const {
    QVariantList result;
    for (const auto& info : core::protocol::rgbControlKeycodeCatalog()) {
        QVariantMap entry;
        entry["code"] = info.code;
        entry["name"] = QString::fromStdString(info.name);
        entry["label"] = QString::fromStdString(info.label);
        entry["categoryName"] = categoryName(info.category);
        result.push_back(entry);
    }
    return result;
}

void KeymapViewModel::assignKeycodeToSelection(int code) {
    if (!layoutModel_ || loading_ || !layerLoaded() || !selectedKeyAssignable()) {
        return;
    }
    const auto rows = layoutModel_->selectedRows();

    for (int row : rows) {
        const QVariant offsetVariant =
            layoutModel_->data(layoutModel_->index(row), KeyboardLayoutModel::LayerOffsetRole);
        if (!offsetVariant.isValid()) continue;
        const auto offset = static_cast<uint16_t>(offsetVariant.toInt());

        setLoading(true);
        manager_->writeKeymapEntry(
            static_cast<uint8_t>(currentLayer_), offset, static_cast<uint16_t>(code),
            [this](core::Result<void> result) {
                QMetaObject::invokeMethod(
                    this,
                    [this, result]() {
                        setLoading(false);
                        if (result.hasError()) {
                            setStatusMessage(tr("Failed to apply key binding: %1")
                                                  .arg(QString::fromStdString(
                                                      result.error().toLogString())));
                            return;
                        }
                        setStatusMessage(tr("Applied (device RAM only — not saved to onboard "
                                             "memory yet)"));
                        reload();
                    },
                    Qt::QueuedConnection);
            });
    }
}

} // namespace zuoya::ui
