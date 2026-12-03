import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var layoutModel
    signal lightingRequested()

    readonly property real keyboardUnitsWide: layoutModel.keyRects.reduce(
        (width, key) => Math.max(width, key.x + key.width), 1)

    Flickable {
        id: viewport
        anchors.fill: parent
        contentWidth: width
        contentHeight: dashboard.implicitHeight + 2 * root.theme.spacingLarge
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: dashboard
            x: (viewport.width - width) / 2
            y: root.theme.spacingLarge
            width: Math.min(1150, viewport.width - 2 * root.theme.spacingLarge)
            spacing: root.theme.spacingLarge

            Label {
                text: qsTr("Dashboard")
                color: root.theme.textPrimary
                font.pixelSize: root.theme.fontSizeLarge
                font.weight: Font.DemiBold
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: devicePanel.implicitHeight + 2 * root.theme.spacingLarge
                radius: root.theme.radiusMedium
                color: root.theme.surface
                border.color: root.theme.border

                ColumnLayout {
                    id: devicePanel
                    anchors.fill: parent
                    anchors.margins: root.theme.spacingLarge
                    spacing: root.theme.spacingLarge

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: root.theme.spacingMedium

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                Layout.fillWidth: true
                                text: root.deviceViewModel.isReady ? root.deviceViewModel.deviceName : "ZUOYA GMK104"
                                font.pixelSize: 26
                                font.weight: Font.DemiBold
                                color: root.theme.textPrimary
                                elide: Text.ElideRight
                            }
                            Label {
                                text: qsTr("Keyboard layout")
                                color: root.theme.textSecondary
                                font.pixelSize: root.theme.fontSizeBase
                            }
                        }

                        ConfiguratorButton {
                            text: qsTranslate("Sidebar", "Lighting")
                            highlighted: true
                            enabled: root.deviceViewModel.isReady
                            onClicked: root.lightingRequested()
                        }
                    }

                    Rectangle {
                        id: keyboardPlate
                        Layout.fillWidth: true
                        Layout.preferredHeight: keyboardView.implicitHeight + 32
                        radius: root.theme.radiusMedium
                        color: root.theme.background
                        clip: true

                        VirtualKeyboard {
                            id: keyboardView
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: (totalUnitsX - root.keyboardUnitsWide)
                                                            * (unitSize + keyGap) / 2
                            theme: root.theme
                            layoutModel: root.layoutModel
                            enabled: root.deviceViewModel.isReady
                            unitSize: Math.min(34, (keyboardPlate.width - 32) / root.keyboardUnitsWide - keyGap)
                            keyGap: 3
                            compactLabels: true
                        }
                    }
                }
            }

            Rectangle {
                visible: root.deviceViewModel.isReady
                Layout.fillWidth: true
                Layout.preferredHeight: identity.implicitHeight + 2 * root.theme.spacingLarge
                radius: root.theme.radiusMedium
                color: root.theme.surface
                border.color: root.theme.border

                GridLayout {
                    id: identity
                    anchors.fill: parent
                    anchors.margins: root.theme.spacingLarge
                    columns: 3
                    columnSpacing: root.theme.spacingLarge
                    rowSpacing: root.theme.spacingLarge

                    DeviceDetail {
                        caption: qsTr("Device")
                        value: root.deviceViewModel.deviceName
                        note: root.deviceViewModel.manufacturer
                    }
                    DeviceDetail {
                        caption: qsTr("Connection")
                        value: qsTr("Ready")
                        valueColor: root.theme.success
                    }
                    DeviceDetail {
                        caption: qsTr("Layers")
                        value: root.deviceViewModel.layerCount > 0 ? String(root.deviceViewModel.layerCount) : "—"
                    }
                    DeviceDetail {
                        caption: qsTr("VID / PID")
                        value: root.deviceViewModel.vendorIdHex + " / " + root.deviceViewModel.productIdHex
                    }
                    DeviceDetail {
                        caption: qsTr("Protocol response")
                        value: root.deviceViewModel.protocolVersionHex
                        note: qsTr("raw value, exact meaning not confirmed — see PROTOCOL.md")
                    }
                    DeviceDetail {
                        caption: qsTr("Capabilities")
                        value: [
                            root.deviceViewModel.rgbLightingSupported ? qsTr("RGB") : "",
                            root.deviceViewModel.screenSupported ? qsTr("Screen") : "",
                            root.deviceViewModel.macrosSupported ? qsTr("Macros") : "",
                        ].filter(s => s.length > 0).join(" · ") || "—"
                    }
                }
            }
        }
    }

    component DeviceDetail: ColumnLayout {
        id: detail
        required property string caption
        required property string value
        property string note: ""
        property color valueColor: root.theme.textPrimary

        Layout.fillWidth: true
        Layout.preferredWidth: 0
        Layout.alignment: Qt.AlignTop
        spacing: 4

        Label {
            text: detail.caption
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        Label {
            text: detail.value
            color: detail.valueColor
            font.pixelSize: root.theme.fontSizeMedium
            font.weight: Font.DemiBold
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        Label {
            visible: detail.note.length > 0
            text: detail.note
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
    }
}
