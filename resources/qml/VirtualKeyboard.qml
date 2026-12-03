import QtQuick
import QtQuick.Controls

// ---------------------------------------------------------------------------
// VirtualKeyboard (spec, section 14)
//
// An interactive diagram of the Zuoya GMK104 keyboard, built on real,
// experimentally confirmed data (see ui/models/KeyboardLayout.h — every
// key references a specific confirmed offset in the layout buffer, or is
// explicitly marked as unconfirmed).
//
// Supports: hover, single/multi selection (Ctrl/Cmd+click), visual
// indication of keys with no confirmed offset (used for read/write in
// Phase 6, here they're simply dimmer).
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var layoutModel
    property real unitSize: 40
    property real keyGap: 4
    // When true, priority is given to the current binding (bindingLabel,
    // Phase 6) rather than the key's physical label. Dashboard uses false
    // (just a diagram), KeyMappingPage uses true (what's actually assigned).
    property bool showBindings: false
    property bool compactLabels: false

    readonly property var shortLabels: ({
        "PRTSC": "Prt", "SCRLK": "Scr", "PAUSE": "Pau", "BACKSPACE": "⌫",
        "CAPS": "Caps", "CAPSLOCK": "Caps", "NUMLOCK": "Num", "PAGEUP": "Pg↑",
        "PAGEDOWN": "Pg↓", "KP_ENTER": "↵", "SCREENBTN1": "", "SCREENBTN2": ""
    })

    // Layout dimensions in units (ANSI TKL + numpad, see ui/models/
    // KeyboardLayout.h) — exposed as named properties so the caller can
    // compute a unitSize that fits the entire layout within the
    // container's width WITHOUT horizontal scrolling (see Dashboard/
    // KeyMappingPage — previously a fixed unitSize on a too-narrow window
    // got clipped by the Flickable unnoticeably to the user, which looked
    // like "everything got messed up").
    readonly property int totalUnitsX: 26
    readonly property int totalUnitsY: 7

    implicitWidth: totalUnitsX * (unitSize + keyGap)
    implicitHeight: totalUnitsY * (unitSize + keyGap)

    // LCD screen + rotary knob in the top-right corner — physically
    // confirmed (see PROTOCOL.md, "Screen and knob"), but these are NOT
    // keys (they don't participate in the layout buffer, so they're not
    // in KeyboardLayoutModel) — a purely visual element for geometric
    // resemblance to the real keyboard (based on the user's photo). Per
    // the user's clarification, the knob sits EXACTLY above KP_MINUS
    // (x=23 in Row 1) — the dial's center is aligned with that column's
    // center.
    Rectangle {
        x: 20.5 * (root.unitSize + root.keyGap)
        y: 0
        width: 2.0 * root.unitSize + 1.0 * root.keyGap
        height: root.unitSize
        radius: root.theme.radiusSmall
        color: "#0a0a0a"
        border.color: root.theme.border
        border.width: 1

        Text {
            anchors.centerIn: parent
            text: qsTr("Screen")
            color: root.theme.accent
            font.pixelSize: Math.min(11, root.unitSize * 0.3)
        }
    }

    Rectangle {
        // Dial center = center of the KP_MINUS column (x=23, width 1 unit):
        // 23*(unitSize+keyGap) + unitSize/2.
        x: 23.0 * (root.unitSize + root.keyGap) + root.unitSize / 2 - width / 2
        y: (root.unitSize - width) / 2
        width: Math.min(root.unitSize, root.unitSize * 0.8)
        height: width
        radius: width / 2
        color: root.theme.surfaceAlt
        border.color: root.theme.border
        border.width: 1

        ToolTip.visible: dialArea.containsMouse
        ToolTip.delay: 500
        ToolTip.text: qsTr("Rotary knob (physically confirmed, protocol not identified — see PROTOCOL.md)")

        MouseArea {
            id: dialArea
            anchors.fill: parent
            hoverEnabled: true
        }
    }

    Repeater {
        model: root.layoutModel

        delegate: Rectangle {
            id: keyDelegate

            required property string keyId
            required property string label
            required property string bindingLabel
            required property real keyX
            required property real keyY
            required property real keyWidth
            required property real keyHeight
            required property bool hasOffset
            required property bool selected
            required property int index

            x: keyX * (root.unitSize + root.keyGap)
            y: keyY * (root.unitSize + root.keyGap)
            width: keyWidth * root.unitSize + (keyWidth - 1) * root.keyGap
            height: keyHeight * root.unitSize + (keyHeight - 1) * root.keyGap
            radius: root.theme.radiusSmall

            color: {
                if (selected) return root.theme.accentMuted
                if (mouseArea.containsMouse) return root.theme.surfaceAlt
                return root.theme.surface
            }
            border.color: selected ? root.theme.accent : root.theme.border
            border.width: selected ? 2 : 1
            opacity: hasOffset ? 1.0 : 0.55

            Text {
                anchors.centerIn: parent
                text: (root.showBindings && keyDelegate.bindingLabel.length > 0)
                    ? keyDelegate.bindingLabel
                    : root.compactLabels && keyDelegate.keyId in root.shortLabels
                      ? root.shortLabels[keyDelegate.keyId] : keyDelegate.label
                color: root.theme.textPrimary
                font.pixelSize: Math.max(7, Math.min(root.theme.fontSizeSmall, root.unitSize * 0.53))
                fontSizeMode: root.compactLabels ? Text.HorizontalFit : Text.FixedSize
                minimumPixelSize: 6
                elide: Text.ElideRight
                width: parent.width - 4
                horizontalAlignment: Text.AlignHCenter
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: (mouse) => {
                    const additive = (mouse.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) !== 0
                    root.layoutModel.toggleSelection(keyDelegate.index, additive)
                }

                ToolTip.visible: containsMouse
                ToolTip.delay: 500
                ToolTip.text: keyDelegate.hasOffset
                    ? keyDelegate.keyId
                    : keyDelegate.keyId + " " + qsTr("(protocol offset not confirmed yet)")
            }
        }
    }
}
