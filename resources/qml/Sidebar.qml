import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    required property var theme
    required property var deviceViewModel
    property string currentPage: "dashboard"
    property string versionLabel: ""

    signal pageSelected(string page)

    color: theme.sidebarBackground

    readonly property var items: [
        { page: "dashboard", label: qsTr("Dashboard"), requiresDevice: false },
        { page: "keyboard", label: qsTr("Lighting"), requiresDevice: true },
        { page: "keymapping", label: qsTr("Key Mapping"), requiresDevice: true },
        { page: "rgbHotkeys", label: qsTr("RGB Hotkeys"), requiresDevice: true },
        { page: "macros", label: qsTr("Macros"), requiresDevice: true },
        { page: "screen", label: qsTr("Screen"), requiresDevice: true },
        { page: "profiles", label: qsTr("Profiles"), requiresDevice: true },
    ]

    Rectangle {
        anchors.right: parent.right
        height: parent.height
        width: 1
        color: root.theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 20
        anchors.bottomMargin: 18
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.bottomMargin: 18
            spacing: 11

            Rectangle {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                radius: 10
                color: root.theme.accentMuted

                NavigationIcon {
                    anchors.centerIn: parent
                    kind: "device"
                    ink: root.theme.accent
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Label {
                    text: "GMK104"
                    color: root.theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Label {
                    text: "Zuoya Configurator"
                    color: root.theme.textSecondary
                    font.pixelSize: root.theme.fontSizeSmall
                }
            }
        }

        Repeater {
            model: root.items
            delegate: NavigationRow {
                required property var modelData
                page: modelData.page
                text: modelData.label
                enabled: !modelData.requiresDevice || root.deviceViewModel.isReady
            }
        }

        Item { Layout.fillHeight: true }

        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 9
            Layout.rightMargin: 9
            Layout.preferredHeight: 1
            color: root.theme.border
        }

        NavigationRow {
            page: "settings"
            text: qsTr("Settings")
        }

        Label {
            visible: root.versionLabel.length > 0
            Layout.leftMargin: 12
            Layout.topMargin: 5
            text: "v" + root.versionLabel
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
        }
    }

    component NavigationRow: ItemDelegate {
        id: row
        required property string page
        readonly property bool current: root.currentPage === page
        Layout.fillWidth: true
        Layout.preferredHeight: 40
        leftPadding: 11
        rightPadding: 10
        hoverEnabled: true
        Accessible.selected: current

        background: Rectangle {
            radius: root.theme.radiusSmall
            color: row.current ? root.theme.accentMuted
                   : row.hovered ? root.theme.surfaceAlt : "transparent"
            border.width: row.visualFocus ? 2 : 0
            border.color: root.theme.accent

            Rectangle {
                visible: row.current
                anchors.left: parent.left
                anchors.leftMargin: 3
                anchors.verticalCenter: parent.verticalCenter
                width: 3
                height: 17
                radius: 1.5
                color: root.theme.accent
            }
        }

        contentItem: RowLayout {
            spacing: 10
            NavigationIcon {
                kind: row.page
                ink: row.current ? root.theme.accent : root.theme.textSecondary
                opacity: row.enabled ? 1 : 0.65
            }
            Label {
                Layout.fillWidth: true
                text: row.text
                color: row.current ? root.theme.accent
                       : row.enabled ? root.theme.textPrimary : root.theme.textDisabled
                font.pixelSize: root.theme.fontSizeBase
                font.weight: row.current ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
        }
        onClicked: root.pageSelected(page)
    }
}
