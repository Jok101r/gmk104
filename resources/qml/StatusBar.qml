import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    required property var theme
    required property var deviceViewModel
    readonly property bool connected: deviceViewModel.isReady
    readonly property bool connecting: deviceViewModel.isBusy

    color: theme.background
    implicitHeight: 66

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: root.theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.theme.spacingLarge
        anchors.rightMargin: root.theme.spacingLarge
        spacing: root.theme.spacingMedium

        Rectangle {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            radius: 10
            color: root.theme.surfaceAlt

            NavigationIcon {
                anchors.centerIn: parent
                kind: "device"
                ink: root.theme.accent
            }

            Rectangle {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 3
                anchors.bottomMargin: 3
                width: 8
                height: width
                radius: width / 2
                border.color: root.theme.surfaceAlt
                color: root.connected ? root.theme.success
                       : root.connecting ? root.theme.warning : root.theme.textDisabled
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: root.connected ? root.deviceViewModel.deviceName : appDisplayName
                color: root.theme.textPrimary
                font.pixelSize: root.theme.fontSizeMedium
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: root.deviceViewModel.statusMessage
                visible: text.length > 0
                color: root.theme.textSecondary
                font.pixelSize: root.theme.fontSizeSmall
                elide: Text.ElideRight
            }
        }

        ConfiguratorButton {
            text: root.connected ? qsTr("Disconnect") : qsTr("Connect")
            highlighted: !root.connected && !root.connecting
            enabled: !root.connecting
            onClicked: {
                if (root.connected)
                    root.deviceViewModel.disconnectFromDevice()
                else
                    root.deviceViewModel.connectToDevice()
            }
        }
    }
}
