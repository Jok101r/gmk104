import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// MacrosPage (Phase 8, spec section 17; device writing added later).
//
// A full-fledged local editor + recording of real keystrokes + reading/
// writing the device's entire macro buffer (all 16 slots — a shared
// 512-byte buffer, see MacrosViewModel and core/Protocol/MacroCodec.h).
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var macrosViewModel

    // An invisible element that catches real key presses while recording.
    Item {
        id: recorder
        anchors.fill: parent
        focus: root.macrosViewModel.recording
        Keys.onPressed: (event) => {
            root.macrosViewModel.handleKeyPressed(event.key)
            event.accepted = true
        }
        Keys.onReleased: (event) => {
            root.macrosViewModel.handleKeyReleased(event.key)
            event.accepted = true
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        // --- Slots ------------------------------------------------------
        ColumnLayout {
            Layout.preferredWidth: 140
            Layout.fillHeight: true
            spacing: theme.spacingSmall

            Text {
                text: qsTr("Macros")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }
            Text {
                text: qsTr("16 slots (confirmed by device)")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.macrosViewModel.slotCount
                delegate: ItemDelegate {
                    required property int index
                    width: ListView.view.width
                    height: 32
                    highlighted: root.macrosViewModel.currentSlot === index
                    text: qsTr("Macro %1").arg(index + 1)
                    onClicked: root.macrosViewModel.currentSlot = index
                }
            }
        }

        // --- Event editor --------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            spacing: theme.spacingMedium

            Flow {
                Layout.fillWidth: true
                spacing: theme.spacingSmall

                TextField {
                    width: Math.min(200, parent.width)
                    text: root.macrosViewModel.currentSlotName
                    onEditingFinished: root.macrosViewModel.currentSlotName = text
                }

                // Width is fixed to the larger of the two texts (via
                // TextMetrics — survives any translation), otherwise
                // switching "Start Recording" -> "Stop Recording" changed
                // the button's width and shifted the whole row (user
                // complaint).
                TextMetrics {
                    id: startRecordingMetrics
                    font.pixelSize: theme.fontSizeBase
                    text: qsTr("Start Recording")
                }
                TextMetrics {
                    id: stopRecordingMetrics
                    font.pixelSize: theme.fontSizeBase
                    text: qsTr("Stop Recording")
                }
                ConfiguratorButton {
                    id: recordButton
                    text: root.macrosViewModel.recording ? qsTr("Stop Recording") : qsTr("Start Recording")
                    highlighted: root.macrosViewModel.recording
                    enabled: !root.macrosViewModel.loading
                    // Red rather than blue — a visually clear "recording in
                    // progress" indicator (per user request, like a record
                    // button).
                    palette.highlight: root.macrosViewModel.recording ? theme.danger : theme.accent
                    width: Math.max(startRecordingMetrics.width, stopRecordingMetrics.width) +
                        leftPadding + rightPadding + (root.macrosViewModel.recording ? recordDot.width + spacing : 0)
                    spacing: 6

                    contentItem: RowLayout {
                        spacing: recordButton.spacing
                        Rectangle {
                            id: recordDot
                            visible: root.macrosViewModel.recording
                            Layout.alignment: Qt.AlignVCenter
                            width: 8
                            height: 8
                            radius: 4
                            color: "#ffffff"
                            SequentialAnimation on opacity {
                                running: root.macrosViewModel.recording
                                loops: Animation.Infinite
                                NumberAnimation { from: 1.0; to: 0.25; duration: 500 }
                                NumberAnimation { from: 0.25; to: 1.0; duration: 500 }
                            }
                        }
                        Text {
                            text: recordButton.text
                            color: recordButton.highlighted
                                ? recordButton.palette.highlightedText
                                : recordButton.palette.buttonText
                            font.pixelSize: theme.fontSizeBase
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }

                    onClicked: root.macrosViewModel.recording
                        ? root.macrosViewModel.stopRecording()
                        : root.macrosViewModel.startRecording()
                }
                ConfiguratorButton {
                    text: qsTr("Add Delay")
                    enabled: !root.macrosViewModel.loading
                    onClicked: {
                        root.macrosViewModel.addDelay(100)
                        eventList.positionViewAtEnd()
                    }
                }
                ConfiguratorButton {
                    text: qsTr("Clear")
                    enabled: !root.macrosViewModel.loading
                    onClicked: root.macrosViewModel.clearEvents()
                }
            }

            RowLayout {
                TextField {
                    id: textToAdd
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    placeholderText: qsTr("Text to type (printable ASCII only)…")
                    enabled: !root.macrosViewModel.loading
                    onAccepted: {
                        root.macrosViewModel.addText(text)
                        text = ""
                    }
                }
                ConfiguratorButton {
                    text: qsTr("Add Text")
                    enabled: !root.macrosViewModel.loading && textToAdd.text.length > 0
                    onClicked: {
                        root.macrosViewModel.addText(textToAdd.text)
                        textToAdd.text = ""
                    }
                }
            }

            Text {
                // wrapMode/Layout.fillWidth — without them, long status
                // messages (after a write with a read-back verification)
                // rendered as a single line and pushed the whole window
                // wider ("everything's shifting around" — user complaint).
                text: root.macrosViewModel.statusMessage
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: theme.radiusMedium
                color: theme.surface
                border.color: theme.border

                ListView {
                    id: eventList
                    anchors.fill: parent
                    anchors.margins: theme.spacingSmall
                    clip: true
                    model: root.macrosViewModel
                    ScrollBar.vertical: ScrollBar {}

                    // Mouse drag-and-drop to reorder events (per user
                    // request). The "handle" (⠿) is a separate grab area,
                    // not the whole row, so it doesn't interfere with
                    // clicking the delete button. Only the visible content
                    // is dragged (visualContent) — the delegate itself
                    // stays in place, as ListView requires, so the
                    // position is reset to 0 after release.
                    delegate: Item {
                        id: eventDelegate
                        required property int index
                        required property string description
                        required property string eventType
                        required property int delayMs
                        readonly property bool isDelay: eventType === "Delay"
                        width: ListView.view.width
                        height: isDelay ? 40 : 30

                        Rectangle {
                            id: visualContent
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: parent.height
                            radius: theme.radiusSmall
                            color: dragArea.drag.active ? theme.surfaceAlt : "transparent"

                            Drag.active: dragArea.drag.active
                            Drag.source: eventDelegate
                            Drag.hotSpot.x: width / 2
                            Drag.hotSpot.y: height / 2

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: theme.spacingSmall
                                anchors.rightMargin: theme.spacingSmall

                                Text {
                                    text: "⠿"
                                    color: theme.textDisabled
                                    font.pixelSize: theme.fontSizeBase

                                    ToolTip.text: qsTr("Drag to reorder")
                                    ToolTip.visible: dragArea.containsMouse && !dragArea.drag.active

                                    MouseArea {
                                        id: dragArea
                                        anchors.fill: parent
                                        anchors.margins: -6
                                        hoverEnabled: true
                                        drag.target: visualContent
                                        drag.axis: Drag.YAxis
                                        cursorShape: Qt.SizeVerCursor
                                        onReleased: {
                                            visualContent.Drag.drop()
                                            visualContent.y = 0
                                        }
                                    }
                                }
                                Text {
                                    text: eventDelegate.index + 1 + ". " +
                                          (eventDelegate.isDelay ? qsTr("Delay (ms)") : eventDelegate.description)
                                    color: theme.textPrimary
                                    font.pixelSize: theme.fontSizeBase
                                    Layout.fillWidth: true
                                }
                                SpinBox {
                                    visible: eventDelegate.isDelay
                                    enabled: !root.macrosViewModel.loading
                                    Layout.preferredWidth: 136
                                    from: 0
                                    to: 2147483647
                                    editable: true
                                    value: eventDelegate.delayMs
                                    Accessible.name: qsTr("Delay (ms)")
                                    onValueModified: root.macrosViewModel.setEventDelay(eventDelegate.index, value)
                                }
                                ToolButton {
                                    text: "✕"
                                    onClicked: root.macrosViewModel.removeEvent(eventDelegate.index)
                                }
                            }
                        }

                        DropArea {
                            anchors.fill: parent
                            onEntered: (drag) => {
                                if (drag.source && drag.source.index !== eventDelegate.index) {
                                    root.macrosViewModel.moveEvent(drag.source.index, eventDelegate.index)
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                // Height fits the content — a fixed 84 used to clip the
                // "Writes only to RAM..." warning on longer translations
                // (German, French, etc.).
                Layout.preferredHeight: deviceSyncColumn.implicitHeight + theme.spacingSmall * 2
                radius: theme.radiusMedium
                color: theme.surfaceAlt
                border.color: theme.border

                ColumnLayout {
                    id: deviceSyncColumn
                    anchors.fill: parent
                    anchors.margins: theme.spacingSmall
                    spacing: theme.spacingSmall

                    Text {
                        // As a separate, wrapping line — in some languages
                        // (e.g. Russian) this text together with both
                        // buttons didn't fit on one line and got
                        // clipped/spilled outside the card.
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: qsTr("Device (all 16 slots share one buffer)")
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeSmall
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        ConfiguratorButton {
                            text: qsTr("Load from Device")
                            enabled: root.deviceViewModel.isReady && !root.macrosViewModel.loading
                            onClicked: root.macrosViewModel.readAllFromDevice()
                        }
                        ConfiguratorButton {
                            id: writeButton
                            text: qsTr("Write to Device")
                            highlighted: true
                            enabled: root.deviceViewModel.isReady && !root.macrosViewModel.loading
                            onClicked: {
                                // Commit any delay still being typed before encoding the macro buffer.
                                writeButton.forceActiveFocus()
                                root.macrosViewModel.writeAllToDevice()
                            }
                        }
                        BusyIndicator {
                            running: root.macrosViewModel.loading
                            visible: root.macrosViewModel.loading
                            implicitWidth: 24
                            implicitHeight: 24
                        }
                    }
                    Text {
                        // This used to have a "writing is unreliable"
                        // warning — the missing protocol step has since
                        // been found and fixed (see PROTOCOL.md, "MISSING
                        // STEP FOUND AND CONFIRMED"): DeviceManager::
                        // writeMacroBuffer() now performs the required
                        // sequence itself (reset + transaction markers).
                        // Verify-after-write is kept as a safety mechanism
                        // for the future, not because writing is still
                        // broken.
                        text: qsTr("\"Load\" replaces ALL local slots with what's currently on the device; \"Write\" replaces the device's entire macro buffer with these 16 slots. The app verifies by reading back after writing and will report an error if anything didn't stick. RAM only (id_custom_save is not called) — lost when the keyboard loses power.")
                        color: theme.warning
                        font.pixelSize: theme.fontSizeSmall - 1
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
