import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "underglowColorPicker"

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

    required property var theme
    property int red: 255
    property int green: 255
    property int blue: 255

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

    implicitWidth: 450
    implicitHeight: panel.implicitHeight + 2 * theme.spacingMedium

    property real hue01: 0
    property real sat01: 1
    property real val01: 1
    readonly property bool dragging: svArea.pressed || hueSlider.pressed
    property var shownRgb: [255, 255, 255]
    readonly property string hexValue: hexOfRgb(shownRgb)
    readonly property bool wide: width >= 480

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

    function hexOfRgb(rgb) {
        return "#" + rgb.map(value => value.toString(16).padStart(2, "0")).join("").toUpperCase()
    }

    function syncFromInputs() {
        const hsv = rgbToHsv(root.red, root.green, root.blue)
        if (hsv[1] > 0) hue01 = hsv[0]
        if (hsv[2] > 0) sat01 = hsv[1]
        val01 = hsv[2]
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

    function commitHex(value) {
        const digits = value.trim().replace(/^#/, "")
        if (/^[0-9A-Fa-f]{6}$/.test(digits)) {
            const color = parseInt(digits, 16)
            const r = (color >> 16) & 255
            const g = (color >> 8) & 255
            const b = color & 255
            if (r !== shownRgb[0] || g !== shownRgb[1] || b !== shownRgb[2])
                setRgb(r, g, b)
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.theme.surfaceAlt
        radius: root.theme.radiusMedium
        border.color: root.theme.border
    }

    GridLayout {
        id: panel
        anchors.fill: parent
        anchors.margins: root.theme.spacingMedium
        columns: root.wide ? 2 : 1
        columnSpacing: root.theme.spacingLarge
        rowSpacing: root.theme.spacingMedium

        Label {
            Layout.columnSpan: panel.columns
            text: qsTranslate("KeyboardPage", "Color")
            color: root.theme.textPrimary
            font.bold: true
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 280
            Layout.preferredHeight: 178
            spacing: root.theme.spacingMedium

            Rectangle {
                id: svRect
                Layout.fillWidth: true
                Layout.fillHeight: true
                focus: false
                activeFocusOnTab: true
                Accessible.name: qsTr("Saturation and value")
                Accessible.role: Accessible.Slider
                color: Qt.hsva(root.hue01, 1, 1, 1)

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "white" }
                        GradientStop { position: 1; color: "#00FFFFFF" }
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#00000000" }
                        GradientStop { position: 1; color: "black" }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    color: "transparent"
                    border.color: root.theme.accent
                    border.width: svRect.activeFocus ? 2 : 0
                }

                Rectangle {
                    width: 18; height: 18; radius: 9
                    color: root.hexValue
                    border.width: 2
                    border.color: "white"
                    x: root.sat01 * (svRect.width - width)
                    y: (1 - root.val01) * (svRect.height - height)
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 2
                        radius: width / 2
                        border.color: "#90000000"
                        color: "transparent"
                    }
                }

                Keys.onLeftPressed: root.changeSv(-0.02, 0)
                Keys.onRightPressed: root.changeSv(0.02, 0)
                Keys.onUpPressed: root.changeSv(0, 0.02)
                Keys.onDownPressed: root.changeSv(0, -0.02)

                MouseArea {
                    id: svArea
                    anchors.fill: parent
                    onPressed: (mouse) => {
                        svRect.forceActiveFocus()
                        root.pickSv(mouse.x, mouse.y)
                    }
                    onPositionChanged: (mouse) => { if (pressed) root.pickSv(mouse.x, mouse.y) }
                }
            }

            Slider {
                id: hueSlider
                Layout.preferredWidth: 26
                Layout.fillHeight: true
                orientation: Qt.Vertical
                from: 0
                to: 1
                stepSize: 0.01
                value: root.hue01
                Accessible.name: qsTr("Hue")
                onMoved: {
                    root.hue01 = value
                    root.applyColor()
                }

                background: Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#FF0000" }
                        GradientStop { position: 1/6; color: "#FF00FF" }
                        GradientStop { position: 2/6; color: "#0000FF" }
                        GradientStop { position: 3/6; color: "#00FFFF" }
                        GradientStop { position: 4/6; color: "#00FF00" }
                        GradientStop { position: 5/6; color: "#FFFF00" }
                        GradientStop { position: 1; color: "#FF0000" }
                    }
                }
                handle: Rectangle {
                    width: hueSlider.width + 2; height: 10; radius: 5
                    x: -1
                    y: hueSlider.visualPosition * (hueSlider.height - height)
                    color: "white"
                    border.width: hueSlider.activeFocus ? 2 : 1
                    border.color: hueSlider.activeFocus ? root.theme.accent : "#9F000000"
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 230
            spacing: root.theme.spacingMedium

            RowLayout {
                Rectangle {
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 38
                    radius: root.theme.radiusSmall
                    color: root.hexValue
                    border.color: root.theme.controlBorder
                }
                Label {
                    text: "HEX"
                    color: root.theme.textSecondary
                }
                TextField {
                    id: hexInput
                    objectName: "underglowHexInput"
                    Layout.fillWidth: true
                    font.family: "monospace"
                    selectByMouse: true
                    Accessible.name: "HEX"
                    maximumLength: 7
                    validator: RegularExpressionValidator { regularExpression: /#?[0-9A-Fa-f]{0,6}/ }
                    text: root.hexValue
                    onEditingFinished: {
                        root.commitHex(text)
                        text = Qt.binding(() => root.hexValue)
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: root.theme.spacingSmall
                Repeater {
                    model: root.basicColors
                    delegate: Button {
                        id: swatch
                        required property var modelData
                        implicitWidth: 28
                        implicitHeight: 28
                        Accessible.name: modelData.name
                        ToolTip.visible: hovered || activeFocus
                        ToolTip.text: modelData.name
                        onClicked: root.setRgb(modelData.r, modelData.g, modelData.b)
                        background: Rectangle {
                            radius: width / 2
                            color: Qt.rgba(swatch.modelData.r / 255, swatch.modelData.g / 255,
                                           swatch.modelData.b / 255, 1)
                            border.width: swatch.activeFocus ? 2 : 1
                            border.color: swatch.activeFocus ? root.theme.accent : root.theme.controlBorder
                        }
                    }
                }
            }

            RowLayout {
                spacing: root.theme.spacingSmall
                Label { text: "R" }
                ChannelField {
                    Accessible.name: "R"
                    value: root.shownRgb[0]
                    onValueEdited: (value) => root.setRgb(value, root.shownRgb[1], root.shownRgb[2])
                }
                Label { text: "G" }
                ChannelField {
                    Accessible.name: "G"
                    value: root.shownRgb[1]
                    onValueEdited: (value) => root.setRgb(root.shownRgb[0], value, root.shownRgb[2])
                }
                Label { text: "B" }
                ChannelField {
                    Accessible.name: "B"
                    value: root.shownRgb[2]
                    onValueEdited: (value) => root.setRgb(root.shownRgb[0], root.shownRgb[1], value)
                }
            }
        }
    }

    function clamp(value) {
        return Math.max(0, Math.min(1, value))
    }

    function pickSv(px, py) {
        sat01 = clamp(px / svRect.width)
        val01 = 1 - clamp(py / svRect.height)
        applyColor()
    }

    function changeSv(ds, dv) {
        sat01 = clamp(sat01 + ds)
        val01 = clamp(val01 + dv)
        applyColor()
    }
}
