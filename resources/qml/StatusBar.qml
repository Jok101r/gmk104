import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// StatusBar — top panel: device name + connection status
// (spec, section 13/29).
// ---------------------------------------------------------------------------
Rectangle {
    id: root

    required property var theme
    required property var deviceViewModel

    color: theme.surface
    border.color: theme.border
    border.width: 0
    height: 52

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: theme.spacingLarge
        anchors.rightMargin: theme.spacingLarge
        spacing: theme.spacingMedium

        Rectangle {
            width: 10
            height: 10
            radius: 5
            color: {
                if (root.deviceViewModel.isReady) return theme.success
                if (root.deviceViewModel.isBusy) return theme.warning
                return theme.textDisabled
            }

            SequentialAnimation on opacity {
                running: root.deviceViewModel.isBusy
                loops: Animation.Infinite
                NumberAnimation { from: 1.0; to: 0.35; duration: 600 }
                NumberAnimation { from: 0.35; to: 1.0; duration: 600 }
            }
        }

        ColumnLayout {
            spacing: 0

            Text {
                text: root.deviceViewModel.isReady
                    ? root.deviceViewModel.deviceName
                    : qsTr("Zuoya Keyboard Configurator")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeBase
                font.bold: true
            }
            Text {
                text: root.deviceViewModel.statusMessage
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
            }
        }

        Item { Layout.fillWidth: true }

        Button {
            text: root.deviceViewModel.isReady ? qsTr("Disconnect") : qsTr("Connect")
            enabled: !root.deviceViewModel.isBusy
            onClicked: {
                if (root.deviceViewModel.isReady) {
                    root.deviceViewModel.disconnectFromDevice()
                } else {
                    root.deviceViewModel.connectToDevice()
                }
            }
        }
    }
}
