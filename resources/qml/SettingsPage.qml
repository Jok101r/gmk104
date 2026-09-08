import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// SettingsPage (Phase 13 — fills in the "Settings" section, empty since
// Phase 5).
//
// Interface language — initially an EN/RU toggle, later expanded to a
// dropdown with EN/RU/FR/ES/PT/DE/ZH. See app/LanguageManager — switches
// "live" via QQmlApplicationEngine::retranslate(), with no restart.
//
// Theme (light/dark) — per user request. See app/ThemeManager —
// Theme.qml has supported both palettes via the `dark` property since
// Phase 5, nothing just switched it before.
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var languageManager
    required property var themeManager

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        Text {
            text: qsTr("Settings")
            color: theme.textPrimary
            font.pixelSize: theme.fontSizeLarge
            font.bold: true
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: languageRow.implicitHeight + theme.spacingMedium * 2
            radius: theme.radiusMedium
            color: theme.surface
            border.color: theme.border

            RowLayout {
                id: languageRow
                anchors.fill: parent
                anchors.margins: theme.spacingMedium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: qsTr("Language")
                        color: theme.textPrimary
                        font.pixelSize: theme.fontSizeBase
                    }
                    Text {
                        text: qsTr("Changes apply immediately, no restart needed")
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeSmall
                    }
                }

                ComboBox {
                    id: languageCombo
                    Layout.preferredWidth: 200
                    model: root.languageManager.availableLanguageNames()
                    currentIndex: root.languageManager.availableLanguageCodes()
                                      .indexOf(root.languageManager.currentLanguage)
                    onActivated: (index) => {
                        const code = root.languageManager.availableLanguageCodes()[index]
                        root.languageManager.setLanguage(code)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: themeRow.implicitHeight + theme.spacingMedium * 2
            radius: theme.radiusMedium
            color: theme.surface
            border.color: theme.border

            RowLayout {
                id: themeRow
                anchors.fill: parent
                anchors.margins: theme.spacingMedium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: qsTr("Theme")
                        color: theme.textPrimary
                        font.pixelSize: theme.fontSizeBase
                    }
                    Text {
                        text: qsTr("Changes apply immediately, no restart needed")
                        color: theme.textSecondary
                        font.pixelSize: theme.fontSizeSmall
                    }
                }

                ComboBox {
                    id: themeCombo
                    Layout.preferredWidth: 200
                    model: [qsTr("Dark"), qsTr("Light")]
                    currentIndex: root.themeManager.dark ? 0 : 1
                    onActivated: (index) => root.themeManager.dark = (index === 0)
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
