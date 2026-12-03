import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// ProfilesPage (Phase 10, spec section 27-28).
//
// "Save to Device" writes ONLY the confirmed parts of a profile (layout +
// RGB) through DeviceManager's already-verified round-trip methods — see
// ProfilesViewModel. The device has no separate "profile slots" mechanism
// (DeviceCapabilities.onboardProfiles=false), so profiles are local
// configuration snapshots, not hardware slot switching.
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var profilesViewModel

    FileDialog {
        id: exportDialog
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Profile (*.json)")]
        // The folder/name are set anew before each open (see
        // openExportDialog() below) — not a static binding, so the date in
        // the filename etc. doesn't "stick" to the value from the app's
        // first launch.
        onAccepted: root.profilesViewModel.exportCurrent(selectedFile)
    }
    FileDialog {
        id: importDialog
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Profile (*.json)")]
        onAccepted: root.profilesViewModel.importProfile(selectedFile)
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        // --- Profile list ---------------------------------------------
        ColumnLayout {
            Layout.preferredWidth: 260
            Layout.fillHeight: true
            spacing: theme.spacingSmall

            Text {
                text: qsTr("Profiles")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.profilesViewModel
                delegate: ItemDelegate {
                    required property int index
                    required property string name
                    width: ListView.view.width
                    height: 32
                    highlighted: root.profilesViewModel.currentIndex === index
                    text: name
                    onClicked: root.profilesViewModel.currentIndex = index
                }
            }

            ConfiguratorButton {
                Layout.fillWidth: true
                text: qsTr("Create from Device")
                enabled: root.deviceViewModel.isReady
                onClicked: root.profilesViewModel.createFromDevice(
                    qsTr("Profile %1").arg(new Date().toLocaleTimeString()))
            }
            ConfiguratorButton {
                Layout.fillWidth: true
                text: qsTr("Import…")
                onClicked: importDialog.open()
            }
        }

        // --- Actions on the selected profile ------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: theme.spacingMedium
            visible: root.profilesViewModel.currentIndex >= 0

            Text {
                text: root.profilesViewModel.statusMessage
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            GridLayout {
                columns: 2
                columnSpacing: theme.spacingMedium
                rowSpacing: theme.spacingMedium

                ConfiguratorButton {
                    Layout.fillWidth: true
                    text: qsTr("Apply to Device")
                    enabled: root.deviceViewModel.isReady && !root.profilesViewModel.loading
                    onClicked: root.profilesViewModel.applyCurrentToDevice()
                }
                ConfiguratorButton {
                    Layout.fillWidth: true
                    text: qsTr("Duplicate")
                    onClicked: root.profilesViewModel.duplicateCurrent()
                }
                ConfiguratorButton {
                    Layout.fillWidth: true
                    text: qsTr("Export…")
                    onClicked: {
                        // Defaults to the Documents folder and a suggested
                        // file name "gmk104-<computer name>-<date>.json"
                        // (per user request — so exported profiles are easy
                        // to recognize and find, to reapply later in case
                        // the keyboard settings get fully reset).
                        const dir = root.profilesViewModel.defaultExportDirectory()
                        exportDialog.currentFolder = dir
                        exportDialog.currentFile = dir + "/" + root.profilesViewModel.suggestedExportFileName()
                        exportDialog.open()
                    }
                }
                ConfiguratorButton {
                    Layout.fillWidth: true
                    text: qsTr("Delete")
                    onClicked: root.profilesViewModel.deleteCurrent()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                // Height fits the content — a fixed 60 used to clip this
                // paragraph at the bottom (visible in the user's
                // screenshot), especially with longer translations.
                Layout.preferredHeight: descriptionText.implicitHeight + theme.spacingMedium * 2
                radius: theme.radiusMedium
                color: theme.surfaceAlt
                border.color: theme.border

                Text {
                    id: descriptionText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: theme.spacingMedium
                    wrapMode: Text.WordWrap
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeSmall
                    text: qsTr("A profile stores keymap layers (including macro-key bindings), the macro buffer (all 16 slots), RGB lighting, win-lock, underglow and indicator LED settings. The screen image is not included — it has its own separate upload workflow on the Screen page. \"Apply to Device\" writes to RAM only, not onboard memory.")
                }
            }

            Item { Layout.fillHeight: true }
        }

        Text {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.profilesViewModel.currentIndex < 0
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: qsTr("No profile selected. Create one from the current device state, or import one.")
            color: theme.textDisabled
            font.pixelSize: theme.fontSizeBase
        }
    }
}
