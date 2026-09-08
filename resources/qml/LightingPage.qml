import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// LightingPage (Phase 7, spec section 18/19).
//
// Brightness/Effect/Speed/Color — all 4 fields are round-trip confirmed on
// the real device (see PROTOCOL.md, "RGB Matrix"). Changes apply "live"
// (the device supports live preview), with debouncing on the
// LightingViewModel side. Effect is shown as a raw numeric index — NOT a
// made-up name (spec, section 48, item 13), until the semantics of
// specific indices are confirmed.
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var lightingViewModel

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        RowLayout {
            Text {
                text: qsTr("Lighting")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Text {
                text: root.lightingViewModel.statusMessage
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: controlsColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: controlsColumn
                width: Math.min(parent.width, 420)
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: theme.spacingLarge
                enabled: root.lightingViewModel.loaded && !root.lightingViewModel.loading

                LightingSlider {
                    Layout.fillWidth: true
                    theme: root.theme
                    label: qsTr("Brightness")
                    suffix: "%"
                    from: 0; to: 100
                    // FIXED: this field's real working range on the device
                    // is 0-4, NOT 0-255 (see PROTOCOL.md, "RGB Matrix" —
                    // update: a live test showed that writing values 5-255
                    // gets silently clamped by the device to 4). This used
                    // to assume 0-255, which meant the slider effectively
                    // only worked over the first ~2% of its travel.
                    value: Math.round(root.lightingViewModel.brightness * 100 / 4)
                    onMoved: (v) => root.lightingViewModel.setBrightness(Math.round(v * 4 / 100))
                }
                LightingSlider {
                    Layout.fillWidth: true
                    theme: root.theme
                    label: qsTr("Effect (raw index — names not confirmed)")
                    from: 0; to: 255
                    value: root.lightingViewModel.effect
                    onMoved: (v) => root.lightingViewModel.setEffect(v)
                }
                LightingSlider {
                    Layout.fillWidth: true
                    theme: root.theme
                    label: qsTr("Effect Speed")
                    suffix: "%"
                    from: 0; to: 100
                    value: Math.round(root.lightingViewModel.effectSpeed * 100 / 255)
                    onMoved: (v) => root.lightingViewModel.setEffectSpeed(Math.round(v * 255 / 100))
                }

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: qsTr("Color")
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeSmall
                        Layout.fillWidth: true
                    }
                    Rectangle {
                        width: 24; height: 24; radius: 12
                        color: root.lightingViewModel.previewColor
                        border.color: theme.border
                        border.width: 1
                    }
                }
                ColorWheel {
                    Layout.alignment: Qt.AlignHCenter
                    wheelSize: 180
                    hue: root.lightingViewModel.hue
                    saturation: root.lightingViewModel.saturation
                    onPicked: (h, s) => root.lightingViewModel.setColor(h, s)
                }

                Item { Layout.preferredHeight: theme.spacingLarge }
            }
        }
    }

    component LightingSlider: ColumnLayout {
        property var theme
        property string label
        property string suffix: ""
        property real from: 0
        property real to: 255
        property real value: 0
        signal moved(int value)

        spacing: 4

        RowLayout {
            Text {
                text: label
                color: theme ? theme.textPrimary : "white"
                font.pixelSize: theme ? theme.fontSizeBase : 12
                Layout.fillWidth: true
            }
            Text {
                text: Math.round(value) + suffix
                color: theme ? theme.textSecondary : "gray"
                font.pixelSize: theme ? theme.fontSizeBase : 12
            }
        }
        Slider {
            Layout.fillWidth: true
            from: parent.from
            to: parent.to
            value: parent.value
            onMoved: parent.moved(Math.round(value))
        }
    }
}
