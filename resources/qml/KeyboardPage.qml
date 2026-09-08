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

    // Underglow/LED effect names — NOT found in our own protocol
    // investigation of this GMK104 (see PROTOCOL.md), taken from the
    // third-party open-source project gmk87-node for the same vendor/
    // VID/PID (github.com/codedgar/gmk87-node,
    // electron/renderer/views/colors.js). The indices match the fields
    // already confirmed on OUR device (underglow.effect, led.mode,
    // led.color), but the "index N = this name" mapping itself is honestly
    // marked as unverified by us personally — see the hints below the
    // lists.
    readonly property var underglowEffectNames: [
        qsTr("Off"), qsTr("Horizontal Dimming Wave"), qsTr("Horizontal Pulse Wave"),
        qsTr("Waterfall"), qsTr("Full Cycling Colors"), qsTr("Breathing"),
        qsTr("Full One Color"), qsTr("Glow Pressed Key"), qsTr("Glow Spreading"),
        qsTr("Glow Row"), qsTr("Random Pattern"), qsTr("Rainbow Cycle"),
        qsTr("Rainbow Waterfall"), qsTr("Wave from Center"), qsTr("Circling JK"),
        qsTr("Raining"), qsTr("Wave Left-Right"), qsTr("Slow Saturation Cycle"),
        qsTr("Slow Rainbow from Center"),
    ]
    readonly property var ledModeNames: [
        qsTr("Blinking One Color"), qsTr("Pulse Rainbow"), qsTr("Blinking One Color Alt"),
        qsTr("Fixed Color"), qsTr("Fixed Color Alt"),
    ]
    readonly property var ledColorNames: [
        qsTr("Red"), qsTr("Orange"), qsTr("Yellow"), qsTr("Green"), qsTr("Teal"),
        qsTr("Blue"), qsTr("Purple"), qsTr("White"), qsTr("Off"),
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

            ColumnLayout {
                id: content
                width: parent.width
                spacing: theme.spacingLarge
                enabled: root.keyboardSettingsViewModel.loaded && !root.keyboardSettingsViewModel.loading

                // --- Win-lock ------------------------------------------------
                Rectangle {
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
                                delegate: Button {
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
                            text: qsTr("Effect/mode/color names below are from a community reference for the same controller family — not verified against this exact firmware build.")
                            color: theme.textDisabled
                            font.pixelSize: theme.fontSizeSmall - 1
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Text {
                            // A firmware quirk, not an app bug: underglow
                            // On/Off is controlled by a SEPARATE, hidden
                            // firmware toggle (the same physical RGB_TOG
                            // hotkey, see PROTOCOL.md, "RGB_TOG does
                            // actually toggle the lighting") — this bit is
                            // NOT read or written through the protocol we
                            // know, so changing the effect from here
                            // sometimes turns off the lighting on the
                            // device until the hotkey is pressed again —
                            // this cannot be worked around in software.
                            text: qsTr("Changing the effect/brightness/speed here may turn the underglow off on the device — this is a firmware quirk (a separate hidden on/off toggle, the same one behind the RGB_TOG hardware hotkey) that isn't controllable through the protocol we've found. If it turns off, press the underglow toggle key on the keyboard itself to turn it back on.")
                            color: theme.warning
                            font.pixelSize: theme.fontSizeSmall - 1
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        KeyboardEffectPicker {
                            theme: root.theme
                            label: qsTr("Effect")
                            names: root.underglowEffectNames
                            currentIndex: root.keyboardSettingsViewModel.underglowEffect
                            onSelected: (index) => root.keyboardSettingsViewModel.setUnderglowEffect(index)
                        }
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

                        Text {
                            text: qsTr("Color")
                            color: theme.textSecondary
                            font.pixelSize: theme.fontSizeSmall
                        }
                        SVColorPicker {
                            Layout.alignment: Qt.AlignHCenter
                            pickerWidth: 220
                            red: root.keyboardSettingsViewModel.underglowHueRed
                            green: root.keyboardSettingsViewModel.underglowHueGreen
                            blue: root.keyboardSettingsViewModel.underglowHueBlue
                            onPicked: (r, g, b) => root.keyboardSettingsViewModel.setUnderglowColor(r, g, b)
                        }
                    }
                }

                // --- Big LED ------------------------------------------------
                Rectangle {
                    Layout.fillWidth: true
                    radius: theme.radiusMedium
                    color: theme.surface
                    border.color: theme.border
                    Layout.preferredHeight: ledColumn.implicitHeight + theme.spacingMedium * 2

                    ColumnLayout {
                        id: ledColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: theme.spacingMedium
                        spacing: theme.spacingMedium

                        Text {
                            text: qsTr("Indicator LED")
                            color: theme.textPrimary
                            font.pixelSize: theme.fontSizeBase
                            font.bold: true
                        }

                        KeyboardEffectPicker {
                            theme: root.theme
                            label: qsTr("Mode")
                            names: root.ledModeNames
                            currentIndex: root.keyboardSettingsViewModel.ledMode
                            onSelected: (index) => root.keyboardSettingsViewModel.setLedMode(index)
                        }
                        KeyboardSlider {
                            theme: root.theme
                            label: qsTr("Saturation")
                            from: 0; to: 255
                            value: root.keyboardSettingsViewModel.ledSaturation
                            onMoved: (v) => root.keyboardSettingsViewModel.setLedSaturation(v)
                        }
                        KeyboardEffectPicker {
                            theme: root.theme
                            label: qsTr("Color")
                            names: root.ledColorNames
                            currentIndex: root.keyboardSettingsViewModel.ledColor
                            onSelected: (index) => root.keyboardSettingsViewModel.setLedColor(index)
                        }

                        RowLayout {
                            Text {
                                text: qsTr("Rainbow")
                                color: theme.textSecondary
                                font.pixelSize: theme.fontSizeSmall
                                Layout.fillWidth: true
                            }
                            Switch {
                                checked: root.keyboardSettingsViewModel.ledRainbow
                                onToggled: root.keyboardSettingsViewModel.setLedRainbow(checked)
                            }
                        }
                    }
                }
            }
        }

        Text {
            visible: !root.deviceViewModel.isReady
            text: qsTr("Connect the keyboard to view and change these settings.")
            color: theme.textDisabled
            font.pixelSize: theme.fontSizeSmall
        }
    }

    component KeyboardEffectPicker: ColumnLayout {
        property var theme
        property string label
        property var names: []
        property int currentIndex: 0
        signal selected(int index)

        spacing: 4

        Text {
            text: label
            color: theme ? theme.textPrimary : "white"
            font.pixelSize: theme ? theme.fontSizeBase : 12
        }
        ComboBox {
            id: effectCombo
            Layout.fillWidth: true
            model: parent.names
            currentIndex: Math.min(parent.currentIndex, parent.names.length - 1)
            onActivated: (index) => {
                parent.selected(index)
                // Clear focus IMMEDIATELY after selection — otherwise it
                // stayed on this ComboBox, and the next interaction with a
                // DIFFERENT control (slider, button) could accidentally
                // change the effect again (user complaint). The
                // background MouseArea on KeyboardPage.qml only clears
                // focus on a click OUTSIDE all controls — that's not
                // enough when the next click lands on another working
                // control.
                effectCombo.focus = false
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
