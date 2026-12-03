#pragma once

#include <array>
#include <memory>

#include <QAbstractListModel>
#include <QString>
#include <QVector>

#include "core/DeviceManager/DeviceManager.h"

namespace zuoya::ui {

// ---------------------------------------------------------------------------
// MacrosViewModel (Phase 8, spec section 17; writing to the device was added
// later — see below)
//
// A full local macro editor (create/edit/record
// real keypresses) + read/WRITE of the device's macro buffer.
//
// The buffer content format is confirmed by real captured traffic of a
// macro write on this device (`macros.pcapng`) and cross-checked against
// the QMK source — see PROTOCOL.md, "Macros: read and write
// confirmed", and core/Protocol/MacroCodec.h. This is NOT a round-trip test of
// THIS project's own code on real hardware — only of third-party code + QMK
// documentation — so the first real write to the device should be done
// carefully and its result verified (the device remains in RAM mode:
// id_custom_save is not called, changes won't survive the keyboard
// losing power).
//
// The macro buffer is ONE shared 512-byte buffer for all 16 slots
// (separated by 0x00 terminators, not independently addressable regions) —
// so reading/writing always happens for ALL 16 slots at once, not
// one at a time (see readAllFromDevice()/writeAllToDevice()).
// ---------------------------------------------------------------------------

enum class MacroEventType { KeyDown, KeyUp, KeyTap, Delay, Text };

struct MacroEvent {
    MacroEventType type = MacroEventType::KeyDown;
    uint16_t keycode = 0; // for KeyDown/KeyUp/KeyTap
    int delayMs = 0;      // for Delay
    QString text;         // for Text (printable ASCII only, see MacroCodec.h)
};

class MacrosViewModel final : public QAbstractListModel {
    // See the comment at KeymapViewModel.h — the tr() context here is
    // "zuoya::ui::MacrosViewModel" (with namespace).
    Q_OBJECT

    Q_PROPERTY(int slotCount READ slotCount CONSTANT)
    Q_PROPERTY(int currentSlot READ currentSlot WRITE setCurrentSlot NOTIFY currentSlotChanged)
    Q_PROPERTY(QString currentSlotName READ currentSlotName WRITE setCurrentSlotName NOTIFY
                   currentSlotChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    enum Roles {
        EventTypeRole = Qt::UserRole + 1,
        DescriptionRole,
        DelayMsRole,
    };
    Q_ENUM(Roles)

    explicit MacrosViewModel(std::shared_ptr<core::DeviceManager> manager,
                              QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int slotCount() const { return static_cast<int>(slots_.size()); }
    [[nodiscard]] int currentSlot() const { return currentSlot_; }
    void setCurrentSlot(int slot);
    [[nodiscard]] QString currentSlotName() const;
    void setCurrentSlotName(QString name);
    [[nodiscard]] bool recording() const { return recording_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString statusMessage() const { return statusMessage_; }

public slots:
    void addKeyDown(int code);
    void addKeyUp(int code);
    void addKeyTap(int code);
    void addDelay(int ms);
    void setEventDelay(int row, int ms);
    void addText(const QString& text);
    void removeEvent(int index);
    void clearEvents();

    // Changes the order of events in the current slot — used when
    // drag-and-dropping with the mouse in the list (see MacrosPage.qml). Both indices
    // must be within the bounds of the current event list.
    void moveEvent(int fromIndex, int toIndex);

    // Recording real keypresses (spec, section 17: Start Recording -> User
    // presses keys -> Events captured -> Stop Recording -> Macro
    // generated). handleKeyPressed/Released are called from QML
    // (Keys.onPressed/onReleased) with a Qt::Key code.
    void startRecording();
    void stopRecording();
    void handleKeyPressed(int qtKey);
    void handleKeyReleased(int qtKey);

    // Reads the entire macro buffer from the device (all 16 slots at once —
    // see the class comment) and REPLACES all local slots with the decoded
    // content. Unsaved local changes will be lost — QML
    // should warn the user before calling this.
    void readAllFromDevice();

    // Encodes all 16 local slots into a 512-byte buffer (see
    // core::protocol::MacroCodec) and writes it to the device in full —
    // the write touches ALL slots simultaneously (the boundaries of one macro in
    // the shared buffer depend on the lengths of all preceding ones). Device RAM
    // only — id_custom_save is not called (see the class comment).
    void writeAllToDevice();

signals:
    void currentSlotChanged();
    void recordingChanged();
    void loadingChanged();
    void statusMessageChanged();

private:
    void setStatusMessage(QString message);
    void setLoading(bool loading);
    QVector<MacroEvent>& currentEvents();
    [[nodiscard]] const QVector<MacroEvent>& currentEvents() const;

    std::shared_ptr<core::DeviceManager> manager_;

    static constexpr int kSlotCount = 16; // confirmed, see PROTOCOL.md
    std::array<QVector<MacroEvent>, kSlotCount> slots_;
    std::array<QString, kSlotCount> slotNames_;

    int currentSlot_ = 0;
    bool recording_ = false;
    bool loading_ = false;
    QString statusMessage_;
};

} // namespace zuoya::ui
