import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// ScreenPage (Phase 9 — local pipeline; Phase 13 — actual upload to the
// device and time synchronization, see ScreenViewModel/PROTOCOL.md).
//
// Load (Load Image/GIF) → Fit/Fill/Stretch/Crop → upload to the device's
// real screen (READY/FRAME_DATA/COMMIT, slot 0, 240×135) and a separate
// synchronization of the device's time with the host's system time.
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var screenViewModel

    FileDialog {
        id: fileDialog
        title: qsTr("Select image or GIF")
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.bmp *.gif)")]
        onAccepted: root.screenViewModel.loadImage(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        RowLayout {
            Text {
                text: qsTr("Screen")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Text {
                text: root.screenViewModel.statusMessage
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        Rectangle {
            Layout.fillWidth: true
            radius: theme.radiusMedium
            color: theme.surfaceAlt
            border.color: theme.border
            Layout.preferredHeight: infoText.implicitHeight + theme.spacingMedium * 2

            Text {
                id: infoText
                anchors.fill: parent
                anchors.margins: theme.spacingMedium
                wrapMode: Text.WordWrap
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                text: qsTr("Real device resolution is 240×135 — the image is automatically fitted to this size (using the scale mode below) before upload, regardless of the preview size you choose here. Uploading to one slot clears the other slot's image (the protocol has no way to read back and preserve existing pixel data). The rotary knob's own protocol is still unconfirmed.")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: theme.spacingLarge

            // --- Left: image handling (loading/settings/preview/upload) ---
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: theme.spacingMedium

                Button {
                    text: qsTr("Load Image / GIF…")
                    onClicked: fileDialog.open()
                }

                RowLayout {
                    Text { text: qsTr("Scale mode:"); color: theme.textSecondary; font.pixelSize: theme.fontSizeSmall }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["Fit", "Fill", "Stretch", "Crop"]
                        currentIndex: model.indexOf(root.screenViewModel.scaleMode)
                        onActivated: root.screenViewModel.scaleMode = currentText
                    }
                }

                RowLayout {
                    Text { text: qsTr("Preview size:"); color: theme.textSecondary; font.pixelSize: theme.fontSizeSmall }
                    SpinBox {
                        from: 32; to: 480
                        value: root.screenViewModel.targetWidth
                        onValueModified: root.screenViewModel.targetWidth = value
                    }
                    Text { text: "×"; color: theme.textSecondary }
                    SpinBox {
                        from: 32; to: 480
                        value: root.screenViewModel.targetHeight
                        onValueModified: root.screenViewModel.targetHeight = value
                    }
                }

                Text {
                    visible: root.screenViewModel.hasImage
                    text: root.screenViewModel.pipelineInfo
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Text {
                    visible: root.screenViewModel.isAnimated
                    text: root.screenViewModel.gifInfo
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                // --- Preview -------------------------------------------------
                Rectangle {
                    id: previewCard
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 120
                    radius: theme.radiusMedium
                    color: theme.surface
                    border.color: theme.border
                    // clip: true — the preview used to be able to visually
                    // "escape" past this card's bounds on a narrow window.
                    clip: true

                    Image {
                        anchors.centerIn: parent
                        // This used to be capped by targetWidth/Height
                        // (the spin boxes for the device's real resolution,
                        // 240×135 by default) — which meant the preview
                        // never grew past ~240px even if the card was much
                        // larger. Now the preview takes up all the space
                        // available in the card, and PreserveAspectFit
                        // fits the image without distortion on its own.
                        width: previewCard.width - theme.spacingMedium * 2
                        height: previewCard.height - theme.spacingMedium * 2
                        source: root.screenViewModel.previewSource
                        visible: root.screenViewModel.hasImage
                        fillMode: Image.PreserveAspectFit

                        Rectangle {
                            anchors.fill: parent
                            color: "transparent"
                            border.color: theme.border
                            border.width: 1
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: !root.screenViewModel.hasImage
                        text: qsTr("No image loaded")
                        color: theme.textDisabled
                        font.pixelSize: theme.fontSizeBase
                    }
                }

                Button {
                    Layout.fillWidth: true
                    text: root.screenViewModel.uploading
                          ? qsTr("Uploading…")
                          : qsTr("Upload to Device (slot 0)")
                    enabled: root.deviceViewModel.isReady && root.screenViewModel.hasImage
                             && !root.screenViewModel.uploading
                    onClicked: root.screenViewModel.uploadToDevice(0)
                }

                Button {
                    Layout.fillWidth: true
                    text: root.screenViewModel.uploading
                          ? qsTr("Uploading…")
                          : qsTr("Upload to Device (slot 1)")
                    enabled: root.deviceViewModel.isReady && root.screenViewModel.hasImage
                             && !root.screenViewModel.uploading
                    onClicked: root.screenViewModel.uploadToDevice(1)
                }
            }

            // --- Right: time handling only -----------------------
            ColumnLayout {
                Layout.preferredWidth: 320
                Layout.alignment: Qt.AlignTop
                spacing: theme.spacingMedium

                Rectangle {
                    Layout.fillWidth: true
                    radius: theme.radiusMedium
                    color: theme.surfaceAlt
                    border.color: theme.border
                    Layout.preferredHeight: timeColumn.implicitHeight + theme.spacingMedium * 2

                    ColumnLayout {
                        id: timeColumn
                        anchors.fill: parent
                        anchors.margins: theme.spacingMedium
                        spacing: theme.spacingSmall

                        RowLayout {
                            Text {
                                text: qsTr("Device time:")
                                color: theme.textSecondary
                                font.pixelSize: theme.fontSizeSmall
                            }
                            Text {
                                text: root.deviceViewModel.isReady
                                      ? (root.screenViewModel.deviceTime.length > 0 ? root.screenViewModel.deviceTime : "…")
                                      : "—"
                                color: theme.textPrimary
                                font.pixelSize: theme.fontSizeSmall
                                font.bold: true
                                Layout.fillWidth: true
                            }
                        }

                        RowLayout {
                            Text {
                                text: qsTr("Computer time:")
                                color: theme.textSecondary
                                font.pixelSize: theme.fontSizeSmall
                            }
                            Text {
                                id: computerTimeText
                                text: Qt.formatDateTime(new Date(), "hh:mm:ss, dd.MM.yyyy")
                                color: theme.textPrimary
                                font.pixelSize: theme.fontSizeSmall
                                font.bold: true
                                Layout.fillWidth: true

                                Timer {
                                    interval: 1000
                                    running: true
                                    repeat: true
                                    triggeredOnStart: true
                                    onTriggered: computerTimeText.text =
                                        Qt.formatDateTime(new Date(), "hh:mm:ss, dd.MM.yyyy")
                                }
                            }
                        }

                        Button {
                            Layout.fillWidth: true
                            text: qsTr("Sync Device Time")
                            enabled: root.deviceViewModel.isReady && !root.screenViewModel.uploading
                            onClicked: root.screenViewModel.syncDeviceTime()
                        }
                    }
                }
            }
        }
    }
}
