import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// RgbHotkeysPage — per user request ("how does the background lighting on
// the keyboard get turned on").
//
// Separate from per-key RGB Matrix (LightingPage) and underglow settings
// (KeyboardPage): those two sections control the CURRENT lighting state
// via HID commands. This page is about something DIFFERENT: the
// keyboard's own firmware can turn on/switch/cycle lighting LOCALLY, with
// no software involved, if a key is assigned one of the special quantum
// codes (RGB_TOG/RGB_MOD/...). This keyboard already has such keys "out
// of the box" (see the user's zuoya_gmk104.layout.json). Existing RGB
// and macro assignments are read from the selected layer. Assignments
// without a confirmed physical key are displayed by matrix slot.
//
// Code values — see core::protocol::rgbControlKeycodeCatalog() and
// PROTOCOL.md: some (RGB_TOG/RGB_MOD/RGB_SPI/RGB_SPD) are confirmed both
// by a real layout dump from THIS device and by the QMK source; the rest
// (Hue/Saturation/Brightness +/-) are confirmed only by the QMK source
// (the same table that gave 4 of 4 exact matches above).
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var layoutModel
    required property var keymapViewModel

    onVisibleChanged: {
        if (visible && deviceViewModel.isReady && !keymapViewModel.loading) {
            keymapViewModel.reload()
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        // --- Left side: layers + keyboard diagram ------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: theme.spacingMedium

            RowLayout {
                spacing: theme.spacingSmall
                Text {
                    text: qsTr("RGB Hotkeys")
                    color: theme.textPrimary
                    font.pixelSize: theme.fontSizeLarge
                    font.bold: true
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: root.keymapViewModel.loading
                    text: qsTr("Working…")
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeSmall
                }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                text: qsTr("These are hardware hotkeys — the keyboard's own firmware handles them directly when the key is pressed, with no software involved at all. Pick a layer and a key on the left, then click one of the underglow functions on the right to assign it to that key.")
            }

            RowLayout {
                spacing: theme.spacingSmall
                Text {
                    text: qsTr("Layer:")
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeBase
                }
                Repeater {
                    model: root.keymapViewModel.layerCount
                    delegate: ConfiguratorButton {
                        required property int index
                        text: qsTr("Layer %1").arg(index)
                        highlighted: root.keymapViewModel.currentLayer === index
                        enabled: root.deviceViewModel.isReady && !root.keymapViewModel.loading
                        onClicked: root.keymapViewModel.setCurrentLayer(index)
                    }
                }
            }

            Text {
                text: root.keymapViewModel.statusMessage
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Rectangle {
                id: keyboardCard
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: theme.radiusMedium
                color: theme.surface
                border.color: theme.border
                clip: true

                Flickable {
                    id: keyboardFlick
                    anchors.fill: parent
                    anchors.margins: theme.spacingLarge
                    contentWidth: Math.max(width, contentHolder.width)
                    contentHeight: Math.max(height, contentHolder.height)
                    clip: true
                    interactive: keyboardView.implicitWidth > width || keyboardView.implicitHeight > height
                    ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    // See KeyMappingPage.qml — the same centering container,
                    // so the keyboard doesn't stick to the card's corner,
                    // leaving empty space.
                    Item {
                        id: contentHolder
                        width: Math.max(keyboardFlick.width, keyboardView.implicitWidth)
                        height: Math.max(keyboardFlick.height, keyboardView.implicitHeight)

                        VirtualKeyboard {
                            id: keyboardView
                            anchors.centerIn: parent
                            theme: root.theme
                            layoutModel: root.layoutModel
                            showBindings: true
                            unitSize: Math.max(16, Math.min(56, Math.min(
                                (keyboardFlick.width - (totalUnitsX - 1) * keyGap) / totalUnitsX,
                                (keyboardFlick.height - (totalUnitsY - 1) * keyGap) / totalUnitsY)))
                        }
                    }
                }
            }
        }

        // --- Right panel: selected key + RGB function palette -----------
        ColumnLayout {
            Layout.minimumWidth: 180
            Layout.preferredWidth: 300
            Layout.fillHeight: true
            spacing: theme.spacingMedium

            Rectangle {
                Layout.fillWidth: true
                // Height fits the content — see the same fix in KeyMappingPage.qml.
                Layout.preferredHeight: selectedKeyColumn.implicitHeight + theme.spacingMedium * 2
                radius: theme.radiusMedium
                color: theme.surface
                border.color: theme.border

                ColumnLayout {
                    id: selectedKeyColumn
                    anchors.fill: parent
                    anchors.margins: theme.spacingMedium
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: root.keymapViewModel.selectedKeyCount > 0
                            ? root.keymapViewModel.selectedKeyLabel
                            : qsTr("No key selected")
                        color: theme.textPrimary
                        font.pixelSize: theme.fontSizeMedium
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        visible: root.keymapViewModel.selectedKeyCount === 1
                        text: qsTr("Current: %1").arg(root.keymapViewModel.selectedKeyBinding)
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeSmall
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: root.keymapViewModel.selectedKeyCount > 0 &&
                                 !root.keymapViewModel.selectedKeyAssignable
                        text: qsTr("This key's protocol offset is not confirmed yet — cannot reassign")
                        color: theme.warning
                        font.pixelSize: theme.fontSizeSmall
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Assigned hotkeys and macros")
                color: theme.textPrimary
                font.weight: Font.DemiBold
            }

            Label {
                visible: root.keymapViewModel.layerLoaded && !root.keymapViewModel.loading
                         && assignments.count === 0
                text: qsTr("No RGB hotkeys or macros assigned on this layer.")
                color: theme.textSecondary
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                id: assignments
                visible: !root.keymapViewModel.loading && count > 0
                Layout.fillWidth: true
                readonly property int rowHeight: 36
                readonly property int visibleRows: root.keymapViewModel.selectedKeyAssignable ? 2 : 4
                Layout.preferredHeight: Math.min(count, visibleRows) * rowHeight
                clip: true
                model: root.keymapViewModel.assignedBindings
                ScrollBar.vertical: ScrollBar {}

                delegate: Label {
                    required property var modelData
                    width: ListView.view.width - 12
                    height: assignments.rowHeight
                    text: modelData.keyLabel + " — " + modelData.bindingLabel
                    color: theme.textPrimary
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }

            Text {
                text: qsTr("Click a function to assign it")
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                visible: root.keymapViewModel.selectedKeyAssignable
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.keymapViewModel.selectedKeyAssignable
                enabled: root.deviceViewModel.isReady && root.keymapViewModel.layerLoaded
                         && !root.keymapViewModel.loading
                clip: true
                spacing: theme.spacingSmall
                model: root.keymapViewModel.rgbControlKeycodeCatalog()

                delegate: ItemDelegate {
                    id: codeDelegate
                    required property var modelData
                    width: ListView.view.width
                    height: 32

                    background: Rectangle {
                        radius: theme.radiusSmall
                        color: codeDelegate.hovered ? theme.surfaceAlt : "transparent"
                    }
                    contentItem: RowLayout {
                        Text {
                            text: codeDelegate.modelData.label
                            color: theme.textPrimary
                            font.pixelSize: theme.fontSizeBase
                            Layout.fillWidth: true
                        }
                        Text {
                            text: codeDelegate.modelData.name
                            color: theme.textDisabled
                            font.pixelSize: theme.fontSizeSmall - 1
                        }
                    }
                    onClicked: root.keymapViewModel.assignKeycodeToSelection(codeDelegate.modelData.code)
                }

                footer: ItemDelegate {
                    width: ListView.view.width
                    height: 32
                    contentItem: Text {
                        text: qsTr("Clear (no function)")
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeBase
                        font.italic: true
                    }
                    onClicked: root.keymapViewModel.assignKeycodeToSelection(0x00)
                }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: theme.warning
                font.pixelSize: theme.fontSizeSmall - 1
                text: qsTr("Hue/Saturation/Brightness +/- functions are matched against QMK's own source for this keycode range, but only On/Off, Mode, and Speed +/- were independently cross-checked against a real captured keymap from this exact keyboard — see PROTOCOL.md.")
            }
        }
    }
}
