import QtQuick
import QtQuick.Controls

Button {
    id: control

    implicitHeight: Math.max(36, implicitContentHeight + 16)
    leftPadding: 14
    rightPadding: 14
    topPadding: 8
    bottomPadding: 8
    hoverEnabled: true

    readonly property bool emphasized: highlighted || checked

    background: Rectangle {
        implicitWidth: 72
        radius: 8
        color: {
            const base = control.emphasized ? control.palette.highlight : control.palette.button
            if (!control.enabled) return control.palette.button
            if (control.down) return Qt.darker(base, 1.18)
            return control.hovered ? Qt.lighter(base, 1.1) : base
        }
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? control.palette.windowText
                     : control.enabled && control.emphasized ? "transparent" : control.palette.mid
    }

    contentItem: Text {
        text: control.text
        font: control.font
        color: control.emphasized && control.enabled ? control.palette.highlightedText
                                                     : control.palette.buttonText
        opacity: control.enabled ? 1 : 0.62
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
