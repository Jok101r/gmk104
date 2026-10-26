import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// SVColorPicker — a classic Saturation×Value square + Hue strip, instead
// of three Red/Green/Blue sliders (per user request, Phase 13). Used on
// KeyboardPage for underglow lighting: the protocol stores raw R,G,B bytes
// (not HSV) — HSV is used only as an INTERACTION model (the familiar
// "like on any website" picker), conversion to RGB happens right here,
// and the output is always concrete R,G,B bytes.
//
// `red`/`green`/`blue` — input (0-255, usually bound to the ViewModel).
// picked(r, g, b) — emitted on click/drag.
// ---------------------------------------------------------------------------
Item {
    id: root

    // Compact numeric field for one RGB channel. Replaces SpinBox: in the
    // native macOS style a narrow SpinBox is all +/- indicators and the
    // digits are invisible, so typing a value was impossible (user report).
    component ChannelField: TextField {
        property int value: 0
        signal valueEdited(int v)
        Layout.fillWidth: true
        horizontalAlignment: TextInput.AlignHCenter
        validator: IntValidator { bottom: 0; top: 255 }
        text: value
        selectByMouse: true
        function commit(v) {
            v = Math.max(0, Math.min(255, v))
            // Re-bind (not assign) so later external color changes still
            // show up in the field.
            text = Qt.binding(() => value)
            if (v !== value) valueEdited(v)
        }
        onEditingFinished: commit(text === "" ? value : parseInt(text))
        Keys.onUpPressed: commit(value + 1)
        Keys.onDownPressed: commit(value - 1)
    }

    property int red: 255
    property int green: 255
    property int blue: 255
    property int pickerWidth: 200
    property int pickerHeight: 140
    property int hueStripHeight: 18
    // Numeric RGB input alongside the visual picker — per user request, so
    // one can both click/drag and type in exact numbers (0-255 per
    // channel).
    property bool showNumericInputs: true

    signal picked(int r, int g, int b)

    // Quick one-click selection of basic colors — per user request, the
    // same list (by RGB) as in ColorWheel.qml, for consistency.
    readonly property var basicColors: [
        { name: qsTr("Red"), r: 255, g: 0, b: 0 },
        { name: qsTr("Orange"), r: 255, g: 140, b: 0 },
        { name: qsTr("Yellow"), r: 255, g: 220, b: 0 },
        { name: qsTr("Green"), r: 0, g: 200, b: 0 },
        { name: qsTr("Cyan"), r: 0, g: 220, b: 220 },
        { name: qsTr("Blue"), r: 30, g: 80, b: 255 },
        { name: qsTr("Purple"), r: 150, g: 0, b: 255 },
        { name: qsTr("Pink"), r: 255, g: 60, b: 180 },
        { name: qsTr("White"), r: 255, g: 255, b: 255 },
    ]

    implicitWidth: pickerWidth
    // +8+48 — the quick-color row (basicColors, a Flow of 22px squares,
    // typically wraps to 2 rows at a typical pickerWidth).
    implicitHeight: pickerHeight + 8 + hueStripHeight + 8 + 48 + (showNumericInputs ? 8 + 28 : 0)

    // The picker's internal HSV state — the source of truth DURING
    // interaction (dragging). Synced from red/green/blue only when they
    // change from OUTSIDE (not due to our own picked()) — otherwise the
    // indicator would jump back after every click due to HSV<->RGB
    // rounding error and the round-trip delay to the device.
    property real hue01: 0
    property real sat01: 1
    property real val01: 1
    property bool dragging: false
    // RGB currently shown in the numeric fields — kept locally (not read
    // back from red/green/blue) so the fields follow the SV square / hue
    // strip immediately and vice versa, even when the ViewModel does not
    // echo the value back (e.g. settings not yet read from the device).
    property var shownRgb: [255, 255, 255]

    function rgbToHsv(r, g, b) {
        r /= 255; g /= 255; b /= 255
        const max = Math.max(r, g, b), min = Math.min(r, g, b)
        const d = max - min
        let h = 0
        if (d !== 0) {
            if (max === r) h = (((g - b) / d) % 6 + 6) % 6
            else if (max === g) h = (b - r) / d + 2
            else h = (r - g) / d + 4
            h /= 6
        }
        const s = max === 0 ? 0 : d / max
        return [h, s, max]
    }

    function hsvToRgb(h, s, v) {
        const i = Math.floor(h * 6)
        const f = h * 6 - i
        const p = v * (1 - s)
        const q = v * (1 - f * s)
        const t = v * (1 - (1 - f) * s)
        let r, g, b
        switch (i % 6) {
            case 0: r = v; g = t; b = p; break
            case 1: r = q; g = v; b = p; break
            case 2: r = p; g = v; b = t; break
            case 3: r = p; g = q; b = v; break
            case 4: r = t; g = p; b = v; break
            default: r = v; g = p; b = q; break
        }
        return [Math.round(r * 255), Math.round(g * 255), Math.round(b * 255)]
    }

    function hexOfHue(h) {
        const rgb = hsvToRgb(h, 1.0, 1.0)
        function toHex(x) { const s = x.toString(16); return s.length === 1 ? "0" + s : s }
        return "#" + toHex(rgb[0]) + toHex(rgb[1]) + toHex(rgb[2])
    }

    function syncFromInputs() {
        const hsv = rgbToHsv(root.red, root.green, root.blue)
        hue01 = hsv[0]; sat01 = hsv[1]; val01 = hsv[2]
        shownRgb = [root.red, root.green, root.blue]
    }

    Component.onCompleted: syncFromInputs()
    onRedChanged: if (!dragging) syncFromInputs()
    onGreenChanged: if (!dragging) syncFromInputs()
    onBlueChanged: if (!dragging) syncFromInputs()

    function applyColor() {
        const rgb = hsvToRgb(hue01, sat01, val01)
        shownRgb = rgb
        root.picked(rgb[0], rgb[1], rgb[2])
    }

    // Exact RGB from the numeric fields or a quick-color swatch: move the
    // square/strip indicators to match, then emit.
    function setRgb(r, g, b) {
        const hsv = rgbToHsv(r, g, b)
        // Black/grey have no defined hue/saturation — keep the current
        // ones so the indicators don't snap to red.
        if (hsv[2] > 0 && hsv[1] > 0) hue01 = hsv[0]
        if (hsv[2] > 0) sat01 = hsv[1]
        val01 = hsv[2]
        shownRgb = [r, g, b]
        root.picked(r, g, b)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Flow {
            Layout.preferredWidth: root.pickerWidth
            spacing: 4

            Repeater {
                model: root.basicColors
                delegate: Rectangle {
                    required property var modelData
                    width: 22; height: 22; radius: 4
                    color: Qt.rgba(modelData.r / 255, modelData.g / 255, modelData.b / 255, 1)
                    border.width: 1
                    border.color: "#40000000"

                    ToolTip.visible: swatchArea.containsMouse
                    ToolTip.text: modelData.name

                    MouseArea {
                        id: swatchArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.setRgb(modelData.r, modelData.g, modelData.b)
                    }
                }
            }
        }

        Rectangle {
            id: svRect
            Layout.preferredWidth: root.pickerWidth
            Layout.preferredHeight: root.pickerHeight
            color: root.hexOfHue(root.hue01)

            Rectangle { // white -> transparent (saturation, left to right)
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#ffffffff" }
                    GradientStop { position: 1.0; color: "#00ffffff" }
                }
            }
            Rectangle { // transparent -> black (value, top to bottom)
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 1.0; color: "#ff000000" }
                }
            }

            Rectangle {
                width: 12; height: 12; radius: 6
                border.width: 2
                border.color: "#ffffff"
                color: "transparent"
                x: root.sat01 * svRect.width - width / 2
                y: (1 - root.val01) * svRect.height - height / 2
            }

            MouseArea {
                anchors.fill: parent
                onPressed: (mouse) => { root.dragging = true; root.pickSv(mouse.x, mouse.y) }
                onPositionChanged: (mouse) => { if (pressed) root.pickSv(mouse.x, mouse.y) }
                onReleased: root.dragging = false
            }
        }

        Rectangle {
            id: hueRect
            Layout.preferredWidth: root.pickerWidth
            Layout.preferredHeight: root.hueStripHeight
            radius: 3
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#ff0000" }
                GradientStop { position: 0.166; color: "#ffff00" }
                GradientStop { position: 0.333; color: "#00ff00" }
                GradientStop { position: 0.5; color: "#00ffff" }
                GradientStop { position: 0.666; color: "#0000ff" }
                GradientStop { position: 0.833; color: "#ff00ff" }
                GradientStop { position: 1.0; color: "#ff0000" }
            }

            Rectangle {
                width: 6; height: hueRect.height + 4
                y: -2
                radius: 2
                color: "#ffffff"
                border.color: "#000000"
                border.width: 1
                x: root.hue01 * hueRect.width - width / 2
            }

            MouseArea {
                anchors.fill: parent
                onPressed: (mouse) => { root.dragging = true; root.pickHue(mouse.x) }
                onPositionChanged: (mouse) => { if (pressed) root.pickHue(mouse.x) }
                onReleased: root.dragging = false
            }
        }

        RowLayout {
            visible: root.showNumericInputs
            Layout.preferredWidth: root.pickerWidth
            spacing: 6

            Text { text: "R"; color: "#ff6b6b"; font.pixelSize: 12 }
            ChannelField {
                value: root.shownRgb[0]
                onValueEdited: (value) => root.setRgb(value, root.shownRgb[1], root.shownRgb[2])
            }
            Text { text: "G"; color: "#6bff8f"; font.pixelSize: 12 }
            ChannelField {
                value: root.shownRgb[1]
                onValueEdited: (value) => root.setRgb(root.shownRgb[0], value, root.shownRgb[2])
            }
            Text { text: "B"; color: "#6b9dff"; font.pixelSize: 12 }
            ChannelField {
                value: root.shownRgb[2]
                onValueEdited: (value) => root.setRgb(root.shownRgb[0], root.shownRgb[1], value)
            }
        }
    }

    function pickSv(px, py) {
        root.sat01 = Math.max(0, Math.min(1, px / svRect.width))
        root.val01 = 1 - Math.max(0, Math.min(1, py / svRect.height))
        applyColor()
    }

    function pickHue(px) {
        root.hue01 = Math.max(0, Math.min(1, px / hueRect.width))
        applyColor()
    }
}
