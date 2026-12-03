#include "ui/viewmodels/MacrosViewModel.h"

#include <optional>

#include <QMetaObject>
#include <Qt>

#include "core/Protocol/MacroCodec.h"
#include "core/Protocol/QmkKeycodes.h"

namespace zuoya::ui {

namespace {

// Mapping of Qt::Key -> confirmed QMK code (core::protocol::
// confirmedKeycodeCatalog). Only keys for which we have a
// confirmed value — the rest (e.g. characters specific to a
// particular keyboard layout) are simply not recorded during "Record".
std::optional<uint16_t> qtKeyToConfirmedKeycode(int qtKey) {
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return static_cast<uint16_t>(0x04 + (qtKey - Qt::Key_A));
    }
    if (qtKey >= Qt::Key_1 && qtKey <= Qt::Key_9) {
        return static_cast<uint16_t>(0x1E + (qtKey - Qt::Key_1));
    }
    switch (qtKey) {
        case Qt::Key_0: return 0x27;
        case Qt::Key_Return:
        case Qt::Key_Enter: return 0x28;
        case Qt::Key_Escape: return 0x29;
        case Qt::Key_Backspace: return 0x2A;
        case Qt::Key_Tab: return 0x2B;
        case Qt::Key_Space: return 0x2C;
        case Qt::Key_Minus: return 0x2D;
        case Qt::Key_Equal: return 0x2E;
        case Qt::Key_BracketLeft: return 0x2F;
        case Qt::Key_BracketRight: return 0x30;
        case Qt::Key_Backslash: return 0x31;
        case Qt::Key_Semicolon: return 0x33;
        case Qt::Key_Apostrophe: return 0x34;
        case Qt::Key_QuoteLeft: return 0x35;
        case Qt::Key_Comma: return 0x36;
        case Qt::Key_Period: return 0x37;
        case Qt::Key_Slash: return 0x38;
        case Qt::Key_CapsLock: return 0x39;
        case Qt::Key_Insert: return 0x49;
        case Qt::Key_Home: return 0x4A;
        case Qt::Key_PageUp: return 0x4B;
        case Qt::Key_Delete: return 0x4C;
        case Qt::Key_End: return 0x4D;
        case Qt::Key_PageDown: return 0x4E;
        case Qt::Key_Right: return 0x4F;
        case Qt::Key_Left: return 0x50;
        case Qt::Key_Down: return 0x51;
        case Qt::Key_Up: return 0x52;
        case Qt::Key_Shift: return 0xE1;
        case Qt::Key_Control: return 0xE0;
        case Qt::Key_Alt: return 0xE2;
        case Qt::Key_Meta: return 0xE3;
        default:
            if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F12) {
                return static_cast<uint16_t>(0x3A + (qtKey - Qt::Key_F1));
            }
            return std::nullopt;
    }
}

QString keyLabel(uint16_t keycode) {
    auto info = core::protocol::findKeycode(keycode);
    return info.has_value() ? QString::fromStdString(info->label)
                             : QStringLiteral("0x%1").arg(keycode, 2, 16, QChar('0'));
}

QString describeEvent(const MacroEvent& event) {
    // MacrosViewModel::tr(), not QObject::tr() — the translation context must be
    // "zuoya::ui::MacrosViewModel" (see the class comment at KeymapViewModel.h),
    // otherwise these strings won't find a translation and stay in English.
    switch (event.type) {
        case MacroEventType::KeyDown:
            return MacrosViewModel::tr("Key Down: %1").arg(keyLabel(event.keycode));
        case MacroEventType::KeyUp:
            return MacrosViewModel::tr("Key Up: %1").arg(keyLabel(event.keycode));
        case MacroEventType::KeyTap:
            return MacrosViewModel::tr("Key Tap: %1").arg(keyLabel(event.keycode));
        case MacroEventType::Delay:
            return MacrosViewModel::tr("Delay %1 ms").arg(event.delayMs);
        case MacroEventType::Text:
            return MacrosViewModel::tr("Type text: \"%1\"").arg(event.text);
    }
    return {};
}

core::protocol::MacroAction toMacroAction(const MacroEvent& event) {
    switch (event.type) {
        case MacroEventType::KeyDown:
            return core::protocol::MacroAction::makeDown(static_cast<uint8_t>(event.keycode));
        case MacroEventType::KeyUp:
            return core::protocol::MacroAction::makeUp(static_cast<uint8_t>(event.keycode));
        case MacroEventType::KeyTap:
            return core::protocol::MacroAction::makeTap(static_cast<uint8_t>(event.keycode));
        case MacroEventType::Delay:
            return core::protocol::MacroAction::makeDelay(static_cast<uint32_t>(event.delayMs));
        case MacroEventType::Text:
            return core::protocol::MacroAction::makeText(event.text.toStdString());
    }
    return core::protocol::MacroAction::makeDelay(0);
}

MacroEvent fromMacroAction(const core::protocol::MacroAction& action) {
    MacroEvent event;
    switch (action.type) {
        case core::protocol::MacroActionType::Down:
            event.type = MacroEventType::KeyDown;
            event.keycode = action.keycode;
            break;
        case core::protocol::MacroActionType::Up:
            event.type = MacroEventType::KeyUp;
            event.keycode = action.keycode;
            break;
        case core::protocol::MacroActionType::Tap:
            event.type = MacroEventType::KeyTap;
            event.keycode = action.keycode;
            break;
        case core::protocol::MacroActionType::Delay:
            event.type = MacroEventType::Delay;
            event.delayMs = static_cast<int>(action.delayMs);
            break;
        case core::protocol::MacroActionType::Text:
            event.type = MacroEventType::Text;
            event.text = QString::fromStdString(action.text);
            break;
    }
    return event;
}

} // namespace

MacrosViewModel::MacrosViewModel(std::shared_ptr<core::DeviceManager> manager, QObject* parent)
    : QAbstractListModel(parent), manager_(std::move(manager)) {
    for (int i = 0; i < kSlotCount; ++i) {
        slotNames_[static_cast<size_t>(i)] = tr("Macro %1").arg(i + 1);
    }
}

int MacrosViewModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(currentEvents().size());
}

QVariant MacrosViewModel::data(const QModelIndex& index, int role) const {
    const auto& events = currentEvents();
    if (!index.isValid() || index.row() < 0 || index.row() >= events.size()) {
        return {};
    }
    const auto& event = events[index.row()];
    switch (role) {
        case EventTypeRole:
            switch (event.type) {
                case MacroEventType::KeyDown: return QStringLiteral("KeyDown");
                case MacroEventType::KeyUp: return QStringLiteral("KeyUp");
                case MacroEventType::KeyTap: return QStringLiteral("KeyTap");
                case MacroEventType::Delay: return QStringLiteral("Delay");
                case MacroEventType::Text: return QStringLiteral("Text");
            }
            return {};
        case DescriptionRole:
            return describeEvent(event);
        case DelayMsRole:
            return event.delayMs;
        default:
            return {};
    }
}

QHash<int, QByteArray> MacrosViewModel::roleNames() const {
    return {{EventTypeRole, "eventType"}, {DescriptionRole, "description"}, {DelayMsRole, "delayMs"}};
}

QVector<MacroEvent>& MacrosViewModel::currentEvents() {
    return slots_[static_cast<size_t>(currentSlot_)];
}

const QVector<MacroEvent>& MacrosViewModel::currentEvents() const {
    return slots_[static_cast<size_t>(currentSlot_)];
}

void MacrosViewModel::setCurrentSlot(int slot) {
    if (slot < 0 || slot >= kSlotCount || slot == currentSlot_) return;
    beginResetModel();
    currentSlot_ = slot;
    endResetModel();
    emit currentSlotChanged();
}

QString MacrosViewModel::currentSlotName() const {
    return slotNames_[static_cast<size_t>(currentSlot_)];
}

void MacrosViewModel::setCurrentSlotName(QString name) {
    slotNames_[static_cast<size_t>(currentSlot_)] = std::move(name);
    emit currentSlotChanged();
}

void MacrosViewModel::addKeyDown(int code) {
    const int row = static_cast<int>(currentEvents().size());
    beginInsertRows(QModelIndex(), row, row);
    currentEvents().push_back(MacroEvent{MacroEventType::KeyDown, static_cast<uint16_t>(code), 0, {}});
    endInsertRows();
}

void MacrosViewModel::addKeyUp(int code) {
    const int row = static_cast<int>(currentEvents().size());
    beginInsertRows(QModelIndex(), row, row);
    currentEvents().push_back(MacroEvent{MacroEventType::KeyUp, static_cast<uint16_t>(code), 0, {}});
    endInsertRows();
}

void MacrosViewModel::addKeyTap(int code) {
    const int row = static_cast<int>(currentEvents().size());
    beginInsertRows(QModelIndex(), row, row);
    currentEvents().push_back(MacroEvent{MacroEventType::KeyTap, static_cast<uint16_t>(code), 0, {}});
    endInsertRows();
}

void MacrosViewModel::addDelay(int ms) {
    const int row = static_cast<int>(currentEvents().size());
    beginInsertRows(QModelIndex(), row, row);
    currentEvents().push_back(MacroEvent{MacroEventType::Delay, 0, ms, {}});
    endInsertRows();
}

void MacrosViewModel::setEventDelay(int row, int ms) {
    auto& events = currentEvents();
    if (loading_ || row < 0 || row >= events.size() || ms < 0) return;

    auto& event = events[row];
    if (event.type != MacroEventType::Delay || event.delayMs == ms) return;

    event.delayMs = ms;
    const auto changed = index(row);
    emit dataChanged(changed, changed, {DelayMsRole, DescriptionRole});
}

void MacrosViewModel::addText(const QString& text) {
    if (text.isEmpty()) return;
    const int row = static_cast<int>(currentEvents().size());
    beginInsertRows(QModelIndex(), row, row);
    currentEvents().push_back(MacroEvent{MacroEventType::Text, 0, 0, text});
    endInsertRows();
}

void MacrosViewModel::removeEvent(int index) {
    auto& events = currentEvents();
    if (index < 0 || index >= events.size()) return;
    beginRemoveRows(QModelIndex(), index, index);
    events.remove(index);
    endRemoveRows();
}

void MacrosViewModel::moveEvent(int fromIndex, int toIndex) {
    auto& events = currentEvents();
    if (fromIndex < 0 || fromIndex >= events.size()) return;
    if (toIndex < 0 || toIndex >= events.size()) return;
    if (fromIndex == toIndex) return;

    // beginMoveRows expects the destination in terms of indices BEFORE the move
    // — when moving downward, +1 is needed, otherwise Qt throws an assert (see the
    // QAbstractItemModel::beginMoveRows documentation).
    const int destinationChild = toIndex > fromIndex ? toIndex + 1 : toIndex;
    if (!beginMoveRows(QModelIndex(), fromIndex, fromIndex, QModelIndex(), destinationChild)) {
        return;
    }
    events.move(fromIndex, toIndex);
    endMoveRows();
}

void MacrosViewModel::clearEvents() {
    if (currentEvents().isEmpty()) return;
    beginResetModel();
    currentEvents().clear();
    endResetModel();
}

void MacrosViewModel::startRecording() {
    recording_ = true;
    emit recordingChanged();
    setStatusMessage(tr("Recording… press keys, then Stop Recording"));
}

void MacrosViewModel::stopRecording() {
    recording_ = false;
    emit recordingChanged();
    setStatusMessage(tr("Recording stopped (%1 events captured)").arg(currentEvents().size()));
}

void MacrosViewModel::handleKeyPressed(int qtKey) {
    if (!recording_) return;
    auto code = qtKeyToConfirmedKeycode(qtKey);
    if (!code.has_value()) {
        setStatusMessage(tr("Key not in the confirmed catalog — skipped"));
        return;
    }
    addKeyDown(static_cast<int>(*code));
}

void MacrosViewModel::handleKeyReleased(int qtKey) {
    if (!recording_) return;
    auto code = qtKeyToConfirmedKeycode(qtKey);
    if (!code.has_value()) return;
    addKeyUp(static_cast<int>(*code));
}

void MacrosViewModel::setStatusMessage(QString message) {
    statusMessage_ = std::move(message);
    emit statusMessageChanged();
}

void MacrosViewModel::setLoading(bool loading) {
    if (loading_ == loading) return;
    loading_ = loading;
    emit loadingChanged();
}

void MacrosViewModel::readAllFromDevice() {
    setLoading(true);
    setStatusMessage(tr("Reading macro buffer from device…"));
    manager_->readMacroBuffer([this](core::Result<std::vector<uint8_t>> result) {
        QMetaObject::invokeMethod(
            this,
            [this, result]() {
                setLoading(false);
                if (result.hasError()) {
                    setStatusMessage(tr("Failed to read macro buffer: %1")
                                          .arg(QString::fromStdString(
                                              result.error().toLogString())));
                    return;
                }
                if (result.value().size() != core::protocol::kMacroBufferSize) {
                    setStatusMessage(tr("Unexpected macro buffer size from device"));
                    return;
                }

                std::array<uint8_t, core::protocol::kMacroBufferSize> raw{};
                std::copy(result.value().begin(), result.value().end(), raw.begin());
                const auto decodedSlots = core::protocol::decodeMacroBuffer(raw);

                beginResetModel();
                int nonEmpty = 0;
                for (int i = 0; i < kSlotCount; ++i) {
                    slots_[static_cast<size_t>(i)].clear();
                    for (const auto& action : decodedSlots[static_cast<size_t>(i)]) {
                        slots_[static_cast<size_t>(i)].push_back(fromMacroAction(action));
                    }
                    if (!decodedSlots[static_cast<size_t>(i)].empty()) ++nonEmpty;
                }
                endResetModel();
                emit currentSlotChanged();

                setStatusMessage(
                    tr("Loaded from device: %1 non-empty macro(s) of %2 slots")
                        .arg(nonEmpty)
                        .arg(kSlotCount));
            },
            Qt::QueuedConnection);
    });
}

void MacrosViewModel::writeAllToDevice() {
    // The name isn't "slots" — that's a reserved Qt macro (Q_SLOTS), not
    // just an unfortunate clash with this class's slots_ field.
    std::array<std::vector<core::protocol::MacroAction>, kSlotCount> encodedSlots{};
    for (int i = 0; i < kSlotCount; ++i) {
        for (const auto& event : slots_[static_cast<size_t>(i)]) {
            encodedSlots[static_cast<size_t>(i)].push_back(toMacroAction(event));
        }
    }

    auto encoded = core::protocol::encodeMacroBuffer(encodedSlots);
    if (encoded.hasError()) {
        setStatusMessage(tr("Cannot write: %1")
                              .arg(QString::fromStdString(encoded.error().toLogString())));
        return;
    }

    setLoading(true);
    setStatusMessage(tr("Writing macro buffer to device (RAM only — lost on power cycle)…"));
    // The buffer is also kept here for post-write verification (see below) — in
    // practice the device sometimes acknowledges the write (correct offset/size
    // echo, no error) but doesn't actually save the data: reading it back
    // is the only way to find out, rather than trusting the "success"
    // reported by the write protocol itself.
    auto expectedBuffer =
        std::make_shared<std::vector<uint8_t>>(encoded.value().begin(), encoded.value().end());
    std::vector<uint8_t> buffer(*expectedBuffer);
    manager_->writeMacroBuffer(std::move(buffer), [this, expectedBuffer](core::Result<void> writeResult) {
        QMetaObject::invokeMethod(
            this,
            [this, expectedBuffer, writeResult]() {
                if (writeResult.hasError()) {
                    setLoading(false);
                    setStatusMessage(tr("Failed to write macro buffer: %1")
                                          .arg(QString::fromStdString(
                                              writeResult.error().toLogString())));
                    return;
                }
                // The device acknowledged the write — read it back and compare
                // byte-for-byte before telling the user it succeeded.
                setStatusMessage(tr("Write acknowledged — verifying by reading back…"));
                manager_->readMacroBuffer([this, expectedBuffer](core::Result<std::vector<uint8_t>> readResult) {
                    QMetaObject::invokeMethod(
                        this,
                        [this, expectedBuffer, readResult]() {
                            setLoading(false);
                            if (readResult.hasError()) {
                                setStatusMessage(
                                    tr("Wrote, but could not verify (read-back failed): %1")
                                        .arg(QString::fromStdString(
                                            readResult.error().toLogString())));
                                return;
                            }
                            if (readResult.value() != *expectedBuffer) {
                                setStatusMessage(tr(
                                    "Device acknowledged the write, but the macro buffer did not "
                                    "actually change when read back — writing macros does not "
                                    "reliably work on this device/firmware (see PROTOCOL.md)."));
                                return;
                            }
                            setStatusMessage(tr("Macro buffer written and verified on device"));
                        },
                        Qt::QueuedConnection);
                });
            },
            Qt::QueuedConnection);
    });
}

} // namespace zuoya::ui
