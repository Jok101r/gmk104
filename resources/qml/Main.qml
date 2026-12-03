import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// Main.qml — the application's main window (spec, section 13, Phase 5).
//
// `deviceViewModel` and `keyboardLayoutModel` are context properties set
// from app/Application.cpp. The QML itself contains no HID/protocol
// logic — only presentation (spec, section 3: "QML is for the
// presentation layer only").
// ---------------------------------------------------------------------------
ApplicationWindow {
    id: root
    width: 1180
    height: 760
    minimumWidth: 860
    minimumHeight: 560
    visible: true
    title: appDisplayName

    property string currentPage: "dashboard"

    Connections {
        target: appDeviceViewModel

        function onConnectionStateChanged() {
            if (!appDeviceViewModel.isReady && root.currentPage === "keyboard") {
                root.currentPage = "dashboard"
            }
        }
    }

    Theme { id: theme; dark: appThemeManager.dark }

    // Standard QtQuick Controls (Button/ComboBox/TextField/ItemDelegate,
    // etc. throughout the app) are colored via this palette, not directly
    // via theme.* — the control itself doesn't know about theme. Requires
    // the "Basic" style (see main.cpp — only that style actually follows
    // the palette instead of the OS system theme); without this, the
    // theme toggle had no effect on the controls (user complaint: dark
    // dropdown and invisible buttons in light theme). The palette is
    // inherited by child elements automatically.
    palette.window: theme.background
    palette.windowText: theme.textPrimary
    palette.base: theme.surface
    palette.alternateBase: theme.surfaceAlt
    palette.text: theme.textPrimary
    // button/mid/dark/light/shadow — the "body" of the controls themselves
    // (button fill, Slider track and border, TextField border, etc.) —
    // needs theme.controlSurface/controlBorder (more contrasted against
    // the background), NOT theme.surfaceAlt/border (those are too close to
    // the background in dark theme — meant for thin card borders, not for
    // the controls themselves).
    palette.button: theme.controlSurface
    palette.buttonText: theme.textPrimary
    palette.highlight: theme.accentAction
    palette.highlightedText: "#ffffff"
    palette.placeholderText: theme.textDisabled
    palette.mid: theme.controlBorder
    // palette.dark — the filled/active part of standard QtQuick Controls'
    // Basic style (the Slider track to the left of the handle, an "on"
    // Switch, a filled ProgressBar, etc. — see their sources in
    // Basic/*.qml) is now the accent blue instead of gray: otherwise
    // "on"/"scrolled" was visually indistinguishable from the background
    // (user complaint — couldn't tell if it was on).
    palette.dark: theme.accentAction
    palette.light: theme.controlBorder
    palette.shadow: theme.controlBorder

    color: theme.background

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.preferredWidth: 214
            Layout.fillHeight: true
            theme: theme
            deviceViewModel: appDeviceViewModel
            currentPage: root.currentPage
            versionLabel: appVersion
            onPageSelected: (page) => { root.currentPage = page }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: theme.background

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                StatusBar {
                    Layout.fillWidth: true
                    theme: theme
                    deviceViewModel: appDeviceViewModel
                }

                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: {
                        switch (root.currentPage) {
                            case "dashboard": return 0
                            case "keyboard": return 1
                            case "lighting": return 2
                            case "keymapping": return 3
                            case "rgbHotkeys": return 4
                            case "macros": return 5
                            case "screen": return 6
                            case "profiles": return 7
                            case "settings": return 8
                            default: return 0
                        }
                    }

                    DashboardPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        layoutModel: appKeyboardLayoutModel
                        onLightingRequested: root.currentPage = "keyboard"
                    }
                    KeyboardPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        keyboardSettingsViewModel: appKeyboardSettingsViewModel
                        keyRects: appKeyboardLayoutModel.keyRects
                    }
                    LightingPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        lightingViewModel: appLightingViewModel
                    }
                    KeyMappingPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        layoutModel: appKeyboardLayoutModel
                        keymapViewModel: appKeymapViewModel
                    }
                    RgbHotkeysPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        layoutModel: appKeyboardLayoutModel
                        keymapViewModel: appKeymapViewModel
                    }
                    MacrosPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        macrosViewModel: appMacrosViewModel
                    }
                    ScreenPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        screenViewModel: appScreenViewModel
                    }
                    ProfilesPage {
                        theme: theme
                        deviceViewModel: appDeviceViewModel
                        profilesViewModel: appProfilesViewModel
                    }
                    SettingsPage {
                        theme: theme
                        languageManager: appLanguageManager
                        themeManager: appThemeManager
                    }
                    // "Device" and "Diagnostics" (PlaceholderPage) have
                    // been removed at the user's request — they were empty
                    // placeholders with no real functionality (not to be
                    // confused with "lighting" above — that one has a
                    // full-fledged ViewModel/page, just hidden from
                    // navigation).
                }
            }
        }
    }
}
