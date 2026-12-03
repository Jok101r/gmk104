import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// KeyboardPage (Phase 13 — fills in the "Keyboard" section, empty since
// Phase 5, spec section 13).
//
// Win-lock, underglow lighting (a zone separate from per-key RGB Matrix —
// see LightingPage) and the "big" indicator LED — all fields are confirmed
// through the device's second HID channel (see PROTOCOL.md, "Screen/
// lighting/time: the GMK87 protocol is CONFIRMED on this GMK104").
// Controlled via KeyboardSettingsViewModel (read-modify-write of the same
// 48-byte config that ScreenViewModel uses for time/images).
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var keyboardSettingsViewModel
    required property var keyRects

    readonly property bool canChangeSettings: deviceViewModel.isReady
                                              && keyboardSettingsViewModel.loaded
                                              && !keyboardSettingsViewModel.loading

    // Positions follow the wired GMK104 VIA definition. These indices
    // are sent unchanged by the preview gallery.
    readonly property var underglowEffectNames: [
        qsTr("Off"), qsTr("Wave"), qsTr("Color Cloud"),
        qsTr("Vortex"), qsTr("Full Cycling Colors"), qsTr("Breathing"),
        qsTr("Full One Color"), qsTr("Glow Pressed Key"), qsTr("Glow Spreading"),
        qsTr("Laser"), qsTr("Starlight"), qsTr("Flowers Open"),
        qsTr("Rainbow Wave"), qsTr("Wave Bar"), qsTr("Meteor"),
        qsTr("Raining"), qsTr("Scanner"), qsTr("Trigger Color"),
        qsTr("Center Spread"),
    ]

    // A background for clearing focus: clicking any empty spot on the
    // form removes active focus (and, accordingly, the selection outline)
    // from the effect ComboBoxes — per user request. Placed BELOW the
    // main layout, so clicks on the controls themselves (ComboBox, Slider,
    // etc.) are unaffected — they get the event, not this MouseArea.
    MouseArea {
        anchors.fill: parent
        onClicked: root.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        RowLayout {
            Text {
                text: qsTr("Keyboard Lighting")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Text {
                text: root.keyboardSettingsViewModel.statusMessage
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
            contentHeight: content.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: content
                width: parent.width
                spacing: theme.spacingLarge

                // --- Win-lock ------------------------------------------------
                Rectangle {
                    enabled: root.canChangeSettings
                    Layout.fillWidth: true
                    radius: theme.radiusMedium
                    color: theme.surface
                    border.color: theme.border
                    Layout.preferredHeight: winlockRow.implicitHeight + theme.spacingMedium * 2

                    RowLayout {
                        id: winlockRow
                        anchors.fill: parent
                        anchors.margins: theme.spacingMedium

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: qsTr("Windows Key Lock")
                                color: theme.textPrimary
                                font.pixelSize: theme.fontSizeBase
                            }
                            Text {
                                text: qsTr("Disables the Windows/Meta key while enabled")
                                color: theme.textSecondary
                                font.pixelSize: theme.fontSizeSmall
                            }
                        }
                        Switch {
                            checked: root.keyboardSettingsViewModel.winlock
                            onToggled: root.keyboardSettingsViewModel.setWinlock(checked)
                        }
                    }
                }

                // --- Presets -------------------------------------------
                Rectangle {
                    enabled: root.canChangeSettings
                    Layout.fillWidth: true
                    radius: theme.radiusMedium
                    color: theme.surface
                    border.color: theme.border
                    Layout.preferredHeight: presetsColumn.implicitHeight + theme.spacingMedium * 2

                    ColumnLayout {
                        id: presetsColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: theme.spacingMedium
                        spacing: theme.spacingSmall

                        Text {
                            text: qsTr("Lighting Presets")
                            color: theme.textPrimary
                            font.pixelSize: theme.fontSizeBase
                            font.bold: true
                        }
                        Text {
                            text: qsTr("Applies underglow + indicator LED together (adapted from a community reference — not vendor-official names)")
                            color: theme.textSecondary
                            font.pixelSize: theme.fontSizeSmall - 1
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: theme.spacingSmall
                            Repeater {
                                model: root.keyboardSettingsViewModel.presetNames()
                                delegate: ConfiguratorButton {
                                    required property string modelData
                                    text: modelData
                                    onClicked: root.keyboardSettingsViewModel.applyPreset(modelData)
                                }
                            }
                        }
                    }
                }

                // --- Underglow -------------------------------------------
                Rectangle {
                    Layout.fillWidth: true
                    radius: theme.radiusMedium
                    color: theme.surface
                    border.color: theme.border
                    Layout.preferredHeight: underglowColumn.implicitHeight + theme.spacingMedium * 2

                    ColumnLayout {
                        id: underglowColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: theme.spacingMedium
                        spacing: theme.spacingMedium

                        RowLayout {
                            Text {
                                text: qsTr("Underglow")
                                color: theme.textPrimary
                                font.pixelSize: theme.fontSizeBase
                                font.bold: true
                            }
                            Item { Layout.fillWidth: true }
                            Rectangle {
                                width: 28; height: 28; radius: 14
                                color: root.keyboardSettingsViewModel.underglowPreviewColor
                                border.color: theme.border
                                border.width: 1
                            }
                        }
                        Text {
                            text: qsTr("Effect names follow the GMK104 wired VIA definition.")
                            color: theme.textDisabled
                            font.pixelSize: theme.fontSizeSmall - 1
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        LightingEffectGallery {
                            Layout.fillWidth: true
                            theme: root.theme
                            keyRects: root.keyRects
                            effectNames: root.underglowEffectNames
                            currentEffect: root.keyboardSettingsViewModel.underglowEffect
                            available: root.canChangeSettings
                            onEffectApplied: (effect) => root.keyboardSettingsViewModel.setUnderglowEffect(effect)
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: root.theme.spacingMedium
                            enabled: root.canChangeSettings
                            KeyboardSlider {
                                theme: root.theme
                                label: qsTr("Brightness")
                                suffix: "%"
                                from: 0; to: 100
                                // The real values of this field that we've
                                // seen (our own device reads and the
                                // gmk87-node presets) are always 0-9, hence the
                                // percentage scale. This is NOT confirmed by a
                                // dedicated test of "what happens if you write
                                // >9" — values outside this range simply have
                                // never been observed.
                                value: Math.round(root.keyboardSettingsViewModel.underglowBrightness * 100 / 9)
                                onMoved: (v) => root.keyboardSettingsViewModel.setUnderglowBrightness(Math.round(v * 9 / 100))
                            }
                            KeyboardSlider {
                                theme: root.theme
                                label: qsTr("Speed")
                                suffix: "%"
                                from: 0; to: 100
                                value: Math.round(root.keyboardSettingsViewModel.underglowSpeed * 100 / 9)
                                onMoved: (v) => root.keyboardSettingsViewModel.setUnderglowSpeed(Math.round(v * 9 / 100))
                            }
                            RowLayout {
                                Text {
                                    text: qsTr("Orientation (reversed)")
                                    color: theme.textSecondary
                                    font.pixelSize: theme.fontSizeSmall
                                    Layout.fillWidth: true
                                }
                                Switch {
                                    checked: root.keyboardSettingsViewModel.underglowOrientation === 1
                                    onToggled: root.keyboardSettingsViewModel.setUnderglowOrientation(checked ? 1 : 0)
                                }
                            }

                            RowLayout {
                                Text {
                                    text: qsTr("Rainbow")
                                    color: theme.textSecondary
                                    font.pixelSize: theme.fontSizeSmall
                                    Layout.fillWidth: true
                                }
                                Switch {
                                    checked: root.keyboardSettingsViewModel.underglowRainbow
                                    onToggled: root.keyboardSettingsViewModel.setUnderglowRainbow(checked)
                                }
                            }

                            SVColorPicker {
                                Layout.fillWidth: true
                                theme: root.theme
                                red: root.keyboardSettingsViewModel.underglowHueRed
                                green: root.keyboardSettingsViewModel.underglowHueGreen
                                blue: root.keyboardSettingsViewModel.underglowHueBlue
                                onPicked: (r, g, b) => root.keyboardSettingsViewModel.setUnderglowColor(r, g, b)
                            }
                        }
                    }
                }
            }
        }
    }

    component KeyboardSlider: ColumnLayout {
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
