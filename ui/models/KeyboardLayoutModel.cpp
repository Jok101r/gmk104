#include "ui/models/KeyboardLayoutModel.h"

#include <QRectF>

#include "ui/models/KeyboardLayout.h"

namespace zuoya::ui {

QVariantList KeyboardLayoutModel::keyRects() const {
    QVariantList rects;
    const auto& layout = confirmedZuoyaGmk104Layout();
    rects.reserve(static_cast<qsizetype>(layout.size()));
    for (const auto& key : layout) {
        rects.push_back(QRectF(static_cast<qreal>(key.x),
                               static_cast<qreal>(key.y),
                               static_cast<qreal>(key.width),
                               static_cast<qreal>(key.height)));
    }
    return rects;
}

KeyboardLayoutModel::KeyboardLayoutModel(QObject* parent) : QAbstractListModel(parent) {}

int KeyboardLayoutModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(confirmedZuoyaGmk104Layout().size());
}

QVariant KeyboardLayoutModel::data(const QModelIndex& index, int role) const {
    const auto& layout = confirmedZuoyaGmk104Layout();
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(layout.size())) {
        return {};
    }
    const KeyDefinition& k = layout[static_cast<size_t>(index.row())];
    switch (role) {
        case KeyIdRole:
            return QString::fromStdString(k.id);
        case LabelRole:
            return QString::fromStdString(k.label);
        case XRole:
            return k.x;
        case YRole:
            return k.y;
        case WidthRole:
            return k.width;
        case HeightRole:
            return k.height;
        case HasOffsetRole:
            return k.layerBufferOffset.has_value();
        case SelectedRole:
            return selectedRows_.contains(index.row());
        case BindingLabelRole:
            return bindingLabelsByRow_.value(index.row());
        case LayerOffsetRole:
            return k.layerBufferOffset.has_value() ? QVariant(*k.layerBufferOffset) : QVariant();
        default:
            return {};
    }
}

QHash<int, QByteArray> KeyboardLayoutModel::roleNames() const {
    return {
        {KeyIdRole, "keyId"},           {LabelRole, "label"},
        {XRole, "keyX"},                {YRole, "keyY"},
        {WidthRole, "keyWidth"},        {HeightRole, "keyHeight"},
        {HasOffsetRole, "hasOffset"},   {SelectedRole, "selected"},
        {BindingLabelRole, "bindingLabel"}, {LayerOffsetRole, "layerOffset"},
    };
}

int KeyboardLayoutModel::selectedCount() const {
    return static_cast<int>(selectedRows_.size());
}

void KeyboardLayoutModel::toggleSelection(int row, bool additive) {
    const auto& layout = confirmedZuoyaGmk104Layout();
    if (row < 0 || row >= static_cast<int>(layout.size())) {
        return;
    }

    if (!additive) {
        const auto previouslySelected = selectedRows_;
        selectedRows_.clear();
        for (int r : previouslySelected) {
            const QModelIndex idx = index(r);
            emit dataChanged(idx, idx, {SelectedRole});
        }
    }

    if (selectedRows_.contains(row)) {
        selectedRows_.remove(row);
    } else {
        selectedRows_.insert(row);
    }

    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {SelectedRole});
    emit selectionChanged();
}

void KeyboardLayoutModel::clearSelection() {
    if (selectedRows_.isEmpty()) {
        return;
    }
    const auto previouslySelected = selectedRows_;
    selectedRows_.clear();
    for (int r : previouslySelected) {
        const QModelIndex idx = index(r);
        emit dataChanged(idx, idx, {SelectedRole});
    }
    emit selectionChanged();
}

QList<int> KeyboardLayoutModel::selectedRows() const {
    return QList<int>(selectedRows_.begin(), selectedRows_.end());
}

void KeyboardLayoutModel::setBindingLabels(const QMap<int, QString>& bindingsByOffset) {
    const auto& layout = confirmedZuoyaGmk104Layout();
    bindingLabelsByRow_.clear();
    for (size_t row = 0; row < layout.size(); ++row) {
        const auto& k = layout[row];
        if (k.layerBufferOffset.has_value()) {
            const auto it = bindingsByOffset.find(static_cast<int>(*k.layerBufferOffset));
            if (it != bindingsByOffset.end()) {
                bindingLabelsByRow_[static_cast<int>(row)] = it.value();
            }
        }
    }
    if (!layout.empty()) {
        emit dataChanged(index(0), index(static_cast<int>(layout.size()) - 1), {BindingLabelRole});
    }
}

QStringList KeyboardLayoutModel::selectedKeyIds() const {
    const auto& layout = confirmedZuoyaGmk104Layout();
    QStringList ids;
    for (int row : selectedRows_) {
        if (row >= 0 && row < static_cast<int>(layout.size())) {
            ids.push_back(QString::fromStdString(layout[static_cast<size_t>(row)].id));
        }
    }
    return ids;
}

} // namespace zuoya::ui
