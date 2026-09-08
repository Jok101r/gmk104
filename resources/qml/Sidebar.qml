import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// Sidebar — application navigation (spec, section 13).
//
// Items that require a connected device are visually muted while
// deviceViewModel.isReady == false. All sections in the list below are
// real, working pages (the "Device"/"Diagnostics" placeholders have been
// removed — see the comment on items below).
// ---------------------------------------------------------------------------
Rectangle {
    id: root

    required property var theme
    required property var deviceViewModel
    property string currentPage: "dashboard"
    // Not "appVersion" — that's the name of the global context property
    // (Application.cpp), and a local property with the same name here
    // would make "appVersion: appVersion" in Main.qml a self-reference to
    // itself instead of to the context property (a property from an
    // object literal shadows the context in its own bindings).
    property string versionLabel: ""

    signal pageSelected(string page)

    color: theme.sidebarBackground

    readonly property var items: [
        { page: "dashboard", label: qsTr("Dashboard"), requiresDevice: false },
        { page: "keyboard", label: qsTr("Keyboard Lighting"), requiresDevice: true },
        // "lighting" (RGB Matrix per-key) is deliberately hidden from
        // navigation at the user's request — with his specific switches
        // (bottom south-facing LED + opaque keycaps with no shine-through)
        // the effect is barely visible physically. The functionality/
        // page/ViewModel have NOT been removed — only taken out of the
        // list below, easy to bring back with one line if the switches/
        // keycaps change.
        { page: "keymapping", label: qsTr("Key Mapping"), requiresDevice: true },
        { page: "rgbHotkeys", label: qsTr("RGB Hotkeys"), requiresDevice: true },
        { page: "macros", label: qsTr("Macros"), requiresDevice: true },
        { page: "screen", label: qsTr("Screen"), requiresDevice: true },
        { page: "profiles", label: qsTr("Profiles"), requiresDevice: true },
        { page: "settings", label: qsTr("Settings"), requiresDevice: false },
        // "device" and "diagnostics" have been removed from navigation at
        // the user's request — both were empty placeholders (PlaceholderPage,
        // with no real ViewModel/functionality), unlike "lighting" above,
        // so they've been removed from Main.qml entirely rather than just
        // hidden.
    ]

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: theme.spacingLarge
        anchors.bottomMargin: theme.spacingLarge
        spacing: 2

        Text {
            Layout.leftMargin: theme.spacingLarge
            Layout.bottomMargin: theme.spacingMedium
            text: qsTr("Zuoya GMK104")
            color: theme.textPrimary
            font.pixelSize: theme.fontSizeMedium
            font.bold: true
        }

        Repeater {
            model: root.items

            delegate: ItemDelegate {
                required property var modelData

                Layout.fillWidth: true
                Layout.preferredHeight: 36
                Layout.leftMargin: theme.spacingSmall
                Layout.rightMargin: theme.spacingSmall

                enabled: !modelData.requiresDevice || root.deviceViewModel.isReady
                opacity: enabled ? 1.0 : 0.4

                background: Rectangle {
                    radius: theme.radiusSmall
                    color: root.currentPage === modelData.page
                        ? theme.accentMuted
                        : (parent.hovered ? theme.surfaceAlt : "transparent")
                }

                contentItem: Text {
                    text: modelData.label
                    color: root.currentPage === modelData.page ? theme.accent : theme.textPrimary
                    font.pixelSize: theme.fontSizeBase
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: theme.spacingMedium
                }

                onClicked: root.pageSelected(modelData.page)
            }
        }

        Item { Layout.fillHeight: true } // spacer pushing content down

        // Version number — just "v" + a number (PROJECT_VERSION from
        // CMakeLists.txt, see Application.cpp), no natural-language words,
        // so it doesn't need qsTr()/translation.
        Text {
            visible: root.versionLabel.length > 0
            Layout.leftMargin: theme.spacingLarge
            Layout.bottomMargin: theme.spacingSmall
            text: "v" + root.versionLabel
            color: theme.textDisabled
            font.pixelSize: theme.fontSizeSmall
        }
    }
}
