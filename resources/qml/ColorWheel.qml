import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// ColorWheel — interactive color picking via Hue(angle)+Saturation(radius),
// instead of sliders (per user request, Phase 13), plus a numeric RGB input
// alongside it (also per request — converted to Hue+Saturation, Value is
// treated as fixed at maximum on input since the device has no separate
// Value channel for this field — see below). Used on LightingPage: RGB
// Matrix (interface C) only stores Hue+Saturation (0-255 each, WITHOUT a
// separate Value/Brightness — that's controlled by a separate Brightness
// slider in the same place) — a wheel rather than an SV square, because
// the device physically only has these 2 channels for color.
//
// `hue`/`saturation` — input (0-255, usually bound to the ViewModel).
// picked(hue, saturation) — emitted on click/drag/RGB input.
// The dragging flag prevents the indicator from "jumping" while feedback
// from the debounced ViewModel write hasn't arrived yet (see LightingPage.qml).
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

    property int hue: 0
    property int saturation: 0
    property int wheelSize: 180
    property bool showNumericInputs: true
    readonly property bool dragging: mouseArea.pressed

    // Local copy of hue/saturation driving the indicator and the RGB
    // fields, so wheel and fields update each other immediately instead
    // of waiting for the ViewModel to echo the value back. Follows the
    // inputs when they change from outside (not mid-drag).
    property int shownHue: hue
    property int shownSat: saturation
    onHueChanged: if (!dragging) shownHue = hue
    onSaturationChanged: if (!dragging) shownSat = saturation

    function choose(h, s) {
        shownHue = h
        shownSat = s
        root.picked(h, s)
    }

    signal picked(int hue, int saturation)

    implicitWidth: wheelSize
    // +8+48 — the quick-color row (basicColors, a Flow of 22px squares,
    // typically wraps to 2 rows at a typical wheelSize).
    implicitHeight: wheelSize + 8 + 48 + (showNumericInputs ? 8 + 28 : 0)

    function hsvToRgb(h, s, v) {
        let r, g, b
        const i = Math.floor(h * 6)
        const f = h * 6 - i
        const p = v * (1 - s)
        const q = v * (1 - f * s)
        const t = v * (1 - (1 - f) * s)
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

    function rgbToHueSat(r, g, b) {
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
        return [Math.round(h * 255), Math.round(s * 255)]
    }

    function hsvToHex(h, s, v) {
        const rgb = hsvToRgb(h, s, v)
        function toHex(x) {
            const s2 = Math.max(0, Math.min(255, x)).toString(16)
            return s2.length === 1 ? "0" + s2 : s2
        }
        return "#" + toHex(rgb[0]) + toHex(rgb[1]) + toHex(rgb[2])
    }

    // Current color as RGB (Value is fixed at maximum — see the comment
    // above about this device field having no separate Value channel).
    readonly property var currentRgb: hsvToRgb(root.shownHue / 255, root.shownSat / 255, 1.0)

    // Quick one-click selection of basic colors — per user request, instead
    // of having to hit the right spot on the wheel every time. The same
    // list (by RGB) as in SVColorPicker.qml — so that "Red"/"Green"/...
    // look the same in both places in the app. Value here is always 1.0
    // (see above), so colors are converted to Hue+Sat via rgbToHueSat()
    // and remain fully saturated/bright.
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

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Flow {
            Layout.preferredWidth: root.wheelSize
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
                        onClicked: {
                            const hs = root.rgbToHueSat(modelData.r, modelData.g, modelData.b)
                            root.choose(hs[0], hs[1])
                        }
                    }
                }
            }
        }

        Item {
            id: wheelArea
            Layout.preferredWidth: root.wheelSize
            Layout.preferredHeight: root.wheelSize

            Canvas {
                id: canvas
                anchors.fill: parent
                renderStrategy: Canvas.Cooperative

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    const cx = width / 2
                    const cy = height / 2
                    const radius = Math.min(width, height) / 2 - 1
                    const stepDeg = 2
                    for (let deg = 0; deg < 360; deg += stepDeg) {
                        const a0 = (deg - stepDeg) * Math.PI / 180
                        const a1 = (deg + stepDeg) * Math.PI / 180
                        const grad = ctx.createRadialGradient(cx, cy, 0, cx, cy, radius)
                        grad.addColorStop(0, "#ffffff")
                        grad.addColorStop(1, root.hsvToHex(deg / 360, 1.0, 1.0))
                        ctx.beginPath()
                        ctx.moveTo(cx, cy)
                        ctx.arc(cx, cy, radius, a0, a1)
                        ctx.closePath()
                        ctx.fillStyle = grad
                        ctx.fill()
                    }
                }
            }

            Rectangle {
                id: indicator
                width: 14; height: 14; radius: 7
                color: "transparent"
                border.width: 2
                border.color: "#ffffff"
                readonly property real angle: (root.shownHue / 255) * 2 * Math.PI
                readonly property real r: (root.shownSat / 255) * (Math.min(wheelArea.width, wheelArea.height) / 2 - 1)
                x: wheelArea.width / 2 + r * Math.cos(angle) - width / 2
                y: wheelArea.height / 2 + r * Math.sin(angle) - height / 2

                Rectangle {
                    anchors.centerIn: parent
                    width: 4; height: 4; radius: 2
                    color: "#00000080"
                }
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                onPressed: (mouse) => root.pickAt(mouse.x, mouse.y)
                onPositionChanged: (mouse) => { if (pressed) root.pickAt(mouse.x, mouse.y) }
            }
        }

        RowLayout {
            visible: root.showNumericInputs
            Layout.preferredWidth: root.wheelSize
            spacing: 6

            Text { text: "R"; color: "#ff6b6b"; font.pixelSize: 12 }
            ChannelField {
                value: root.currentRgb[0]
                onValueEdited: (value) => {
                    const hs = root.rgbToHueSat(value, root.currentRgb[1], root.currentRgb[2])
                    root.choose(hs[0], hs[1])
                }
            }
            Text { text: "G"; color: "#6bff8f"; font.pixelSize: 12 }
            ChannelField {
                value: root.currentRgb[1]
                onValueEdited: (value) => {
                    const hs = root.rgbToHueSat(root.currentRgb[0], value, root.currentRgb[2])
                    root.choose(hs[0], hs[1])
                }
            }
            Text { text: "B"; color: "#6b9dff"; font.pixelSize: 12 }
            ChannelField {
                value: root.currentRgb[2]
                onValueEdited: (value) => {
                    const hs = root.rgbToHueSat(root.currentRgb[0], root.currentRgb[1], value)
                    root.choose(hs[0], hs[1])
                }
            }
        }
    }

    function pickAt(px, py) {
        const cx = wheelArea.width / 2, cy = wheelArea.height / 2
        const dx = px - cx, dy = py - cy
        const dist = Math.sqrt(dx * dx + dy * dy)
        const maxR = Math.min(wheelArea.width, wheelArea.height) / 2 - 1
        let angle = Math.atan2(dy, dx)
        if (angle < 0) angle += 2 * Math.PI
        const h = Math.max(0, Math.min(255, Math.round((angle / (2 * Math.PI)) * 255)))
        const s = Math.max(0, Math.min(255, Math.round(Math.min(1, dist / maxR) * 255)))
        root.choose(h, s)
    }
}
