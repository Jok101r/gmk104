import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// DashboardPage (spec, section 31).
//
// Shows only what is actually confirmed by the protocol (spec, section
// 48, item 13) — no made-up fields like "firmware version"/"battery" etc.,
// until a confirmed command exists for them (see PROTOCOL.md).
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var layoutModel

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            // FIXED: this used to have an explicit width "width: root.width"
            // (the entire page) + anchors.rightMargin without anchors.right
            // — in QML, a margin without its corresponding anchor has no
            // effect, so the right margin was being ignored. The content
            // shifted left by leftMargin, but the width didn't shrink —
            // cards "ran off" to the right past the visible area by exactly
            // the margin amount (hence the cards' right edges being cut off
            // in the screenshot). anchors.left/right/top + anchors.margins
            // is a self-contained, reactive replacement: width always
            // equals the ScrollView's width minus the margins on both sides.
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: theme.spacingLarge
            spacing: theme.spacingLarge

            Text {
                text: qsTr("Dashboard")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }

            // --- Empty state: device not connected ---------------------
            Rectangle {
                visible: !root.deviceViewModel.isReady
                Layout.fillWidth: true
                Layout.preferredHeight: 120
                radius: theme.radiusMedium
                color: theme.surface
                border.color: theme.border

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: theme.spacingSmall
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: 320
                        text: root.deviceViewModel.statusMessage
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeMedium
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: !root.deviceViewModel.isBusy
                        text: qsTr("Connect")
                        onClicked: root.deviceViewModel.connectToDevice()
                    }
                }
            }

            // --- Device information cards --------------------------------
            GridLayout {
                visible: root.deviceViewModel.isReady
                Layout.fillWidth: true
                columns: 3
                columnSpacing: theme.spacingMedium
                rowSpacing: theme.spacingMedium

                InfoCard {
                    theme: root.theme
                    title: qsTr("Device")
                    value: root.deviceViewModel.deviceName
                    subtitle: root.deviceViewModel.manufacturer
                }
                InfoCard {
                    theme: root.theme
                    title: qsTr("VID / PID")
                    value: root.deviceViewModel.vendorIdHex + " / " + root.deviceViewModel.productIdHex
                }
                InfoCard {
                    theme: root.theme
                    title: qsTr("Connection")
                    value: qsTr("Ready")
                    valueColor: theme.success
                }
                InfoCard {
                    theme: root.theme
                    title: qsTr("Protocol response")
                    value: root.deviceViewModel.protocolVersionHex
                    subtitle: qsTr("raw value, exact meaning not confirmed — see PROTOCOL.md")
                }
                InfoCard {
                    theme: root.theme
                    title: qsTr("Layers")
                    value: root.deviceViewModel.layerCount > 0 ? String(root.deviceViewModel.layerCount) : "—"
                }
                InfoCard {
                    theme: root.theme
                    title: qsTr("Capabilities")
                    value: [
                        root.deviceViewModel.rgbLightingSupported ? qsTr("RGB") : "",
                        root.deviceViewModel.screenSupported ? qsTr("Screen") : "",
                        root.deviceViewModel.macrosSupported ? qsTr("Macros") : "",
                    ].filter(s => s.length > 0).join(" · ") || "—"
                }
            }

            // --- Keyboard visualization ----------------------------------
            Text {
                visible: root.deviceViewModel.isReady
                text: qsTr("Keyboard layout")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeMedium
                font.bold: true
            }

            Rectangle {
                id: keyboardCard
                visible: root.deviceViewModel.isReady
                Layout.fillWidth: true
                Layout.preferredHeight: keyboardView.implicitHeight + theme.spacingLarge * 2
                radius: theme.radiusMedium
                color: theme.surface
                border.color: theme.border
                clip: true

                Item {
                    id: keyboardFlick
                    anchors.fill: parent
                    anchors.margins: theme.spacingLarge

                    VirtualKeyboard {
                        id: keyboardView
                        theme: root.theme
                        layoutModel: root.layoutModel
                        // Dashboard is an overview card (not for precise
                        // key clicking — that's what Key Mapping is for),
                        // so it deliberately has NO lower bound and NO
                        // scrolling — the keyboard ALWAYS fits the card's
                        // width entirely, like the other cards on this
                        // page, even if the keys end up tiny on narrow
                        // windows.
                        unitSize: Math.max(4, Math.min(40,
                            (keyboardFlick.width - (totalUnitsX - 1) * keyGap) / totalUnitsX))
                    }
                }
            }

            Item { Layout.preferredHeight: theme.spacingLarge }
        }
    }

    component InfoCard: Rectangle {
        id: card
        property var theme
        property string title
        property string value
        property string subtitle: ""
        property color valueColor: theme ? theme.textPrimary : "white"

        Layout.fillWidth: true
        // 76 — an eyeballed minimum for a short card; if the subtitle
        // wraps across multiple lines (long translations — German,
        // French, etc.), the card grows to fit the actual text instead of
        // clipping it (see the user complaint — text must always fit in
        // the form, in any language).
        Layout.preferredHeight: Math.max(76, cardColumn.implicitHeight + (theme ? theme.spacingMedium : 8) * 2)
        radius: theme ? theme.radiusMedium : 8
        color: theme ? theme.surface : "gray"
        border.color: theme ? theme.border : "black"

        ColumnLayout {
            id: cardColumn
            anchors.fill: parent
            anchors.margins: theme ? theme.spacingMedium : 8
            spacing: 2

            Text {
                text: card.title
                color: theme ? theme.textSecondary : "gray"
                font.pixelSize: theme ? theme.fontSizeSmall : 11
            }
            Text {
                text: card.value
                color: card.valueColor
                font.pixelSize: theme ? theme.fontSizeMedium : 14
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                visible: card.subtitle.length > 0
                text: card.subtitle
                color: theme ? theme.textSecondary : "gray"
                font.pixelSize: theme ? theme.fontSizeSmall - 1 : 10
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }
}
