#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariant>

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// KeyboardLayoutModel
//
// A thin Qt wrapper around confirmedZuoyaGmk104Layout() (see KeyboardLayout.h)
// for consumption from QML (Repeater/GridView). Contains no protocol
// logic itself — only geometry + the current selection (spec, section
// 14: single/multi selection, hover).
// ---------------------------------------------------------------------------
class KeyboardLayoutModel final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList keyRects READ keyRects CONSTANT)

public:
    enum Roles {
        KeyIdRole = Qt::UserRole + 1,
        LabelRole,
        XRole,
        YRole,
        WidthRole,
        HeightRole,
        HasOffsetRole,
        SelectedRole,
        BindingLabelRole,
        LayerOffsetRole,
    };
    Q_ENUM(Roles)

    explicit KeyboardLayoutModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int selectedCount() const;
    [[nodiscard]] QVariantList keyRects() const;

    // Key selection (spec, section 14: single + multi selection).
    Q_INVOKABLE void toggleSelection(int row, bool additive);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE QStringList selectedKeyIds() const;
    [[nodiscard]] QList<int> selectedRows() const;

    // Updates the displayed labels for the current assignment (Phase 6, spec
    // section 14: "display current assignment"). bindings — a QMap from
    // layerBufferOffset (see KeyDefinition) to a human-readable label;
    // keys without a corresponding entry get an empty string.
    Q_INVOKABLE void setBindingLabels(const QMap<int, QString>& bindingsByOffset);

signals:
    void selectionChanged();

private:
    QSet<int> selectedRows_;
    QHash<int, QString> bindingLabelsByRow_;
};

} // namespace zuoya::ui
