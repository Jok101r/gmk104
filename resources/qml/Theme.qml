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

    readonly property color background: dark ? "#10161e" : "#f3f6fa"
    readonly property color surface: dark ? "#18212c" : "#ffffff"
    readonly property color surfaceAlt: dark ? "#1e2a38" : "#edf2f8"
    readonly property color sidebarBackground: dark ? "#121b26" : "#eaf0f8"
    readonly property color border: dark ? "#2b3a4b" : "#d7e0ec"

    // Separate from border/surfaceAlt (those are deliberately muted — a
    // thin card border, a barely-visible background) — the body/track/
    // border of STANDARD QtQuick Controls (Slider, ComboBox, TextField,
    // etc., see Main.qml palette.*) need to be noticeably more contrasted
    // against the background, otherwise the controls blend into it
    // ("everything's black" — a user complaint after switching to the
    // "Basic" style, which, unlike the native style, actually paints
    // controls from this palette instead of the system theme).
    readonly property color controlSurface: dark ? "#273647" : "#e4ecf7"
    readonly property color controlBorder: dark ? "#456078" : "#a8bad2"

    readonly property color textPrimary: dark ? "#eef3fc" : "#14263d"
    readonly property color textSecondary: dark ? "#afbed1" : "#4f6178"
    readonly property color textDisabled: dark ? "#8191a6" : "#68798f"

    readonly property color accent: dark ? "#a5c5ff" : "#234caa"
    readonly property color accentAction: dark ? "#3461dc" : "#244fc9"
    readonly property color accentMuted: dark ? "#233957" : "#dce8ff"

    readonly property color success: dark ? "#59d9a4" : "#067447"
    readonly property color warning: dark ? "#ffc16b" : "#854600"
    readonly property color danger: dark ? "#ff8c9b" : "#ac2540"

    readonly property int radiusSmall: 8
    readonly property int radiusMedium: 14
    readonly property int spacingSmall: 6
    readonly property int spacingMedium: 12
    readonly property int spacingLarge: 20

    readonly property int fontSizeSmall: 12
    readonly property int fontSizeBase: 13
    readonly property int fontSizeMedium: 15
    readonly property int fontSizeLarge: 23
    readonly property string fontFamily: "-apple-system, Helvetica Neue, Segoe UI, sans-serif"
}
