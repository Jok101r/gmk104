import QtQuick

// ---------------------------------------------------------------------------
// Theme
//
// The application's single color palette (spec, section 13: light/dark/
// system theme). Files in the same QML directory see each other as types
// without an explicit import — `Theme { id: theme }` in each component is
// enough.
//
// Both palettes (dark/light) have been implemented since Phase 5 via the
// `dark` property — initially nothing switched it. Per user request, `dark`
// is now bound in Main.qml to appThemeManager.dark (see app/ThemeManager)
// — switched on the Settings page, with the choice persisted via QSettings.
// ---------------------------------------------------------------------------
QtObject {
    id: root

    property bool dark: true

    readonly property color background: dark ? "#14161a" : "#f5f6f8"
    readonly property color surface: dark ? "#1c1f26" : "#ffffff"
    readonly property color surfaceAlt: dark ? "#232730" : "#eef0f3"
    readonly property color sidebarBackground: dark ? "#101318" : "#e9ebef"
    readonly property color border: dark ? "#2a2e37" : "#dde1e6"

    // Separate from border/surfaceAlt (those are deliberately muted — a
    // thin card border, a barely-visible background) — the body/track/
    // border of STANDARD QtQuick Controls (Slider, ComboBox, TextField,
    // etc., see Main.qml palette.*) need to be noticeably more contrasted
    // against the background, otherwise the controls blend into it
    // ("everything's black" — a user complaint after switching to the
    // "Basic" style, which, unlike the native style, actually paints
    // controls from this palette instead of the system theme).
    readonly property color controlSurface: dark ? "#343a45" : "#e2e5ea"
    readonly property color controlBorder: dark ? "#4a5160" : "#b9c0c9"

    readonly property color textPrimary: dark ? "#e7e9ec" : "#1b1e24"
    readonly property color textSecondary: dark ? "#9aa1ab" : "#5f6672"
    readonly property color textDisabled: dark ? "#565c66" : "#a7acb5"

    readonly property color accent: "#5b8cff"
    readonly property color accentMuted: dark ? "#26314d" : "#dbe6ff"

    readonly property color success: "#3ecf8e"
    readonly property color warning: "#f5a524"
    readonly property color danger: "#f5576b"

    readonly property int radiusSmall: 6
    readonly property int radiusMedium: 10
    readonly property int spacingSmall: 6
    readonly property int spacingMedium: 12
    readonly property int spacingLarge: 20

    readonly property int fontSizeSmall: 12
    readonly property int fontSizeBase: 13
    readonly property int fontSizeMedium: 15
    readonly property int fontSizeLarge: 20
    readonly property string fontFamily: "-apple-system, Helvetica Neue, Segoe UI, sans-serif"
}
